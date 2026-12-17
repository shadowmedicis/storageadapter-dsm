// Monitor: `sta monitor --var DIR`, started by the package (start-stop-status) under the
// package's own account, without any privilege. It reads sysfs itself and asks the root
// helper, when it is enabled, for storcli and kernel-log data.
//
//   every intervals.links (30 s)   sysfs: ports, counters, PCIe link, disks, reset count; kernel log
//   every intervals.temps (5 min)  chip temperatures (storcli), 1 min while a temperature alert is on
//   every intervals.raid (1 h)     storcli: controller, virtual and physical drives, CacheVault,
//                                  patrol read, consistency check; also after a kernel event
//
// Files: var/run/state.json (everything the interface shows), var/alerts.json, var/events.json,
// var/persist.json (counter baselines, acknowledgements, watched ports), var/history/temps.csv,
// var/history/phy-hours.csv, var/history/disks.csv (disk temperatures behind RAID cards, hourly),
// var/sta.log, var/debug.log (beta).
//
// Writes: none to the cards, except what an administrator asks for in the interface: a disk's
// locate LED (switched off again after settings.actions.locateMin) and silencing a RAID alarm.
#include "app.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <cerrno>
#include <csignal>
#include <deque>
#include <fcntl.h>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace sta {

std::string runDir(const std::string& var) { return var + "/run"; }

bool monitorAlive(const std::string& var) { return pidAlive(atol(readTextFile(runDir(var) + "/monitor.pid").c_str())); }

namespace {

volatile sig_atomic_t g_stop = 0;
void onSignal(int) { g_stop = 1; }

int sevRank(const std::string& s) { return s == "crit" ? 2 : s == "warn" ? 1 : 0; }

struct Sample { time_t t; long long a, b; };   // a: invalid + disparity, b: loss of sync + reset problems

class Monitor {
public:
    Monitor(const std::string& var) : var_(var), run_(runDir(var)) {}

    int run(bool once) {
        mkdir(run_.c_str(), 0755);
        mkdir((run_ + "/requests").c_str(), 0755);
        mkdir((run_ + "/responses").c_str(), 0755);
        mkdir((run_ + "/storcli").c_str(), 0755);
        mkdir((var_ + "/history").c_str(), 0755);
        loadAll();
        logLine("monitor", "started, version " STA_PACKAGE_VERSION ", uid " + std::to_string((long)geteuid()));
        environmentToDebug();
        time_t lastLinks = 0, lastTemps = 0, lastRaid = 0, lastPing = 0, lastHour = time(nullptr) / 3600, lastPrune = 0;
        for (;;) {
            time_t now = time(nullptr);
            // a read that failed because the helper was restarting (upgrade): try again shortly
            if (retryAt_ && now >= retryAt_) { retryAt_ = 0; forcePing_ = true; forceRaid_ = true; }
            if (now - lastPing >= 60 || forcePing_) { pingHelper(); lastPing = now; forcePing_ = false; }
            if (now - lastLinks >= settings_.get("intervals").get("links").i(30) || forceLinks_) {
                scanLinks(now);
                readKernel(now);
                lastLinks = now;
                forceLinks_ = false;
            }
            long tempEvery = anyTempAlert() ? settings_.get("intervals").get("tempsAlert").i(60) : settings_.get("intervals").get("temps").i(300);
            if (now - lastRaid >= settings_.get("intervals").get("raid").i(3600) || forceRaid_) {
                readStorcliFull(now);
                lastRaid = now;
                lastTemps = now;
                forceRaid_ = false;
            } else if (now - lastTemps >= tempEvery) {
                readTemps(now);
                lastTemps = now;
            }
            evaluate(now);
            locateTimeouts(now);
            if (now / 3600 != lastHour) { flushHour(lastHour * 3600); lastHour = now / 3600; }
            if (now - lastPrune > 86400) { prune(now); firmwareCheck(now, false); lastPrune = now; }
            handleRequests();
            writeState(now);
            if (once || g_stop) break;
            for (int i = 0; i < 10 && !g_stop && !pendingRequests(); i++) usleep(100 * 1000);
        }
        flushHour(time(nullptr) / 3600 * 3600);
        saveAll();
        logLine("monitor", "stopped");
        return 0;
    }

private:
    std::string var_, run_;
    Json settings_, persist_, cards_ = Json::array(), alerts_ = Json::array(), resolved_ = Json::array(), events_ = Json::array();
    Json helper_ = Json::object(), fwIndex_, fwStatus_ = Json::array();
    std::map<std::string, std::deque<Sample>> phySamples_;          // "card/phy"
    std::map<std::string, std::array<long long, 4>> hourStart_;
    Json dmiSlots_;                                 // the BIOS's slot table (helper), read once an hour at most
    time_t dmiAt_ = 0;
    std::map<std::string, time_t> noEnclUntil_;                     // cards without an enclosure: next eall query
    std::string lastStorcliOut_;     // raw counters at the start of the hour
    std::map<std::string, std::deque<std::pair<time_t, int>>> temps_;   // last 24 h per card
    std::map<std::string, int> storcliCtl_;                         // card id → storcli controller
    std::map<std::string, Json> storcliCache_;                      // card id → merged storcli data
    // bandwidth in use: disk counters at the last link scan, and each card's samples of the last 24 h
    struct IoSample { time_t t; double rd, wr; };
    std::map<std::string, std::pair<long long, long long>> ioPrev_;
    time_t ioPrevAt_ = 0;
    std::map<std::string, std::deque<IoSample>> ioHist_;
    std::set<std::string> noTempQuery_;                             // cards whose "show temperature" fails: read "show all"
    bool inStorcli_ = false;                                        // requests are handled between storcli calls
    time_t retryAt_ = 0;                                            // read again: the helper went away during a read
    long long helperPid_ = 0;
    std::string storcliPath_;
    std::map<std::string, std::pair<std::string, int>> vendorCtl_;  // card id → ssacli / arcconf / cli64 and its controller number
    std::map<std::string, std::string> toolPath_;                   // other vendors' tools found by the helper
    std::map<std::string, int> missing_;
    struct AerTrack {                                               // PCIe errors of one card since the monitor started
        bool init = false;
        std::string src;                                            // sysfs, config: where the baseline comes from
        long long cor = 0, nonfatal = 0, fatal = 0;                 // last sysfs totals
        long long corBits = 0, ncBits = 0, fBits = 0;               // last configuration-space status bits
        long long events = 0;                                       // corrected errors counted (all sources)
        long long kernelCor = 0, kernelUnc = 0;
        std::deque<std::pair<time_t, long long>> samples;           // (time, events) for the hourly rate
    };
    std::map<std::string, AerTrack> aer_;
    std::map<std::string, time_t> lastResetEvent_;
    std::set<std::string> tempKnown_;
    bool forceLinks_ = true, forceRaid_ = true, forcePing_ = true;
    long long kmsgSeq_ = -1;
    std::string kmsgSource_;
    time_t bootTime_ = 0, lastFwCheck_ = 0;

    // ------------------------------------------------------------ files
    void loadAll() {
        settings_ = loadSettings(var_ + "/settings.json");
        setDebugFile(STA_BETA && settings_.get("history").get("debug").b(true) ? var_ + "/debug.log" : "");
        persist_ = readJsonFile(var_ + "/persist.json");
        if (!persist_.isObject()) persist_ = Json::object();
        Json a = readJsonFile(var_ + "/alerts.json");
        alerts_ = a.get("active").isArray() ? a.get("active") : Json::array();
        resolved_ = a.get("resolved").isArray() ? a.get("resolved") : Json::array();
        Json e = readJsonFile(var_ + "/events.json");
        events_ = e.isArray() ? e : Json::array();
        kmsgSeq_ = persist_.get("kmsgSeq").i(-1);
        lastFwCheck_ = (time_t)persist_.get("fwCheck").i(0);
        fwIndex_ = loadFirmwareIndex(var_);
        // temperatures of the last 24 h, from the history file
        std::ifstream f(var_ + "/history/temps.csv");
        time_t from = time(nullptr) - 86400;
        for (std::string l; std::getline(f, l);) {
            std::stringstream ss(l);
            std::string t, id, v;
            std::getline(ss, t, ','); std::getline(ss, id, ','); std::getline(ss, v, ',');
            if (atoll(t.c_str()) >= from && !v.empty()) temps_[id].push_back({(time_t)atoll(t.c_str()), atoi(v.c_str())});
        }
        double up = toNum(readTextFile("/proc/uptime"), 0);
        bootTime_ = time(nullptr) - (time_t)up;
        if (persist_.get("bootTime").i() && std::abs((long long)bootTime_ - persist_.get("bootTime").i()) > 120) kmsgSeq_ = -1;   // rebooted
        persist_["bootTime"] = (long long)bootTime_;
    }

    void saveAll() {
        persist_["kmsgSeq"] = kmsgSeq_;
        persist_["fwCheck"] = (long long)lastFwCheck_;
        writeFileAtomic(var_ + "/persist.json", persist_.dump(1) + "\n");
        Json a = Json::object();
        a["active"] = alerts_;
        while (resolved_.size() > 300) { Json r = Json::array(); for (size_t i = 1; i < resolved_.size(); i++) r.push(resolved_.at(i)); resolved_ = r; }
        a["resolved"] = resolved_;
        writeFileAtomic(var_ + "/alerts.json", a.dump(1) + "\n");
        while (events_.size() > 500) { Json r = Json::array(); for (size_t i = events_.size() - 500; i < events_.size(); i++) r.push(events_.at(i)); events_ = r; }
        writeFileAtomic(var_ + "/events.json", events_.dump(1) + "\n");
    }

    void environmentToDebug() {
        if (!debugOn()) return;
        std::string env = "environment: package " STA_PACKAGE_VERSION;
        env += ", DSM " + trim(readSmall("/etc.defaults/VERSION"));
        env += ", kernel " + trim(readSmall("/proc/version"));
        debugLine("monitor", env);
        debugLine("monitor", "settings " + settings_.dump());
    }

    void addEvent(time_t t, const std::string& sev, const std::string& code, const Json& params, const std::string& card = "") {
        Json e = Json::object();
        e["t"] = (long long)t;
        e["sev"] = sev;
        e["code"] = code;
        e["card"] = card;
        e["cardName"] = cardName(card);
        e["params"] = params;
        events_.push(e);
        debugLine("event", e.dump());
    }

    std::string cardName(const std::string& id) {
        for (auto& c : cards_.elems()) if (c.get("id").str() == id) return c.get("name").str();
        Json known = persist_.get("cards").get(id);
        return known.get("name").str();
    }

    // ------------------------------------------------------------ helper
    void pingHelper() {
        Json req = Json::object();
        req["op"] = "ping";
        req["prefer"] = settings_.get("storcli").get("prefer");
        Json r = helperCall(req, 10);
        bool was = helper_.get("ok").b();
        helper_ = r;
        std::string path = r.get("ok").b() ? r.get("storcli").get("path").str() : storcliPath_;
        if (path != storcliPath_) {   // storcli installed, removed or changed: map the controllers again
            if (!storcliPath_.empty() || !path.empty()) logLine("monitor", "storcli now " + (path.empty() ? std::string("absent") : path));
            storcliPath_ = path;
            storcliCtl_.clear();
            storcliCache_.clear();
            noTempQuery_.clear();
            forceRaid_ = true;
        }
        if (r.get("ok").b()) {
            for (const char* t : {"ssacli", "arcconf", "cli64"}) {
                std::string p = r.get("tools").get(t).get("path").str();
                if (p == toolPath_[t]) continue;
                logLine("monitor", std::string(t) + " now " + (p.empty() ? std::string("absent") : p));
                toolPath_[t] = p;
                for (auto it = vendorCtl_.begin(); it != vendorCtl_.end();) {
                    if (it->second.first == t) { storcliCache_.erase(it->first); it = vendorCtl_.erase(it); } else ++it;
                }
                forceRaid_ = true;
            }
        }
        if (r.get("ok").b() != was) logLine("monitor", std::string("root helper ") + (r.get("ok").b() ? "reachable, storcli " + r.get("storcli").get("path").str() : "not reachable: " + r.get("error").str() + " " + r.get("detail").str()));
        if (r.get("ok").b() && !was) forceRaid_ = true;
        // restarted between two pings (upgrade): its first answers may have been lost, read everything again
        long long pid = r.get("ok").b() ? r.get("pid").i(0) : 0;
        if (pid && helperPid_ && pid != helperPid_) {
            logLine("monitor", "root helper restarted (pid " + std::to_string(pid) + "): reading the cards again");
            forceRaid_ = forceLinks_ = true;
            storcliCtl_.clear();
        }
        if (pid) helperPid_ = pid;
    }

    // the helper restarts when the package is upgraded: a call during those seconds fails without
    // any problem on the card. Read again 20 s later instead of waiting for the next cycle.
    void helperGlitch(const Json& r) {
        std::string e = r.get("error").str();
        if (r.get("ok").b() || (e != "no_helper" && e != "helper_bad_answer")) return;
        if (!retryAt_) logLine("monitor", "root helper went away during a read (" + e + "): reading again in 20 s");
        if (!retryAt_) retryAt_ = time(nullptr) + 20;
    }

    bool storcliReady() { return helper_.get("ok").b() && !helper_.get("storcli").get("path").str().empty(); }
    bool toolReady(const std::string& t) { return helper_.get("ok").b() && !helper_.get("tools").get(t).get("path").str().empty(); }
    // the tool that reads this card is there (RAID alerts stay until it says otherwise)
    bool toolReadyFor(const std::string& id) {
        for (auto& c : cards_.elems()) {
            if (c.get("id").str() != id) continue;
            std::string t = c.get("tool").str();
            return t.empty() || t == "storcli" || t == "perccli" ? storcliReady() : toolReady(t);
        }
        return storcliReady();
    }

    // one read-only query of ssacli, arcconf or cli64 through the root helper
    std::string toolCall(const std::string& tool, int ctl, const std::string& q, bool* ok) {
        Json req = Json::object();
        req["op"] = "tool";
        req["tool"] = tool;
        req["ctl"] = ctl;
        req["q"] = q;
        if (!inStorcli_) { inStorcli_ = true; if (handleRequests()) writeState(time(nullptr)); inStorcli_ = false; }
        Json r = helperCall(req, 120);
        bool good = r.get("ok").b();
        if (ok) *ok = good;
        debugLine(tool.c_str(), fmt("%d %s: %s, exit %lld, %lld ms, %zu bytes%s", ctl, q.c_str(), good ? "ok" : "FAILED", r.get("exit").i(), r.get("ms").i(),
                                    r.get("out").str().size(), r.has("error") ? (" error " + r.get("error").str()).c_str() : ""));
        if (r.has("out")) writeFileAtomic(run_ + "/storcli/" + tool + "-c" + std::to_string(ctl) + "-" + q + ".txt", maskSerials(r.get("out").str()));
        return good ? r.get("out").str() : "";
    }

    std::vector<std::string> cardsOfTool(const std::string& tool) {
        std::vector<std::string> ids;
        for (auto& c : cards_.elems()) if (c.get("tool").str() == tool) ids.push_back(c.get("id").str());
        std::sort(ids.begin(), ids.end());
        return ids;
    }

    void keepVendor(const std::string& id, const std::string& tool, int ctl, Json data, time_t now) {
        vendorCtl_[id] = {tool, ctl};
        Json& d = storcliCache_[id];
        Json keepRaid = d.get("raid");
        d = data;
        if (!d.has("raid") && keepRaid.isObject()) d["raid"] = keepRaid;
        if (d.get("storcli").has("temp")) {
            d["temp"] = d.get("storcli").get("temp");
            d["tempAt"] = (long long)now;
            recordTemp(id, (int)d.get("temp").i(), now);
        }
    }

    // ssacli, arcconf and cli64 number their controllers their own way: match them to the cards
    // (PCI address for ssacli and arcconf, order for cli64). Reads controller data and temperature.
    void mapVendors(time_t now) {
        auto ssa = cardsOfTool("ssacli");
        if (!ssa.empty() && toolReady("ssacli")) {
            bool ok = false;
            std::string detail = toolCall("ssacli", 0, "detail", &ok);
            for (auto& c : ssacliControllers(detail)) {
                for (auto& id : ssa)
                    if (id == c.pci || (c.pci.empty() && ssa.size() == 1)) keepVendor(id, "ssacli", c.ctl, c.data, now);
            }
        }
        auto arc = cardsOfTool("arcconf");
        if (!arc.empty() && toolReady("arcconf")) {
            bool ok = false;
            auto list = arcconfList(toolCall("arcconf", 0, "list", &ok));
            for (auto& c : list) {
                std::string ad = toolCall("arcconf", c.ctl, "ad", &ok);
                if (!ok) continue;
                std::string pci = arcconfPci(ad);
                for (auto& id : arc)
                    if (id == pci || (pci.empty() && arc.size() == 1 && list.size() == 1)) {
                        Json data = c.data;
                        applyArcconfAd(data, ad);
                        keepVendor(id, "arcconf", c.ctl, data, now);
                    }
            }
        }
        auto are = cardsOfTool("cli64");
        if (!are.empty() && toolReady("cli64")) {
            for (size_t k = 0; k < are.size(); k++) {
                bool ok = false;
                std::string sys = toolCall("cli64", (int)k + 1, "sys", &ok);
                if (!ok || !contains(sys, "Controller Name")) continue;
                std::string hw = toolCall("cli64", (int)k + 1, "hw", &ok);
                Json data = Json::object();
                applyAreca(data, sys, hw, "", "");
                data["raid"].erase("vds");
                data["raid"].erase("pds");
                keepVendor(are[k], "cli64", (int)k + 1, data, now);
            }
        }
        std::string m;
        for (auto& kv : vendorCtl_) m += " " + kv.first + "=" + kv.second.first + ":" + std::to_string(kv.second.second);
        if (!m.empty()) debugLine("tools", "controllers:" + m);
    }

    // logical and physical drives, cache backup unit
    void readVendorFull(time_t now) {
        if (cardsOfTool("ssacli").empty() && cardsOfTool("arcconf").empty() && cardsOfTool("cli64").empty()) return;
        mapVendors(now);
        for (auto& kv : vendorCtl_) {
            Json& data = storcliCache_[kv.first];
            const std::string& tool = kv.second.first;
            int ctl = kv.second.second;
            bool ok = false;
            if (tool == "ssacli") {
                std::string cfg = toolCall(tool, ctl, "config", &ok);
                if (ok) applySsacliConfig(data, cfg);
                if (ok && driverOf(kv.first) == "hpsa") readSmart(kv.first, "cciss", data);
            } else if (tool == "arcconf") {
                std::string ld = toolCall(tool, ctl, "ld", &ok);
                if (ok) applyArcconfLd(data, ld);
                std::string pd = toolCall(tool, ctl, "pd", &ok);
                if (ok) applyArcconfPd(data, pd);
            } else if (tool == "cli64") {
                bool o1 = false, o2 = false, o3 = false, o4 = false;
                std::string sys = toolCall(tool, ctl, "sys", &o1), hw = toolCall(tool, ctl, "hw", &o2);
                std::string vsf = toolCall(tool, ctl, "vsf", &o3), disk = toolCall(tool, ctl, "disk", &o4);
                if (o1 && o3 && o4) applyAreca(data, sys, hw, vsf, disk);
            }
        }
    }

    void readVendorTemps(time_t now) {
        bool ssaDone = false;
        if (vendorCtl_.empty()) { mapVendors(now); return; }
        for (auto& kv : vendorCtl_) {
            const std::string& tool = kv.second.first;
            int ctl = kv.second.second;
            Json& data = storcliCache_[kv.first];
            bool ok = false;
            int t = -1;
            if (tool == "ssacli") {
                if (ssaDone) continue;
                ssaDone = true;
                for (auto& c : ssacliControllers(toolCall("ssacli", 0, "detail", &ok)))
                    for (auto& v : vendorCtl_)
                        if (v.second.first == "ssacli" && v.second.second == c.ctl) {
                            Json& d = storcliCache_[v.first];
                            Json keep = d.get("raid");
                            Json cv = c.data.get("raid").get("cv");
                            d["storcli"] = c.data.get("storcli");
                            if (cv.isObject()) { Json r = keep.isObject() ? keep : Json::object(); r["cv"] = cv; d["raid"] = r; }
                            int tt = (int)c.data.get("storcli").get("temp").i(-1);
                            if (tt >= 0) { d["temp"] = tt; d["tempAt"] = (long long)now; recordTemp(v.first, tt, now); }
                        }
                continue;
            }
            if (tool == "arcconf") {
                std::string ad = toolCall(tool, ctl, "ad", &ok);
                if (ok) { applyArcconfAd(data, ad); t = (int)data.get("storcli").get("temp").i(-1); }
            } else if (tool == "cli64") {
                std::string hw = toolCall(tool, ctl, "hw", &ok);
                if (ok) t = arecaTemperature(hw);
            }
            if (t >= 0) { data["temp"] = t; data["tempAt"] = (long long)now; data["storcli"]["temp"] = t; recordTemp(kv.first, t, now); }
        }
    }

    Json storcli(int ctl, const std::string& q, bool* ok) {
        Json req = Json::object();
        req["op"] = "storcli";
        req["ctl"] = ctl;
        req["q"] = q;
        req["prefer"] = settings_.get("storcli").get("prefer");
        // storcli takes 10 to 15 s per call on some boxes: answer the interface meanwhile
        if (!inStorcli_) { inStorcli_ = true; if (handleRequests()) writeState(time(nullptr)); inStorcli_ = false; }
        Json r = helperCall(req, 120);
        helperGlitch(r);
        bool good = false;
        Json resp;
        if (r.get("ok").b()) resp = storcliResponse(r.get("out").str(), &good);
        if (ok) *ok = good;
        lastStorcliOut_ = r.get("out").str();
        debugLine("storcli", fmt("/c%d %s: %s, exit %lld, %lld ms, %zu bytes%s", ctl, q.c_str(), good ? "ok" : "FAILED", r.get("exit").i(), r.get("ms").i(),
                                 r.get("out").str().size(), r.get("ok").b() ? "" : (" error " + r.get("error").str()).c_str()));
        if (r.has("out")) writeFileAtomic(run_ + "/storcli/c" + std::to_string(ctl) + "-" + q + ".json", maskSerials(r.get("out").str()));
        return resp;
    }

    // storcli numbers controllers its own way: match them to the PCI address of each card.
    void mapControllers() {
        if (!storcliReady()) return;
        bool ok = false;
        Json list = storcli(0, "list", &ok);
        int n = (int)list.get("Number of Controllers").i(-1);
        if (n < 0) n = 8;
        storcliCtl_.clear();
        for (int c = 0; c < std::min(n, 16); c++) {
            bool good = false;
            Json all = storcli(c, "all", &good);
            if (!good && all.isNull()) { if (n == 8) break; continue; }
            std::string addr = storcliPciAddress(all);
            for (auto& card : cards_.elems()) {
                if (card.get("id").str() == addr || (addr.empty() && cards_.size() == 1)) {
                    storcliCtl_[card.get("id").str()] = c;
                    Json data = Json::object();
                    applyStorcliAll(data, all);
                    storcliCache_[card.get("id").str()] = data;
                }
            }
        }
        std::string m;
        for (auto& kv : storcliCtl_) m += " " + kv.first + "=/c" + std::to_string(kv.second);
        debugLine("storcli", "controllers:" + (m.empty() ? std::string(" none matched") : m));
    }

    // ------------------------------------------------------------ sysfs
    void scanLinks(time_t now) {
        Json scan = scanAdapters();
        // PCIe link from the helper where the kernel has no link files (DSM kernels 4.4)
        std::map<std::string, Json> slotLink;
        auto config = [&](const std::string& addr) -> const Json& {
            if (!slotLink.count(addr)) {
                Json req = Json::object();
                req["op"] = "pcie";
                req["addr"] = addr;
                slotLink[addr] = helperCall(req, 10);
                if (!slotLink[addr].get("ok").b()) debugLine("pcie", addr + ": " + slotLink[addr].dump());
            }
            return slotLink[addr];
        };
        for (size_t i = 0; i < scan.size(); i++) {
            Json& l = scan.at(i)["pcie"];
            if (l.has("aer") || !helper_.get("ok").b()) continue;
            std::vector<std::string> devs = {scan.at(i).get("id").str()};
            if (l.get("slot").str() != devs[0] && !l.get("slot").str().empty()) devs.push_back(l.get("slot").str());
            Json bits = Json::object();
            for (auto& d : devs) {
                const Json& a = config(d).get("aer");
                if (!a.isObject()) continue;
                bits["source"] = "config";
                for (const char* k : {"cor", "nonfatal", "fatal"}) bits[k] = bits.get(k).i(0) | a.get(k).i(0);
            }
            if (bits.has("source")) l["aer"] = bits;
        }
        for (size_t i = 0; i < scan.size(); i++) {
            Json& l = scan.at(i)["pcie"];
            if (!l.get("source").str().empty() || !helper_.get("ok").b()) continue;
            std::string slot = l.get("slot").str();
            const Json& r = config(slot);
            if (!r.get("ok").b()) continue;
            for (const char* k : {"gen", "maxGen", "width", "maxWidth"}) l[k] = r.get(k);
            l["source"] = "config";
            // the motherboard's end of the link: the root port's own capability
            std::string root = l.get("root").str();
            if (!root.empty() && root != slot && !l.has("portMaxGen")) {
                const Json& rr = config(root);
                if (rr.get("ok").b()) { l["portMaxGen"] = rr.get("maxGen"); l["portMaxWidth"] = rr.get("maxWidth"); }
            }
        }
        // the physical slot, as the BIOS describes it (SMBIOS type 9): size, wired lanes, generation
        if (helper_.get("ok").b() && (dmiSlots_.isNull() || now - dmiAt_ > 3600)) {
            Json req = Json::object();
            req["op"] = "slots";
            Json r = helperCall(req, 10);
            if (r.get("ok").b()) { dmiSlots_ = r.get("slots"); dmiAt_ = now; }
            else { debugLine("pcie", "slots: " + r.dump()); dmiAt_ = now; if (dmiSlots_.isNull()) dmiSlots_ = Json::array(); }
        }
        for (size_t i = 0; i < scan.size(); i++) {
            Json& l = scan.at(i)["pcie"];
            std::string slot = l.get("slot").str(), root = l.get("root").str();
            // the BIOS gives either the card's address, its root port's, or a device on the slot's bus
            const Json* best = nullptr;
            int rank = 0;
            for (auto& x : dmiSlots_.elems()) {
                std::string a = x.get("addr").str();
                if (a.empty()) continue;
                int k = a == slot ? 3 : (!root.empty() && a == root) ? 2 : (slot.size() >= 7 && a.compare(0, 7, slot, 0, 7) == 0) ? 1 : 0;
                if (k > rank) { rank = k; best = &x; }
            }
            if (best) {
                if (!best->get("name").str().empty()) l["slotName"] = best->get("name");
                if (best->get("size").i()) l["slotSize"] = best->get("size");
                if (best->get("width").i()) l["slotWidth"] = best->get("width");
                if (best->get("gen").i()) l["slotGen"] = best->get("gen");
            }
            // the best link both ends allow, and whether the motherboard is what holds the card back
            long long g = l.get("gen").i(), w = l.get("width").i(), mg = l.get("maxGen").i(), mw = l.get("maxWidth").i();
            long long pg = l.get("portMaxGen").i(0), pw = l.get("portMaxWidth").i(0);
            long long bg = pg ? std::min(mg, pg) : mg, bw = pw ? std::min(mw, pw) : mw;
            l["bestGen"] = bg;
            l["bestWidth"] = bw;
            l["reduced"] = g > 0 && (g < bg || w < bw);
            l["portLimits"] = (pg && pg < mg) || (pw && pw < mw);
        }
        // bays of SES enclosures (backplanes) the kernel's ses driver knows, by card
        Json encl = scanEnclosures();
        for (size_t i = 0; i < scan.size(); i++) {
            Json bays = Json::array();
            for (auto& e : encl.elems()) if (contains(e.get("path").str(), "/" + scan.at(i).get("id").str() + "/")) { Json x = e; x.erase("path"); bays.push(x); }
            if (bays.size()) scan.at(i)["bays"] = bays;
        }
        Json known = persist_.get("cards").isObject() ? persist_.get("cards") : Json::object();
        std::set<std::string> seen;
        for (size_t i = 0; i < scan.size(); i++) {
            Json& c = scan.at(i);
            std::string id = c.get("id").str();
            seen.insert(id);
            missing_[id] = 0;
            // storcli data (names, versions, RAID) survive between reads
            auto it = storcliCache_.find(id);
            if (it != storcliCache_.end()) mergeStorcli(c, it->second);
            // counters since the baseline, and per-hour rates
            Json base = persist_.get("baselines").get(id);
            for (size_t p = 0; p < c.get("ports").size(); p++) {
                Json& port = c["ports"].at(p);
                std::string ph = std::to_string(port.get("phy").i());
                const Json& raw = port.get("raw");
                Json b = base.get(ph);
                Json cnt = Json::object();
                bool rebased = false;
                for (const char* k : {"invalid", "disparity", "lossSync", "resetProblem"}) {
                    long long r = raw.get(k).i(), z = b.get(k).i(0);
                    if (r < z) { rebased = true; z = 0; }
                    cnt[k] = r - z;
                }
                if (rebased) persist_["baselines"][id][ph] = Json::object();
                port["counters"] = cnt;
                std::string key = id + "/" + ph;
                auto& dq = phySamples_[key];
                Sample s{now, raw.get("invalid").i() + raw.get("disparity").i(), raw.get("lossSync").i() + raw.get("resetProblem").i()};
                if (!dq.empty() && (s.a < dq.back().a || s.b < dq.back().b)) dq.clear();   // counters restarted (reboot, reset)
                dq.push_back(s);
                while (dq.size() > 2 && dq.front().t < now - 3660) dq.pop_front();
                long long ra = 0, rb = 0;
                for (auto& x : dq) if (x.t >= now - 3600) { ra = s.a - x.a; rb = s.b - x.b; break; }
                port["rateA"] = ra;
                port["rateB"] = rb;
                if (!hourStart_.count(key)) hourStart_[key] = {raw.get("invalid").i(), raw.get("disparity").i(), raw.get("lossSync").i(), raw.get("resetProblem").i()};
                long long until = persist_.get("watch").get(key).i(0);
                if (until > now) port["watchUntil"] = until;
            }
            trackAer(c, now);
            // controller resets counted by the driver (mpt3sas)
            if (c.has("resets")) {
                long long prev = known.get(id).get("resets").i(-1), cur = c.get("resets").i();
                if (prev >= 0 && cur > prev) controllerReset(id, now, "sysfs", cur - prev);
            }
            Json k = Json::object();
            k["name"] = c.get("name");
            k["kind"] = c.get("kind");
            k["resets"] = c.get("resets");
            k["lastSeen"] = (long long)now;
            persist_["cards"][id] = k;
        }
        // cards that went away
        for (auto& kv : known.items()) {
            if (seen.count(kv.first)) continue;
            int n = ++missing_[kv.first];
            if (n >= 3) raise("missing:" + kv.first, "card_missing", "crit", kv.first, obj("name", kv.second.get("name")));
        }
        for (auto& kv : missing_) if (seen.count(kv.first)) clear("missing:" + kv.first, now);
        bool newCard = false;
        for (auto& c : scan.elems()) {
            bool had = false;
            for (auto& o : cards_.elems()) if (o.get("id").str() == c.get("id").str()) had = true;
            if (!had) newCard = true;
        }
        if (newCard && !cards_.size()) logLine("monitor", "adapters: " + std::to_string(scan.size()));
        if (newCard && cards_.size()) forceRaid_ = true;
        trackIo(scan, now);
        cards_ = scan;
    }

    // ------------------------------------------------------------ bandwidth in use
    // Bytes per second read and written by the disks of each card since the last link scan, the peak of
    // the last 24 h (in memory) and of the last 7 days (one peak per day, kept across restarts).
    // The page measures the live value itself every 2 s through m=io; these are the 30 s averages.
    void trackIo(Json& scan, time_t now) {
        Json cnt = blockCounters();
        double dt = ioPrevAt_ ? (double)(now - ioPrevAt_) : 0;
        bool rate = dt >= 5;
        for (size_t i = 0; i < scan.size(); i++) {
            Json& c = scan.at(i);
            std::string id = c.get("id").str();
            double rd = 0, wr = 0;
            int devs = 0;
            for (auto& d : c.get("blockDevs").elems()) {
                const Json& v = cnt.get(d.str());
                auto it = ioPrev_.find(d.str());
                if (!v.isArray() || it == ioPrev_.end()) continue;
                long long dr = v.at(0).i() - it->second.first, dw = v.at(1).i() - it->second.second;
                if (dr < 0 || dw < 0) continue;   // counters restarted (disk replaced)
                rd += dr * 512.0 / dt;
                wr += dw * 512.0 / dt;
                devs++;
            }
            auto& h = ioHist_[id];
            if (rate && devs) h.push_back({now, rd, wr});
            while (!h.empty() && h.front().t < now - 86400) h.pop_front();
            Json io = Json::object();
            io["interval"] = (long long)dt;
            if (rate && devs) { io["rd"] = (long long)rd; io["wr"] = (long long)wr; io["at"] = (long long)now; }
            const IoSample* p24 = nullptr;
            for (auto& x : h) if (!p24 || x.rd + x.wr > p24->rd + p24->wr) p24 = &x;
            if (p24) { io["peak24"] = (long long)(p24->rd + p24->wr); io["peak24At"] = (long long)p24->t; }
            // one peak per day for 7 days
            Json days = persist_.get("ioPeaks").get(id).isArray() ? persist_.get("ioPeaks").get(id) : Json::array();
            long long day = (long long)(now - now % 86400);
            if (rate && devs) {
                Json nd = Json::array();
                bool found = false;
                for (auto& x : days.elems()) {
                    if (x.get("day").i() < day - 6 * 86400) continue;
                    Json y = x;
                    if (y.get("day").i() == day) { found = true; if (rd + wr > y.get("v").num()) { y["v"] = (long long)(rd + wr); y["at"] = (long long)now; } }
                    nd.push(y);
                }
                if (!found) { Json y = Json::object(); y["day"] = day; y["v"] = (long long)(rd + wr); y["at"] = (long long)now; nd.push(y); }
                persist_["ioPeaks"][id] = nd;
                days = nd;
            }
            const Json* p7 = nullptr;
            for (auto& x : days.elems()) if (!p7 || x.get("v").num() > p7->get("v").num()) p7 = &x;
            if (p7) { io["peak7"] = p7->get("v"); io["peak7At"] = p7->get("at"); }
            // the last hour, for the small curve under the live value (MB/s)
            Json spark = Json::array();
            for (auto& x : h) if (x.t >= now - 3600) spark.push((long long)((x.rd + x.wr) / 1e6 + 0.5));
            io["spark"] = spark;
            c["io"] = io;
        }
        ioPrev_.clear();
        for (auto& kv : cnt.items()) ioPrev_[kv.first] = {kv.second.at(0).i(), kv.second.at(1).i()};
        ioPrevAt_ = now;
    }

    static Json obj(const char* k, const Json& v) { Json o = Json::object(); o[k] = v; return o; }

    // ------------------------------------------------------------ PCIe errors (AER)
    // Uncorrectable errors (a TLP lost, the card may have to be reset) raise an alert at once;
    // corrected ones (retried by the link) only when they become frequent: a few are normal.
    static long long bitCount(long long v) { long long n = 0; for (; v; v &= v - 1) n++; return n; }

    void trackAer(Json& c, time_t now) {
        std::string id = c.get("id").str();
        AerTrack& t = aer_[id];
        Json& l = c["pcie"];
        Json a = l.get("aer").isObject() ? l.get("aer") : Json::object();
        std::string src = a.get("source").str();
        long long dCor = 0, dNf = 0, dF = 0;
        Json saved = persist_.get("aer").get(id);
        bool sameBoot = saved.isObject() && std::llabs(saved.get("boot").i() - (long long)bootTime_) < 120;
        if (src == "sysfs") {
            long long cor = a.get("cor").i(), nf = a.get("nonfatal").i(), f = a.get("fatal").i();
            if (!t.init && sameBoot) { t.cor = saved.get("cor").i(); t.nonfatal = saved.get("nonfatal").i(); t.fatal = saved.get("fatal").i(); t.init = true; }
            if (t.init) { dCor = std::max(0LL, cor - t.cor); dNf = std::max(0LL, nf - t.nonfatal); dF = std::max(0LL, f - t.fatal); }
            t.cor = cor; t.nonfatal = nf; t.fatal = f;
        } else if (src == "config") {
            // latched status bits: only bits that appear while we watch are news (Unsupported Request
            // and Advisory Non-Fatal are left by enumeration and probes on many boards)
            long long cor = a.get("cor").i() & ~(1LL << 13), nf = a.get("nonfatal").i() & ~(1LL << 20), f = a.get("fatal").i() & ~(1LL << 20);
            if (!t.init && sameBoot) { t.corBits = saved.get("corBits").i(); t.ncBits = saved.get("ncBits").i(); t.fBits = saved.get("fBits").i(); t.init = true; }
            if (t.init) { dCor = (cor & ~t.corBits) ? 1 : 0; dNf = bitCount(nf & ~t.ncBits); dF = bitCount(f & ~t.fBits); }
            t.corBits = cor; t.ncBits = nf; t.fBits = f;
            a["corSinceBoot"] = cor != 0; a["uncSinceBoot"] = (nf | f) != 0;
        }
        if (!src.empty() && src != t.src) {   // first reading, or another source: a baseline, not news
            if (!t.src.empty()) { dCor = dNf = dF = 0; }
            t.src = src;
        }
        if (!src.empty()) t.init = true;   // a failed reading (helper restarting) is no baseline
        t.events += dCor;
        t.samples.push_back({now, t.events});
        while (t.samples.size() > 2 && t.samples.front().first < now - 3660) t.samples.pop_front();
        long long rate = 0;
        for (auto& x : t.samples) if (x.first >= now - 3600) { rate = t.events - x.second; break; }
        if (dNf || dF) pcieError(id, now, src, dNf, dF);
        Json k = Json::object();
        k["boot"] = (long long)bootTime_;
        k["cor"] = t.cor; k["nonfatal"] = t.nonfatal; k["fatal"] = t.fatal;
        k["corBits"] = t.corBits; k["ncBits"] = t.ncBits; k["fBits"] = t.fBits;
        persist_["aer"][id] = k;
        if (src.empty() && !t.kernelCor && !t.kernelUnc) return;
        if (src.empty()) a["source"] = "kernel";
        a["corRate"] = rate;
        a["kernelCor"] = t.kernelCor;
        a["kernelUnc"] = t.kernelUnc;
        l["aer"] = a;
    }

    void pcieError(const std::string& card, time_t t, const std::string& source, long long nonfatal, long long fatal) {
        Json p = Json::object();
        p["source"] = source;
        p["nonfatal"] = nonfatal;
        p["fatal"] = fatal;
        p["at"] = (long long)t;
        std::string sev = fatal ? "crit" : "warn";
        forceRaid_ = true;
        std::string id = "aer:" + card;
        Json* a = find(id);
        if (!rule("pcie_errors") || a) addEvent(t, sev, "pcie_errors", p, card);   // raise() records it otherwise
        if (!rule("pcie_errors")) return;
        if (a) {
            if (sevRank(sev) > sevRank(a->get("sev").str())) (*a)["sev"] = sev;
            (*a)["params"] = p; (*a)["last"] = (long long)t; (*a)["count"] = a->get("count").i(1) + 1; (*a)["ack"] = false; notify(*a);
        } else raise(id, "pcie_errors", sev, card, p, t);
    }

    // "mpt3sas 0000:03:00.0: PCIe Bus Error: severity=Corrected, type=Physical Layer, id=0300(Receiver ID)"
    // (also reported by the root port or switch above the card). Only where sysfs has no counters,
    // else the same error would count twice.
    bool kernelAer(const std::string& msg, time_t t, time_t now, bool first) {
        std::string l = lower(msg);
        if (!contains(l, "pcie bus error")) return false;
        std::string card;
        for (auto& c : cards_.elems()) {
            const Json& pl = c.get("pcie");
            for (const std::string& a : {c.get("id").str(), pl.get("slot").str(), pl.get("root").str()})
                if (!a.empty() && contains(msg, a)) { card = c.get("id").str(); break; }
            if (!card.empty()) { if (pl.get("aer").get("source").str() == "sysfs") return true; break; }
        }
        if (card.empty()) return true;
        AerTrack& tr = aer_[card];
        bool cor = contains(l, "severity=corrected");
        if (cor) { tr.kernelCor++; tr.events++; } else tr.kernelUnc++;
        for (size_t i = 0; i < cards_.size(); i++) {
            if (cards_.at(i).get("id").str() != card) continue;
            Json& a = cards_.at(i)["pcie"]["aer"];
            if (!a.isObject()) { a = Json::object(); a["source"] = "kernel"; }
            a["kernelCor"] = tr.kernelCor;
            a["kernelUnc"] = tr.kernelUnc;
        }
        if (cor) return true;
        if (!first || now - t < 86400) pcieError(card, t, "kernel", contains(l, "fatal") && !contains(l, "non-fatal") ? 0 : 1, contains(l, "fatal") && !contains(l, "non-fatal") ? 1 : 0);
        return true;
    }

    // ------------------------------------------------------------ controller event log (storcli)
    std::string storcliText(int ctl, const std::string& q, bool* ok) {
        Json req = Json::object();
        req["op"] = "storcli";
        req["ctl"] = ctl;
        req["q"] = q;
        req["prefer"] = settings_.get("storcli").get("prefer");
        if (!inStorcli_) { inStorcli_ = true; if (handleRequests()) writeState(time(nullptr)); inStorcli_ = false; }
        Json r = helperCall(req, 120);
        helperGlitch(r);
        *ok = r.get("ok").b();
        debugLine("storcli", fmt("/c%d %s: %s, %lld ms, %zu bytes", ctl, q.c_str(), *ok ? "ok" : "FAILED", r.get("ms").i(), r.get("out").str().size()));
        if (r.has("out")) writeFileAtomic(run_ + "/storcli/c" + std::to_string(ctl) + "-" + q + ".txt", maskHexRuns(maskSerials(r.get("out").str())));
        return r.get("out").str();
    }

    // Warnings and worse from the controller's own log go to the event list; critical ones that no
    // other rule covers (disks, arrays, cache protection have their own) raise an alert.
    void readEvents(const std::string& id, int ctl, time_t now) {
        bool ok = false;
        std::string text = storcliText(ctl, "events", &ok);
        if (!ok) return;
        Json list = storcliEvents(text);
        if (!list.size()) return;
        long long last = persist_.get("evSeq").get(id).i(-1), maxSeq = -1;
        for (auto& e : list.elems()) maxSeq = std::max(maxSeq, e.get("seq").i());
        bool first = last < 0 || maxSeq < last;   // never read, or the log was cleared
        std::vector<Json> news;
        for (auto& e : list.elems()) if (e.get("cls").i() >= 1 && (first || e.get("seq").i() > last)) news.push_back(e);
        std::sort(news.begin(), news.end(), [](const Json& a, const Json& b) { return a.get("seq").i() < b.get("seq").i(); });
        // warnings can be chatty (resets, timeouts during a disk's spin-up): the 10 latest of each read
        {
            std::vector<Json> keep;
            long long warnings = 0;
            for (auto& e : news) if (e.get("cls").i() < 2) warnings++;
            for (auto& e : news) if (e.get("cls").i() >= 2 || warnings-- <= 10) keep.push_back(e);
            news.swap(keep);
        }
        for (auto& e : news) {
            time_t at = e.get("at").i(0) > 0 ? (time_t)e.get("at").i() : now;
            if (at > now + 86400) at = now;
            if (first && now - at > 7 * 86400) continue;
            Json p = Json::object();
            p["desc"] = e.get("desc"); p["cls"] = e.get("cls"); p["code"] = e.get("code"); p["seq"] = e.get("seq");
            long long cls = e.get("cls").i();
            std::string d = " " + lower(e.get("desc").str()) + " ";
            bool covered = false;   // disks, arrays and cache protection have their own rules
            for (const char* w : {" pd ", "pd ", " vd ", "vd ", "rebuild", "bbu", "battery", "cachevault", "patrol", "consistency", "foreign"})
                if (contains(d, w)) covered = true;
            std::string aid = "ctlev:" + id;
            Json* a = find(aid);
            bool alert = !first && cls >= 2 && !covered && rule("ctl_event");
            if (!alert || a) addEvent(at, cls >= 2 ? "crit" : "warn", "ctl_event", p, id);   // raise() records it otherwise
            if (!alert) continue;
            p["at"] = (long long)at;
            if (a) { (*a)["params"] = p; (*a)["last"] = (long long)at; (*a)["count"] = a->get("count").i(1) + 1; (*a)["ack"] = false; notify(*a); }
            else raise(aid, "ctl_event", "crit", id, p, at);
        }
        persist_["evSeq"][id] = maxSeq;
    }

    void mergeStorcli(Json& c, const Json& s) {
        if (s.has("storcli")) {
            Json st = s.get("storcli");
            c["storcli"] = st;
            if (c.get("board").str().empty() && s.has("board")) { c["board"] = s.get("board"); c["name"] = s.get("name"); }
            if (c.get("kind").str() == "raid" && !st.get("fwPackage").str().empty()) c["fw"] = st.get("fwPackage");
            if (c.get("fw").str().empty()) c["fw"] = s.get("fw");
            if (c.get("bios").str().empty()) c["bios"] = s.get("bios");
        }
        if (s.has("raid")) c["raid"] = s.get("raid");
        if (s.has("enclosures")) c["enclosures"] = s.get("enclosures");
        if (s.has("temp")) { c["temp"] = s.get("temp"); c["tempAt"] = s.get("tempAt"); }
        auto it = storcliCtl_.find(c.get("id").str());
        if (it != storcliCtl_.end()) c["storcliCtl"] = it->second;
        auto vt = vendorCtl_.find(c.get("id").str());
        if (vt != vendorCtl_.end()) c["toolCtl"] = vt->second.second;
        if (c.get("model").str().empty() && c.get("board").str().empty() && s.get("storcli").has("model")) { c["board"] = s.get("storcli").get("model"); c["name"] = s.get("storcli").get("model"); }
        if (c.get("fw").str().empty() && s.get("storcli").has("fw")) c["fw"] = s.get("storcli").get("fw");
        std::string tool = c.get("tool").str();
        // other vendors: one light per physical drive, named after its bay
        if (tool != "storcli" && tool != "perccli" && !tool.empty() && c.get("ports").size() == 0 && s.get("raid").get("pds").size()) {
            Json ports = Json::array();
            int i = 0;
            for (auto& pd : s.get("raid").get("pds").elems()) {
                Json p = Json::object();
                std::string sk = pd.get("stateKey").str();
                p["phy"] = i++;
                p["linked"] = true;
                p["state"] = sk == "failed" || sk == "offline" || pd.get("smart").b() || pd.get("mediaErr").i() > 0 ? "errors" : "ok";
                p["pd"] = pd.get("slot");
                ports.push(p);
            }
            c["ports"] = ports;
            c["portsFromPd"] = true;
        }
        // MegaRAID: port lights from the physical drives (EID:Slt, slot = port)
        if ((tool == "storcli" || tool == "perccli" || tool.empty()) && c.get("kind").str() == "raid" && c.get("ports").size() == 0) {
            int n = 8;
            const Json& bp = s.get("storcli").get("backendPorts");
            if (bp.isNumber() && bp.i() > 0) n = (int)bp.i();
            Json ports = Json::array();
            for (int i = 0; i < n; i++) {
                Json p = Json::object();
                p["phy"] = i;
                p["state"] = "free";
                p["linked"] = false;
                for (auto& pd : s.get("raid").get("pds").elems()) {
                    std::string slot = pd.get("slot").str();
                    if (atoi(slot.substr(slot.find(':') + 1).c_str()) == i) {
                        p["linked"] = true;
                        std::string sk = pd.get("stateKey").str();
                        p["state"] = sk == "failed" || sk == "offline" || pd.get("smart").b() || pd.get("mediaErr").i() > 0 ? "errors" : "ok";
                        p["pd"] = slot;
                    }
                }
                ports.push(p);
            }
            c["ports"] = ports;
            c["portsFromPd"] = true;
        }
    }

    // ------------------------------------------------------------ storcli
    void readStorcliFull(time_t now) {
        readVendorFull(now);
        if (storcliReady()) readStorcliOnly(now);
        mergeAll();
    }

    void mergeAll() {
        for (size_t i = 0; i < cards_.size(); i++) {
            auto it = storcliCache_.find(cards_.at(i).get("id").str());
            if (it != storcliCache_.end()) mergeStorcli(cards_.at(i), it->second);
        }
    }

    void readStorcliOnly(time_t now) {
        mapControllers();
        for (auto& kv : storcliCtl_) {
            Json& data = storcliCache_[kv.first];
            int ctl = kv.second;
            bool kind_raid = false;
            for (auto& c : cards_.elems()) if (c.get("id").str() == kv.first) kind_raid = c.get("kind").str() == "raid";
            if (data.get("storcli").has("temp")) { data["temp"] = data.get("storcli").get("temp"); data["tempAt"] = (long long)now; recordTemp(kv.first, (int)data.get("temp").i(), now); }
            else readTempOf(kv.first, ctl, now, data);
            bool ok = false;
            // backplane / disk shelf sensors (SES). A card with none (plain cables to the disks)
            // answers "Enclosure not found" after 5 to 10 s: ask it again only every 6 hours.
            if (noEnclUntil_[kv.first] <= now) {
                Json eall = storcli(ctl, "eall", &ok);
                if (ok) data["enclosures"] = storcliEnclosures(eall);
                else if (contains(lastStorcliOut_, "Enclosure not found")) { data["enclosures"] = Json::array(); noEnclUntil_[kv.first] = now + 6 * 3600; }
            }
            if (!kind_raid) continue;
            Json vall = storcli(ctl, "vall", &ok);
            if (ok) applyStorcliVd(data, vall);
            Json pall = storcli(ctl, "pall", &ok);
            if (ok) { applyStorcliPd(data, pall); readSmart(kv.first, "megaraid", data); recordDiskTemps(kv.first, data, now); }
            Json cv = storcli(ctl, "cv", &ok);
            if (ok) applyStorcliCv(data, cv);
            else {
                Json bbu = storcli(ctl, "bbu", &ok);
                if (ok) { applyStorcliCv(data, bbu); data["raid"]["cv"]["bbu"] = true; }
            }
            Json pr = storcli(ctl, "patrol", &ok), cc = storcli(ctl, "cc", &ok);
            applyStorcliBg(data, pr, cc, Json());
            readEvents(kv.first, ctl, now);
        }
        for (size_t i = 0; i < cards_.size(); i++) {
            auto it = storcliCache_.find(cards_.at(i).get("id").str());
            if (it != storcliCache_.end()) mergeStorcli(cards_.at(i), it->second);
        }
    }

    void readTempOf(const std::string& id, int ctl, time_t now, Json& data) {
        bool ok = false;
        int v = -1;
        if (!noTempQuery_.count(id)) {
            Json t = storcli(ctl, "temp", &ok);
            v = ok ? storcliTemperature(t) : -1;
            if (v < 0) noTempQuery_.insert(id);   // HBAs answer only through "show all"
        }
        if (v < 0) {
            Json all = storcli(ctl, "all", &ok);
            v = ok ? storcliTemperature(all) : -1;
        }
        if (v >= 0) {
            data["temp"] = v;
            data["tempAt"] = (long long)now;
            recordTemp(id, v, now);
        } else {
            data["temp"] = Json();
        }
    }

    void readTemps(time_t now) {
        readVendorTemps(now);
        if (storcliReady()) {
            if (storcliCtl_.empty()) mapControllers();
            for (auto& kv : storcliCtl_) readTempOf(kv.first, kv.second, now, storcliCache_[kv.first]);
        }
        mergeAll();
    }

    void recordTemp(const std::string& id, int v, time_t now) {
        auto& dq = temps_[id];
        dq.push_back({now, v});
        while (!dq.empty() && dq.front().first < now - 86400) dq.pop_front();
        int fd = open((var_ + "/history/temps.csv").c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0644);
        if (fd >= 0) {
            std::string l = std::to_string((long long)now) + "," + id + "," + std::to_string(v) + "\n";
            if (write(fd, l.data(), l.size()) < 0) {}
            close(fd);
        }
    }

    // ------------------------------------------------------------ kernel log
    void readKernel(time_t now) {
        Json recs = Json::array();
        long long last = kmsgSeq_;
        // the package account may read /dev/kmsg when dmesg_restrict is off; else through the helper
        int fd = -1;
#ifdef STA_DEV
        if (envStr("STA_KMSG").empty())
#endif
            fd = open("/dev/kmsg", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd >= 0) {
            kmsgSource_ = "direct";
            char buf[8192];
            for (int i = 0; i < 20000; i++) {
                ssize_t n = read(fd, buf, sizeof buf - 1);
                if (n < 0 && errno == EPIPE) continue;
                if (n <= 0) break;
                buf[n] = 0;
                long long seq = 0, us = 0;
                char* semi = strchr(buf, ';');
                if (!semi || sscanf(buf, "%*d,%lld,%lld", &seq, &us) != 2 || seq <= kmsgSeq_) continue;
                last = std::max(last, seq);
                std::string msg(semi + 1);
                msg = msg.substr(0, msg.find('\n'));
                if (!kmsgInteresting(msg) && !contains(lower(msg), "mpt")) continue;
                Json r = Json::object(); r["seq"] = seq; r["us"] = us; r["msg"] = msg;
                recs.push(r);
            }
            close(fd);
        } else if (helper_.get("ok").b()) {
            kmsgSource_ = "helper";
            Json req = Json::object();
            req["op"] = "kmsg";
            req["since"] = kmsgSeq_;
            Json r = helperCall(req, 20);
            if (!r.get("ok").b()) return;
            recs = r.get("records");
            last = std::max(last, r.get("last").i(kmsgSeq_));
        } else {
            kmsgSource_ = "";
            return;
        }
        bool first = kmsgSeq_ < 0;
        kmsgSeq_ = std::max(last, 0LL);   // read once: later records are news, even if the log had nothing for us yet
        for (auto& r : recs.elems()) {
            time_t t = bootTime_ + (time_t)(r.get("us").i() / 1000000);
            kernelRecord(r.get("msg").str(), t, now, first);
        }
    }

    std::string cardForKernel(const std::string& msg) {
        // megaraid_sas 0000:02:00.0: ...   mpt3sas_cm0: ...
        for (auto& c : cards_.elems()) if (contains(msg, c.get("id").str())) return c.get("id").str();
        size_t p = msg.find("sas_cm");
        if (p != std::string::npos) {
            int idx = atoi(msg.c_str() + p + 6);
            std::string drv = msg.substr(0, msg.find("_cm"));
            std::vector<std::pair<long long, std::string>> hosts;
            for (auto& c : cards_.elems()) if (c.get("driver").str() == drv) hosts.push_back({c.get("host").i(), c.get("id").str()});
            std::sort(hosts.begin(), hosts.end());
            if (idx >= 0 && (size_t)idx < hosts.size()) return hosts[(size_t)idx].second;
        }
        return "";
    }

    void kernelRecord(const std::string& msg, time_t t, time_t now, bool first) {
        std::string l = lower(msg), card = cardForKernel(msg);
        bool reset = (contains(l, "diag reset") && contains(l, "success")) || contains(l, "ocr is requested") || contains(l, "reset successful") ||
                     contains(l, "adapter reset") || contains(l, "controller reset");
        debugLine("kmsg", msg);
        if (kernelAer(msg, t, now, first)) return;
        if (reset) {
            if (!first || now - t < 7 * 86400) controllerReset(card, t, "kernel", 1);
            return;
        }
        if (contains(l, "temperature") && (contains(l, "crit") || contains(l, "threshold"))) {
            if (!first) addEvent(t, "warn", "kernel", obj("msg", msg.substr(0, 300)), card);
            return;
        }
        if (contains(l, "/crit)") || contains(l, "/fatal)") || contains(l, "fault_state") || contains(l, "fault state")) {
            if (!first) addEvent(t, "crit", "kernel", obj("msg", msg.substr(0, 300)), card);
            forceRaid_ = true;
        } else if (contains(l, "megaraid") && (contains(l, "/warn)") || contains(l, "degraded") || contains(l, "rebuild"))) {
            if (!first) addEvent(t, "warn", "kernel", obj("msg", msg.substr(0, 300)), card);
            forceRaid_ = true;
        }
    }

    void controllerReset(const std::string& card, time_t t, const std::string& source, long long count) {
        auto it = lastResetEvent_.find(card);
        if (it != lastResetEvent_.end() && std::abs((long long)(t - it->second)) < 300) return;   // same reset, seen twice
        lastResetEvent_[card] = t;
        Json p = Json::object();
        p["source"] = source;
        p["count"] = count;
        p["at"] = (long long)t;
        std::string id = "reset:" + card;
        if (!rule("ctl_reset") || find(id)) addEvent(t, "warn", "ctl_reset", p, card);   // raise() records it otherwise
        if (rule("ctl_reset")) {
            Json* a = find(id);
            if (a) { (*a)["params"] = p; (*a)["last"] = (long long)t; (*a)["count"] = (*a).get("count").i(1) + 1; (*a)["ack"] = false; notify(*a); }
            else raise(id, "ctl_reset", "warn", card, p, t);
        }
    }

    // ------------------------------------------------------------ alerts
    bool rule(const char* r) { return settings_.get("rules").get(r).b(true); }

    Json* find(const std::string& id) {
        for (size_t i = 0; i < alerts_.size(); i++) if (alerts_.at(i).get("id").str() == id) return &alerts_.at(i);
        return nullptr;
    }

    bool anyTempAlert() {
        for (auto& a : alerts_.elems()) if (a.get("rule").str() == "temperature") return true;
        return false;
    }

    void raise(const std::string& id, const std::string& ruleName, const std::string& sev, const std::string& card, const Json& params, time_t t = 0) {
        time_t now = time(nullptr);
        if (!t) t = now;
        Json* a = find(id);
        if (a) {
            (*a)["params"] = params;
            (*a)["last"] = (long long)now;
            if (sevRank(sev) > sevRank(a->get("sev").str())) {
                (*a)["sev"] = sev;
                addEvent(now, sev, ruleName, params, card);
                if (!a->get("ack").b() || sevRank(sev) > sevRank(a->get("ackSev").str())) { (*a)["ack"] = false; notify(*a); }
            } else if (sevRank(sev) < sevRank(a->get("sev").str())) {
                (*a)["sev"] = sev;
            }
            return;
        }
        Json n = Json::object();
        n["id"] = id;
        n["rule"] = ruleName;
        n["sev"] = sev;
        n["card"] = card;
        n["cardName"] = cardName(card);
        n["since"] = (long long)t;
        n["last"] = (long long)now;
        n["ack"] = false;
        n["params"] = params;
        alerts_.push(n);
        addEvent(t, sev, ruleName, params, card);
        logLine("alert", "raised " + id + " (" + sev + ") " + params.dump());
        notify(alerts_.at(alerts_.size() - 1));
        saveAll();
    }

    void clear(const std::string& id, time_t now) {
        Json keep = Json::array();
        bool changed = false;
        for (auto& a : alerts_.elems()) {
            if (a.get("id").str() != id) { keep.push(a); continue; }
            Json r = a;
            r["end"] = (long long)now;
            r["duration"] = (long long)(now - a.get("since").i());
            resolved_.push(r);
            Json p = a.get("params");
            p["rule"] = a.get("rule");
            addEvent(now, "ok", "resolved", p, a.get("card").str());
            logLine("alert", "resolved " + id);
            sendNotify("resolved_" + a.get("rule").str(), {a.get("cardName").str()});
            changed = true;
        }
        if (changed) { alerts_ = keep; saveAll(); }
    }

    void evaluate(time_t now) {
        const Json& T = settings_.get("temps");
        int hyst = (int)settings_.get("hysteresis").i(5);
        std::set<std::string> live;
        for (auto& c : cards_.elems()) {
            std::string id = c.get("id").str(), kind = c.get("kind").str();
            Json th = T.get("cards").get(id).isObject() ? T.get("cards").get(id) : T.get(kind);
            int warn = (int)th.get("warn").i(80), crit = (int)th.get("crit").i(90);
            // temperature
            if (rule("temperature") && c.get("temp").isNumber()) {
                int t = (int)c.get("temp").i();
                std::string aid = "temp:" + id;
                Json* a = find(aid);
                Json p = Json::object();
                p["temp"] = t; p["warn"] = warn; p["crit"] = crit;
                if (t >= crit) {
                    if (!a || a->get("sev").str() != "crit") p["critSince"] = (long long)now;
                    else p["critSince"] = a->get("params").get("critSince");
                    raise(aid, "temperature", "crit", id, p);
                    a = find(aid);
                    if (a && settings_.get("critical").get("repeat").b() && settings_.get("notify").get("desktop").b() &&
                        now - a->get("notified").i(now) >= settings_.get("critical").get("repeatMin").i(30) * 60)
                        notify(*a);
                } else if (t >= warn) raise(aid, "temperature", a && a->get("sev").str() == "crit" && t >= crit - hyst ? "crit" : "warn", id, p);
                else if (a && t < warn - hyst) clear(aid, now);
                else if (a) { (*a)["params"]["temp"] = t; if (a->get("sev").str() == "crit" && t < crit - hyst) (*a)["sev"] = "warn"; }
            }
            // PCIe link
            const Json& l = c.get("pcie");
            if (rule("pcie_reduced") && l.get("reduced").b()) {
                Json p = Json::object();
                p["gen"] = l.get("gen"); p["width"] = l.get("width"); p["maxGen"] = l.get("bestGen"); p["maxWidth"] = l.get("bestWidth");
                raise("pcie:" + id, "pcie_reduced", "warn", id, p);
                live.insert("pcie:" + id);
            }
            // ports
            for (auto& port : c.get("ports").elems()) {
                if (c.get("portsFromPd").b()) break;
                std::string ph = std::to_string(port.get("phy").i());
                long long ra = port.get("rateA").i(), rb = port.get("rateB").i();
                bool watched = port.get("watchUntil").i() > now;
                long long lw = settings_.get("link").get("warn").i(50), lc = settings_.get("link").get("crit").i(500);
                long long sw = settings_.get("sync").get("warn").i(1), sc = settings_.get("sync").get("crit").i(10);
                if (watched) { lw = 1; sw = 1; }
                Json p = Json::object();
                p["phy"] = port.get("phy");
                p["rate"] = ra;
                p["threshold"] = lw;
                p["connector"] = "C" + std::to_string(port.get("phy").i() / 4);
                p["bay"] = port.get("disk").get("dev");
                if (rule("link_errors") && ra >= lw) { raise("link:" + id + ":" + ph, "link_errors", ra >= lc ? "crit" : "warn", id, p); live.insert("link:" + id + ":" + ph); }
                Json q = p;
                q["rate"] = rb;
                q["threshold"] = sw;
                if (rule("sync_errors") && rb >= sw) { raise("sync:" + id + ":" + ph, "sync_errors", rb >= sc ? "crit" : "warn", id, q); live.insert("sync:" + id + ":" + ph); }
            }
            // RAID
            const Json& raid = c.get("raid");
            for (auto& vd : raid.get("vds").elems()) {
                std::string sk = vd.get("stateKey").str();
                if (rule("vd_degraded") && !sk.empty() && sk != "optimal") {
                    Json p = Json::object();
                    p["vd"] = vd.get("id"); p["type"] = vd.get("type"); p["state"] = vd.get("state");
                    for (auto& pd : raid.get("pds").elems()) if (pd.get("stateKey").str() == "failed" || pd.get("stateKey").str() == "rebuild") p["pd"] = pd.get("slot");
                    std::string aid = "vd:" + id + ":" + std::to_string(vd.get("id").i());
                    raise(aid, "vd_degraded", "crit", id, p);
                    live.insert(aid);
                }
            }
            for (auto& pd : raid.get("pds").elems()) {
                std::string sk = pd.get("stateKey").str();
                bool bad = sk == "failed" || pd.get("smart").b() || pd.get("predFail").i() > 0;
                if (rule("pd_failed") && bad) {
                    Json p = Json::object();
                    p["slot"] = pd.get("slot"); p["state"] = pd.get("state"); p["smart"] = pd.get("smart"); p["model"] = pd.get("model");
                    std::string aid = "pd:" + id + ":" + pd.get("slot").str();
                    raise(aid, "pd_failed", "crit", id, p);
                    live.insert(aid);
                }
            }
            const Json& cv = raid.get("cv");
            if (rule("cache_protection") && cv.isObject() && !cv.get("state").str().empty()) {
                std::string s = lower(cv.get("state").str());
                // storcli "Optimal", arcconf "Optimal"/"Ready", ssacli "OK"
                if ((s != "optimal" && s != "ready" && s != "ok") || cv.get("replace").b()) {
                    Json p = Json::object();
                    p["state"] = cv.get("state"); p["model"] = cv.get("model");
                    raise("cv:" + id, "cache_protection", "warn", id, p);
                    live.insert("cv:" + id);
                }
            }
            const Json& sc = c.get("storcli");
            long long ce = sc.get("memCorrectable").i(0), ue = sc.get("memUncorrectable").i(0);
            if (rule("mem_errors") && (ce > 0 || ue > 0)) {
                Json p = Json::object();
                p["correctable"] = ce; p["uncorrectable"] = ue;
                raise("mem:" + id, "mem_errors", ue > 0 ? "crit" : "warn", id, p);
                live.insert("mem:" + id);
            }
            // drives of a configuration from another controller, not imported
            Json foreign = Json::array();
            for (auto& pd : raid.get("pds").elems()) if (pd.get("foreign").b()) foreign.push(pd.get("slot"));
            if (rule("foreign_config") && foreign.size()) {
                Json p = Json::object();
                p["count"] = (long long)foreign.size(); p["slots"] = foreign;
                raise("foreign:" + id, "foreign_config", "warn", id, p);
                live.insert("foreign:" + id);
            }
            // hot spares: an alert when there are fewer than ever seen (one took over a failed disk)
            if (raid.get("pds").size()) {
                long long n = 0;
                for (auto& pd : raid.get("pds").elems()) if (pd.get("stateKey").str() == "hotspare") n++;
                long long base = persist_.get("spares").get(id).i(-1);
                if (n > base) { persist_["spares"][id] = n; base = n; }
                if (rule("spare_used") && n < base) {
                    Json p = Json::object();
                    p["spares"] = n; p["was"] = base;
                    raise("spare:" + id, "spare_used", "warn", id, p);
                    live.insert("spare:" + id);
                }
            }
            // controller status (storcli "Needs Attention", ssacli/arcconf not OK) that no other alert explains
            std::string cst = lower(sc.get("status").str());
            if (rule("ctl_status") && !cst.empty() && cst != "optimal" && cst != "ok" && cst != "good" && cst != "okay") {
                bool explained = false;
                for (auto& x : live) if (x != "pcie:" + id && contains(x, id)) explained = true;
                if (!explained) {
                    raise("ctlst:" + id, "ctl_status", "warn", id, obj("status", sc.get("status")));
                    live.insert("ctlst:" + id);
                }
            }
            evaluateDisks(c, now, live);
            evaluateEnclosures(c, live);
            // corrected PCIe errors: frequent ones mean a marginal slot, riser or card seating
            long long corRate = l.get("aer").get("corRate").i(0), corWarn = settings_.get("pcie").get("corWarn").i(10);
            if (rule("pcie_corrected") && corRate >= corWarn) {
                Json p = Json::object();
                p["rate"] = corRate; p["threshold"] = corWarn;
                raise("aercor:" + id, "pcie_corrected", "warn", id, p);
                live.insert("aercor:" + id);
            }
        }
        // clear what is no longer true (temperature, missing and resets clear themselves)
        std::vector<std::string> toClear;
        for (auto& a : alerts_.elems()) {
            std::string r = a.get("rule").str(), aid = a.get("id").str();
            if (r == "temperature" || r == "card_missing") continue;
            if (r == "ctl_reset" || r == "pcie_errors" || r == "ctl_event") {
                long long age = now - a.get("last").i();
                if (age > (a.get("ack").b() ? 3 * 86400 : 7 * 86400)) toClear.push_back(aid);
                continue;
            }
            if (!live.count(aid)) {
                // a disabled rule or a card not read yet: keep RAID alerts until storcli says otherwise
                bool raidRule = r == "vd_degraded" || r == "pd_failed" || r == "cache_protection" || r == "mem_errors" ||
                                r == "foreign_config" || r == "spare_used" || r == "ctl_status" || r == "pd_health" || r == "pd_temp" || r == "enclosure";
                if (raidRule && !toolReadyFor(a.get("card").str())) continue;
                if (r == "link_errors" || r == "sync_errors" || r == "pcie_corrected") {
                    // a link alert ends after one hour below the threshold
                    if (now - a.get("last").i() < 3600) continue;
                }
                toClear.push_back(aid);
            }
        }
        for (auto& id : toClear) clear(id, now);
        if (!rule("temperature")) for (auto& a : alerts_.elems()) if (a.get("rule").str() == "temperature") toClear.push_back(a.get("id").str());
    }

    // ------------------------------------------------------------ disks behind RAID cards
    std::string driverOf(const std::string& id) {
        for (auto& c : cards_.elems()) if (c.get("id").str() == id) return c.get("driver").str();
        return "";
    }

    static std::string squash(const std::string& s) { std::string o; for (char ch : s) if (!isspace((unsigned char)ch)) o += (char)toupper((unsigned char)ch); return o; }

    // smartctl's text without the disk's identity (serial number, WWN), for the diagnostic file
    static std::string maskSmart(const std::string& text) {
        std::istringstream in(text);
        std::string out;
        for (std::string l; std::getline(in, l);) {
            std::string k = lower(l);
            if (startsWith(k, "serial number:") || startsWith(k, "lu wwn device id:") || startsWith(k, "logical unit id:")) l = l.substr(0, l.find(':') + 1) + " ***";
            out += l + "\n";
        }
        return out;
    }

    // SMART data of the disks the card hides from DSM, with DSM's smartctl through the helper.
    // megaraid: the disk's device id (storcli DID); cciss (hpsa): the drive's index on the
    // controller. The answer is kept only if its serial number is the one the card reports.
    void readSmart(const std::string& id, const std::string& kind, Json& data) {
        if (!toolReady("smartctl")) return;
        Json& pds = data["raid"]["pds"];
        if (!pds.isArray() || !pds.size()) return;
        size_t n = pds.size();
        for (size_t i = 0; i < n; i++) {
            long long dev = kind == "megaraid" ? pds.at(i).get("did").i(-1) : (long long)i;
            if (dev < 0) continue;
            Json req = Json::object();
            req["op"] = "smart"; req["addr"] = id; req["kind"] = kind; req["n"] = dev;
            Json r = helperCall(req, 60);
            helperGlitch(r);
            debugLine("smart", fmt("%s %s,%lld: %s, exit %lld", id.c_str(), kind.c_str(), dev, r.get("ok").b() ? "ok" : "FAILED", r.get("exit").i()) +
                               (r.has("error") ? " " + r.get("error").str() : ""));
            if (r.has("out")) writeFileAtomic(run_ + "/storcli/smart-" + id + "-" + kind + std::to_string(dev) + ".txt", maskSmart(r.get("out").str()));
            if (!r.get("ok").b()) { if (r.get("error").str() == "no_smartctl") return; continue; }
            Json h = parseSmartctl(r.get("out").str());
            std::string sn = squash(h.get("serial").str());
            for (size_t j = 0; j < n; j++) {
                Json& p = pds.at(j);
                std::string psn = squash(p.get("serial").str());
                bool match = !sn.empty() && !psn.empty() ? (psn == sn || contains(psn, sn) || contains(sn, psn)) : (kind == "megaraid" && j == i);
                if (!match) continue;
                h.erase("serial");
                p["health"] = h;
                if (!p.get("temp").isNumber() || p.get("temp").i(-1) < 0) { if (h.has("temp")) p["temp"] = h.get("temp"); }
                break;
            }
        }
    }

    void recordDiskTemps(const std::string& id, const Json& data, time_t now) {
        std::string rows;
        for (auto& p : data.get("raid").get("pds").elems())
            if (p.get("temp").i(-1) > 0) rows += fmt("%lld,%s,%s,%lld\n", (long long)now, id.c_str(), p.get("slot").str().c_str(), p.get("temp").i());
        if (rows.empty()) return;
        int fd = open((var_ + "/history/disks.csv").c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0644);
        if (fd >= 0) { if (write(fd, rows.data(), rows.size()) < 0) {} close(fd); }
    }

    // grown defects (reallocated sectors, media errors) since they were last acknowledged,
    // sectors waiting for reallocation, SMART verdict; and the disks' temperature
    void evaluateDisks(const Json& c, time_t now, std::set<std::string>& live) {
        (void)now;
        std::string id = c.get("id").str();
        long long dw = settings_.get("disks").get("warn").i(55), dc = settings_.get("disks").get("crit").i(60);
        for (auto& pd : c.get("raid").get("pds").elems()) {
            std::string slot = pd.get("slot").str();
            const Json& h = pd.get("health");
            // the disk, not its bay (a replaced disk starts again from zero); hashed: persist.json is in the diagnostic
            std::string key = id + "/" + (pd.get("serial").str().empty() ? slot : sha256Hex(squash(pd.get("serial").str())).substr(0, 16));
            long long realloc = h.get("realloc").i(-1), media = pd.get("mediaErr").i(-1);
            Json base = persist_.get("pdBase").get(key);
            if (!base.isObject()) {
                base = Json::object();
                base["realloc"] = std::max(0LL, realloc); base["media"] = std::max(0LL, media);
                persist_["pdBase"][key] = base;
            }
            long long rw = base.get("realloc").i(0), mw = base.get("media").i(0);
            if (realloc >= 0 && realloc < rw) { rw = realloc; persist_["pdBase"][key]["realloc"] = realloc; }   // disk replaced in this bay
            if (media >= 0 && media < mw) { mw = media; persist_["pdBase"][key]["media"] = media; }
            long long pending = h.get("pending").i(0), unc = h.get("uncorrectable").i(0);
            bool failing = h.has("ok") && !h.get("ok").b(), grown = realloc > rw || media > mw;
            if (rule("pd_health") && (failing || h.has("failing") || pending > 0 || unc > 0 || grown)) {
                Json p = Json::object();
                p["slot"] = slot; p["model"] = pd.get("model"); p["key"] = key; p["ok"] = !failing;
                p["realloc"] = std::max(0LL, realloc); p["reallocWas"] = rw; p["media"] = std::max(0LL, media); p["mediaWas"] = mw;
                p["pending"] = pending; p["uncorrectable"] = unc;
                if (h.has("failing")) p["failing"] = h.get("failing");
                std::string aid = "pdh:" + id + ":" + slot;
                raise(aid, "pd_health", failing || h.has("failing") ? "crit" : "warn", id, p);
                live.insert(aid);
            }
            long long t = pd.get("temp").i(-1);
            std::string tid = "pdt:" + id + ":" + slot;
            Json* ta = find(tid);
            if (rule("pd_temp") && t > 0 && (t >= dw || (ta && t >= dw - 3))) {
                Json p = Json::object();
                p["slot"] = slot; p["model"] = pd.get("model"); p["temp"] = t; p["warn"] = dw; p["crit"] = dc;
                raise(tid, "pd_temp", t >= dc ? "crit" : "warn", id, p);
                live.insert(tid);
            }
        }
    }

    static bool sensorOk(const std::string& s) {
        std::string v = lower(trim(s));
        return v.empty() || v == "ok" || v == "optimal" || contains(v, "not installed") || contains(v, "not available") ||
               v == "unsupported" || v == "n/a" || v == "na" || v == "unknown" || v == "-";
    }

    void evaluateEnclosures(const Json& c, std::set<std::string>& live) {
        if (!rule("enclosure")) return;
        std::string id = c.get("id").str();
        for (auto& e : c.get("enclosures").elems()) {
            std::vector<std::string> bad;
            if (!sensorOk(e.get("state").str())) bad.push_back("state " + e.get("state").str());
            int i = 0;
            for (auto& s : e.get("fanList").elems()) { if (!sensorOk(s.get("status").str())) bad.push_back(fmt("fan %d %s", i, s.get("status").str().c_str())); i++; }
            i = 0;
            for (auto& s : e.get("psus").elems()) { if (!sensorOk(s.get("status").str())) bad.push_back(fmt("power supply %d %s", i, s.get("status").str().c_str())); i++; }
            i = 0;
            for (auto& s : e.get("temps").elems()) { if (!sensorOk(s.get("status").str())) bad.push_back(fmt("temperature sensor %d %s", i, s.get("status").str().c_str())); i++; }
            if (bad.empty()) continue;
            std::string what;
            for (auto& b : bad) what += (what.empty() ? "" : ", ") + b;
            Json p = Json::object();
            p["eid"] = e.get("eid"); p["what"] = what; p["prodId"] = e.get("prodId");
            std::string aid = "encl:" + id + ":" + std::to_string(e.get("eid").i());
            raise(aid, "enclosure", "warn", id, p);
            live.insert(aid);
        }
        for (auto& e : c.get("bays").elems()) {
            for (auto& s : e.get("slots").elems()) {
                std::string st = lower(s.get("status").str());
                if (!(s.get("fault").b() || st == "critical" || st == "noncritical" || st == "unrecoverable")) continue;
                Json p = Json::object();
                p["bay"] = s.get("slot"); p["dev"] = s.get("dev"); p["what"] = "bay " + std::to_string(s.get("slot").i()) + " " + s.get("status").str() + (s.get("fault").b() ? ", fault LED" : "");
                std::string aid = "bay:" + id + ":" + e.get("name").str() + "/" + s.get("comp").str();
                raise(aid, "enclosure", st == "critical" || st == "unrecoverable" ? "crit" : "warn", id, p);
                live.insert(aid);
            }
        }
    }

    // ------------------------------------------------------------ actions (the only writes)
    // locate LED of a disk, silencing a RAID alarm. The helper checks every argument again.
    Json action(const Json& req, time_t now) {
        Json res = Json::object();
        std::string id = req.get("card").str(), act = req.get("act").str(), user = req.get("user").str();
        const Json* card = nullptr;
        for (auto& c : cards_.elems()) if (c.get("id").str() == id) card = &c;
        if (!card) { res["ok"] = false; res["error"] = "no_such_card"; return res; }
        Json h = Json::object();
        h["op"] = "action"; h["act"] = act; h["user"] = user;
        h["prefer"] = settings_.get("storcli").get("prefer");
        std::string target = req.get("slot").str(), dev = req.get("dev").str(), tool = card->get("tool").str();
        if (tool.empty()) tool = "storcli";
        // a disk on an HBA, or any disk in a bay of an SES backplane the kernel knows: the enclosure class
        bool viaSes = false;
        if (!dev.empty() && act != "silence") {
            for (auto& e : card->get("bays").elems())
                for (auto& s : e.get("slots").elems())
                    if (s.get("dev").str() == dev) { h["tool"] = "ses"; h["encl"] = e.get("name"); h["comp"] = s.get("comp"); viaSes = true; }
            if (!viaSes) { res["ok"] = false; res["error"] = "no_bay"; return res; }
            target = dev;
        }
        if (!viaSes) {
            h["tool"] = tool;
            if (tool == "storcli" || tool == "perccli") {
                auto it = storcliCtl_.find(id);
                if (it == storcliCtl_.end()) { res["ok"] = false; res["error"] = "not_mapped"; return res; }
                h["ctl"] = it->second;
                size_t colon = target.find(':');
                std::string e = colon == std::string::npos ? "" : trim(target.substr(0, colon));
                h["eid"] = e.empty() ? -1LL : atoll(e.c_str());
                h["slot"] = atoll(target.substr(colon == std::string::npos ? 0 : colon + 1).c_str());
            } else if (tool == "ssacli") {
                auto it = vendorCtl_.find(id);
                if (it == vendorCtl_.end()) { res["ok"] = false; res["error"] = "not_mapped"; return res; }
                h["ctl"] = it->second.second;
                h["pd"] = target;
            } else { res["ok"] = false; res["error"] = "not_supported"; return res; }
        }
        res = helperCall(h, 60);
        helperGlitch(res);
        Json p = Json::object();
        p["slot"] = target; p["user"] = user; p["ok"] = res.get("ok").b();
        logLine("action", act + " " + id + " " + target + " by " + user + ": " + (res.get("ok").b() ? "done" : "failed " + res.get("error").str() + " " + res.get("out").str().substr(0, 300)));
        addEvent(now, res.get("ok").b() ? "info" : "warn", act, p, id);
        if (act == "silence" || !res.get("ok").b()) { if (!res.get("ok").b() && !res.has("error")) res["error"] = "tool_failed"; res.erase("out"); return res; }
        std::string key = id + "|" + target;
        if (act == "locate_on") {
            Json l = h;
            l["card"] = id; l["target"] = target;
            l["until"] = (long long)(now + settings_.get("actions").get("locateMin").i(30) * 60);
            l.erase("op"); l.erase("prefer");
            persist_["locate"][key] = l;
        } else persist_["locate"].erase(key);
        saveAll();
        res.erase("out");
        return res;
    }

    void locateTimeouts(time_t now) {
        if (!persist_.get("locate").isObject()) return;
        std::vector<std::string> done;
        for (auto& kv : persist_.get("locate").items()) if (kv.second.get("until").i() <= now) done.push_back(kv.first);
        for (auto& k : done) {
            Json h = persist_.get("locate").get(k);
            h["op"] = "action"; h["act"] = "locate_off"; h["user"] = "timer";
            h["prefer"] = settings_.get("storcli").get("prefer");
            Json r = helperCall(h, 60);
            logLine("action", "locate_off " + k + " (time limit): " + (r.get("ok").b() ? "done" : "failed " + r.get("error").str()));
            if (!r.get("ok").b() && now - h.get("until").i() < 600) continue;   // the helper may be restarting: try again for 10 min
            persist_["locate"].erase(k);
            Json p = Json::object();
            p["slot"] = h.get("target"); p["user"] = "timer"; p["ok"] = r.get("ok").b();
            addEvent(now, "info", "locate_off", p, h.get("card").str());
            saveAll();
        }
    }

    // ------------------------------------------------------------ notifications
    void notify(Json& a) {
        a["notified"] = (long long)time(nullptr);
        std::string r = a.get("rule").str(), name = a.get("cardName").str();
        const Json& p = a.get("params");
        std::string key = r;
        std::vector<std::string> args = {name};
        if (r == "temperature") { key = a.get("sev").str() == "crit" ? "tempCrit" : "tempWarn"; args.push_back(std::to_string(p.get("temp").i())); args.push_back(std::to_string(a.get("sev").str() == "crit" ? p.get("crit").i() : p.get("warn").i())); }
        else if (r == "link_errors" || r == "sync_errors") { args.push_back(std::to_string(p.get("phy").i())); args.push_back(std::to_string(p.get("rate").i())); }
        else if (r == "vd_degraded") { args.push_back(std::to_string(p.get("vd").i())); args.push_back(p.get("type").str()); args.push_back(p.get("state").str()); }
        else if (r == "pd_failed") { args.push_back(p.get("slot").str()); }
        else if (r == "pcie_reduced") { args.push_back(fmt("%lld ×%lld", p.get("gen").i(), p.get("width").i())); args.push_back(fmt("%lld ×%lld", p.get("maxGen").i(), p.get("maxWidth").i())); }
        else if (r == "pcie_corrected") { args.push_back(std::to_string(p.get("rate").i())); }
        else if (r == "foreign_config") { args.push_back(std::to_string(p.get("count").i())); }
        else if (r == "spare_used") { args.push_back(std::to_string(p.get("spares").i())); }
        else if (r == "ctl_status") { args.push_back(p.get("status").str()); }
        else if (r == "ctl_event") { args.push_back(p.get("desc").str()); }
        else if (r == "pd_health") { args.push_back(p.get("slot").str()); }
        else if (r == "pd_temp") { args.push_back(p.get("slot").str()); args.push_back(std::to_string(p.get("temp").i())); }
        else if (r == "enclosure") { args.push_back(p.get("what").str()); }
        else if (r == "pcie_errors") { key = p.get("fatal").i() ? "pcie_fatal" : "pcie_errors"; }
        sendNotify(key, args);
    }

    void sendNotify(const std::string& key, const std::vector<std::string>& args) {
        if (!settings_.get("notify").get("desktop").b(true) && !settings_.get("notify").get("email").b(true) && !settings_.get("notify").get("mobile").b(true)) return;
        std::vector<std::string> argv = {"/usr/syno/bin/synodsmnotify", "-c", "SYNO.SDS.App.StorageAdapter.Instance", "@administrators",
                                         "storageadapter:notify:title", "storageadapter:notify:" + key};
        for (auto& a : args) argv.push_back(a);
        std::string line;
        for (auto& a : argv) line += a + " | ";
        debugLine("notify", line);
#ifdef STA_DEV
        if (!envStr("STA_NOTIFY_LOG").empty()) {
            int fd = open(envStr("STA_NOTIFY_LOG").c_str(), O_WRONLY | O_APPEND | O_CREAT, 0644);
            if (fd >= 0) { line += "\n"; if (write(fd, line.data(), line.size()) < 0) {} close(fd); }
            return;
        }
#endif
        if (access(argv[0].c_str(), X_OK) != 0) return;
        int code = 0;
        capture(argv, 10, &code);
        if (code != 0) logLine("notify", "synodsmnotify " + key + " exit " + std::to_string(code));
    }

    // ------------------------------------------------------------ history
    void flushHour(time_t hourStart) {
        std::string rows;
        for (auto& c : cards_.elems()) {
            if (c.get("portsFromPd").b()) continue;
            for (auto& port : c.get("ports").elems()) {
                std::string key = c.get("id").str() + "/" + std::to_string(port.get("phy").i());
                const Json& raw = port.get("raw");
                std::array<long long, 4> now = {raw.get("invalid").i(), raw.get("disparity").i(), raw.get("lossSync").i(), raw.get("resetProblem").i()};
                auto it = hourStart_.find(key);
                std::array<long long, 4> d = {0, 0, 0, 0};
                if (it != hourStart_.end()) for (int i = 0; i < 4; i++) d[i] = std::max(0LL, now[i] - it->second[i]);
                hourStart_[key] = now;
                rows += fmt("%lld,%s,%lld,%lld,%lld,%lld,%lld\n", (long long)hourStart, c.get("id").str().c_str(), port.get("phy").i(), d[0], d[1], d[2], d[3]);
            }
        }
        if (rows.empty()) return;
        int fd = open((var_ + "/history/phy-hours.csv").c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0644);
        if (fd >= 0) { if (write(fd, rows.data(), rows.size()) < 0) {} close(fd); }
        saveAll();
    }

    void prune(time_t now) {
        long long keep = now - settings_.get("history").get("days").i(30) * 86400;
        for (const char* f : {"/history/temps.csv", "/history/phy-hours.csv", "/history/disks.csv"}) {
            std::ifstream in(var_ + f);
            std::string out;
            bool cut = false;
            for (std::string l; std::getline(in, l);) { if (atoll(l.c_str()) >= keep) out += l + "\n"; else cut = true; }
            if (cut) writeFileAtomic(var_ + f, out);
        }
    }

    // ------------------------------------------------------------ firmware index
    void firmwareCheck(time_t now, bool force) {
        if (!force && (!settings_.get("firmware").get("weekly").b(true) || now - lastFwCheck_ < 7 * 86400)) { refreshFw(); return; }
        lastFwCheck_ = now;
        std::string url = settings_.get("firmware").get("indexUrl").str();
        int code = 0;
        std::string body;
#ifdef STA_DEV
        if (!envStr("STA_FW_INDEX_URL").empty()) url = envStr("STA_FW_INDEX_URL");
#endif
        for (const char* c : {"/usr/bin/curl", "/bin/curl"})
            if (access(c, X_OK) == 0) { body = capture({c, "-fsSL", "--max-time", "30", url}, 40, &code, "", 2 << 20); break; }
        bool parsed = false;
        Json j = Json::parse(body, &parsed);
        Json p = Json::object();
        if (code == 0 && parsed && j.get("models").isArray()) {
            if (compareVersions(j.get("revision").str(), fwIndex_.get("revision").str()) > 0) {
                writeFileAtomic(var_ + "/firmware-index.json", j.dump(1) + "\n");
                logLine("firmware", "index updated to " + j.get("revision").str());
            }
            persist_["fwCheckResult"] = "ok";
        } else {
            persist_["fwCheckResult"] = code == 0 ? "bad_index" : "unreachable";
            debugLine("firmware", "index check failed: exit " + std::to_string(code) + " " + body.substr(0, 300));
        }
        fwIndex_ = loadFirmwareIndex(var_);
        refreshFw();
        saveAll();
    }

    void refreshFw() {
        fwStatus_ = firmwareStatus(cards_, fwIndex_);
        for (auto& r : fwStatus_.elems()) {
            if (r.get("state").str() != "newer") continue;
            std::string k = r.get("card").str() + "/" + r.get("component").str() + "/" + r.get("latest").str();
            if (persist_.get("fwNotified").get(k).b()) continue;
            persist_["fwNotified"][k] = true;
            std::string board;   // one event and one notification for the controllers of one board (9300-16i)
            for (auto& c : cards_.elems()) if (c.get("id").str() == r.get("card").str()) board = c.get("boardGroup").str();
            std::string ek = "boardEvent:" + board + "/" + r.get("component").str() + "/" + r.get("latest").str();
            if (board.empty() || !persist_.get("fwNotified").get(ek).b()) {
                if (!board.empty()) persist_["fwNotified"][ek] = true;
                addEvent(time(nullptr), "info", "firmware_newer", r, r.get("card").str());
            }
            if (r.get("component").str() != "firmware" || !settings_.get("firmware").get("notify").b(true)) continue;   // BIOS: on the page only
            if (!r.get("confirmed").b()) continue;   // a version not checked against the vendor's notes: on the page only
            if (!board.empty()) {
                std::string bk = "board:" + board + "/" + r.get("latest").str();
                if (persist_.get("fwNotified").get(bk).b()) continue;
                persist_["fwNotified"][bk] = true;
            }
            std::string name = r.get("cardName").str();
            for (auto& c : cards_.elems()) if (c.get("id").str() == r.get("card").str() && !board.empty()) name = c.get("board").str();
            sendNotify("firmwareNewer", {name, r.get("latest").str()});
        }
    }

    // ------------------------------------------------------------ requests from the web API
    bool pendingRequests() { return !listDir(run_ + "/requests").empty(); }

    bool handleRequests() {
        bool any = false;
        for (auto& name : listDir(run_ + "/requests")) {
            if (name.size() < 5 || name.compare(name.size() - 4, 4, ".req") != 0) continue;
            std::string f = run_ + "/requests/" + name;
            Json req = readJsonFile(f);
            unlink(f.c_str());
            Json res = handle(req);
            writeFileAtomic(run_ + "/responses/" + name.substr(0, name.size() - 4) + ".res", res.dump());
            any = true;
        }
        // old responses nobody picked up
        for (auto& name : listDir(run_ + "/responses")) {
            std::string f = run_ + "/responses/" + name;
            struct stat st;
            if (stat(f.c_str(), &st) == 0 && time(nullptr) - st.st_mtime > 120) unlink(f.c_str());
        }
        return any;
    }

    Json handle(const Json& req) {
        Json res = Json::object();
        res["ok"] = true;
        std::string cmd = req.get("cmd").str();
        debugLine("request", req.dump());
        time_t now = time(nullptr);
        if (cmd == "reload") {
            settings_ = loadSettings(var_ + "/settings.json");
            setDebugFile(STA_BETA && settings_.get("history").get("debug").b(true) ? var_ + "/debug.log" : "");
            forcePing_ = forceLinks_ = true;
            logLine("monitor", "settings reloaded");
        } else if (cmd == "refresh") {
            forcePing_ = forceLinks_ = forceRaid_ = true;
        } else if (cmd == "ack") {
            Json* a = find(req.get("id").str());
            if (!a) { res["ok"] = false; res["error"] = "no_such_alert"; }
            else {
                (*a)["ack"] = true; (*a)["ackSev"] = a->get("sev"); (*a)["ackAt"] = (long long)now;
                addEvent(now, "info", "ack", obj("rule", a->get("rule")), a->get("card").str());
                // fewer hot spares on purpose: acknowledging makes the current number the reference
                if (a->get("rule").str() == "spare_used") { persist_["spares"][a->get("card").str()] = a->get("params").get("spares"); clear(a->get("id").str(), now); }
                // grown defects acknowledged: the current counts become the reference (pending sectors stay)
                else if (a->get("rule").str() == "pd_health" && !a->get("params").get("pending").i(0) && !a->get("params").get("uncorrectable").i(0) &&
                         a->get("params").get("ok").b(true)) {
                    Json b = Json::object();
                    b["realloc"] = a->get("params").get("realloc"); b["media"] = a->get("params").get("media");
                    persist_["pdBase"][a->get("params").get("key").str()] = b;
                    clear(a->get("id").str(), now);
                }
                saveAll();
            }
        } else if (cmd == "resetCounters") {
            // software baseline only: nothing is written to the card
            std::string card = req.get("card").str();
            for (auto& c : cards_.elems()) {
                if (c.get("id").str() != card) continue;
                for (auto& port : c.get("ports").elems()) persist_["baselines"][card][std::to_string(port.get("phy").i())] = port.get("raw");
                persist_["baselineAt"][card] = (long long)now;
                addEvent(now, "info", "counters_reset", Json::object(), card);
            }
            forceLinks_ = true;
            saveAll();
        } else if (cmd == "watch") {
            std::string key = req.get("card").str() + "/" + std::to_string(req.get("phy").i());
            persist_["watch"][key] = (long long)(now + 86400);
            Json p = Json::object();
            p["phy"] = req.get("phy");
            addEvent(now, "info", "watch", p, req.get("card").str());
            forceLinks_ = true;
            saveAll();
        } else if (cmd == "action") {
            res = action(req, now);
        } else if (cmd == "firmwareCheck") {
            firmwareCheck(now, true);
            res["result"] = persist_.get("fwCheckResult");
        } else if (cmd == "testNotify") {
            sendNotify("test", {});
            addEvent(now, "info", "test_notify", Json::object());
        } else if (cmd == "install" || cmd == "remove" || cmd == "installStatus") {
            Json h = Json::object();
            h["op"] = cmd == "installStatus" ? "install_status" : cmd;
            h["key"] = req.get("key");
            h["accept"] = req.get("accept");
            h["user"] = req.get("user");
            h["source"] = req.get("source");
            h["tool"] = req.get("tool");
            res = helperCall(h, 30);
            forcePing_ = true;
            if (cmd == "remove" && res.get("ok").b()) { storcliCtl_.clear(); storcliCache_.clear(); vendorCtl_.clear(); }
            if (cmd != "installStatus") { forceRaid_ = true; logLine("monitor", "tool " + cmd + " requested by " + req.get("user").str() + ": " + res.dump()); }
        } else {
            res["ok"] = false;
            res["error"] = "unknown_command";
        }
        return res;
    }

    // ------------------------------------------------------------ state for the interface
    void writeState(time_t now) {
        Json s = Json::object();
        s["t"] = (long long)now;
        s["version"] = STA_PACKAGE_VERSION;
        s["pid"] = (long)getpid();
        s["uid"] = (long)geteuid();
        // status of each card from its alerts
        for (size_t i = 0; i < cards_.size(); i++) {
            Json& c = cards_.at(i);
            int worst = -1;
            for (auto& a : alerts_.elems()) if (a.get("card").str() == c.get("id").str()) worst = std::max(worst, sevRank(a.get("sev").str()));
            c["status"] = worst == 2 ? "crit" : worst == 1 ? "warn" : worst == 0 ? "info" : "ok";
            const Json& T = settings_.get("temps");
            Json th = T.get("cards").get(c.get("id").str()).isObject() ? T.get("cards").get(c.get("id").str()) : T.get(c.get("kind").str());
            c["tempWarn"] = th.get("warn");
            c["tempCrit"] = th.get("crit");
            for (size_t p = 0; p < c.get("ports").size(); p++) {
                Json& port = c["ports"].at(p);
                std::string ph = std::to_string(port.get("phy").i());
                // orange: an active alert, or errors piled up since the last reset (port 2's few errors stay green)
                const Json& cn = port.get("counters");
                bool piled = cn.get("invalid").i() + cn.get("disparity").i() >= settings_.get("link").get("warn").i(50) ||
                             cn.get("lossSync").i() + cn.get("resetProblem").i() >= settings_.get("sync").get("crit").i(10);
                if (find("link:" + c.get("id").str() + ":" + ph) || find("sync:" + c.get("id").str() + ":" + ph) ||
                    (port.get("linked").b() && piled)) port["state"] = "errors";
            }
            Json pts = Json::array();
            for (auto& x : temps_[c.get("id").str()]) { Json pt = Json::array(); pt.push((long long)x.first); pt.push(x.second); pts.push(pt); }
            c["temps24h"] = pts;
            if (persist_.get("baselineAt").has(c.get("id").str())) c["baselineAt"] = persist_.get("baselineAt").get(c.get("id").str());
        }
        s["cards"] = cards_;
        s["alerts"] = alerts_;
        Json ev = Json::array();
        for (size_t i = events_.size() > 50 ? events_.size() - 50 : 0; i < events_.size(); i++) ev.push(events_.at(i));
        s["events"] = ev;
        s["helper"] = helper_;
        s["locates"] = persist_.get("locate").isObject() ? persist_.get("locate") : Json::object();
        s["kmsgSource"] = kmsgSource_;
        if (lastFwCheck_ == 0 || fwStatus_.size() == 0) refreshFw();
        s["firmware"] = fwStatus_;
        s["firmwareCheck"] = (long long)lastFwCheck_;
        s["firmwareCheckResult"] = persist_.get("fwCheckResult");
        s["firmwareIndex"] = fwIndex_.get("revision");
        Json drivers = Json::array();
        std::set<std::string> ds;
        for (auto& c : cards_.elems()) if (ds.insert(c.get("driver").str()).second) drivers.push(c.get("driver"));
        s["drivers"] = drivers;
        if (dmiSlots_.isArray()) s["pciSlots"] = dmiSlots_;   // the BIOS slot table, for the diagnostic
        writeFileAtomic(run_ + "/state.json", s.dump());
    }
};

}  // namespace

int runMonitor(const std::string& var, bool once) {
    signal(SIGTERM, onSignal);
    signal(SIGINT, onSignal);
    signal(SIGPIPE, SIG_IGN);
    mkdir(var.c_str(), 0755);
    setLogFile(var + "/sta.log");
    int lock = open((var + "/.monitor.lock").c_str(), O_RDONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0644);
    if (lock >= 0 && flock(lock, LOCK_EX | LOCK_NB) != 0) { logLine("monitor", "another monitor is running"); return 0; }
    mkdir(runDir(var).c_str(), 0755);
    writeFileAtomic(runDir(var) + "/monitor.pid", std::to_string((long)getpid()) + "\n");
    Monitor m(var);
    int r = m.run(once);
    unlink((runDir(var) + "/monitor.pid").c_str());
    return r;
}

}  // namespace sta
