// Root helper: `sta helper`, run by systemd from pkg-storageadapter-root.service (enabled once
// by the administrator). It is the only part of Storage Adapter that runs as root, and it
// does only this, one request at a time, on a Unix socket that only the package account and
// root may use (SO_PEERCRED):
//   ping              its version, the vendor tools it found, its own state
//   storcli           one of a fixed list of read-only storcli queries ("show ... J nolog")
//                     on controller /cN (storcli, or Dell's perccli which takes the same queries)
//   tool              one of a fixed list of read-only queries of ssacli (HPE), arcconf
//                     (Microchip) or cli64 (Areca) on controller N. Every program run must be
//                     root-owned and not writable by anyone else, in root-only folders
//   kmsg              kernel log records of the storage drivers, after a sequence number
//   pcie              PCIe link of a device, from its configuration space
//   smart             smartctl (DSM's own) on one disk behind a RAID card: -d megaraid,N or -d cciss,N
//   action            the only writes: a disk's locate LED on or off (storcli/perccli, ssacli or the
//                     kernel's enclosure class) and silencing a MegaRAID alarm, at an administrator's request
//   install, remove   a vendor tool (install.cpp), at the administrator's request
//   install_status
// No request carries a path, a command line or a URL: everything it runs is decided here.
// systemd runs a root-owned copy of the program after checking its SHA-256 against the unit
// file; the helper exits when the package's program changes (upgrade), so systemd restarts it
// from the new, checked, copy.
#include "app.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstring>
#include <sstream>
#include <csignal>
#include <fcntl.h>
#include <map>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

namespace sta {

namespace {

std::string helperDir() {
#ifdef STA_DEV
    if (!envStr("STA_HELPER_DIR").empty()) return envStr("STA_HELPER_DIR");
#endif
    return kHelperDir;
}

std::string rootWorkDir() {
#ifdef STA_DEV
    if (!envStr("STA_ROOT_DIR").empty()) return envStr("STA_ROOT_DIR");
#endif
    return kRootDir;
}

bool devMode() {
#ifdef STA_DEV
    return true;
#else
    return false;
#endif
}

// Helper's own log: root-owned, in its runtime folder (never a file of the package account).
void hlog(const std::string& m) {
    std::string f = helperDir() + "/helper.log";
    if (fileSize(f) > 256 * 1024) rename(f.c_str(), (f + ".1").c_str());
    int fd = open(f.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0644);
    if (fd < 0) return;
    std::string line = isoLocal(time(nullptr)) + " [helper " + std::to_string((long)getpid()) + "] " + m + "\n";
    if (write(fd, line.data(), line.size()) < 0) {}
    close(fd);
}

const std::map<std::string, std::vector<std::string>>& queries() {
    // "{c}" is replaced by /cN
    static const std::map<std::string, std::vector<std::string>> q = {
        {"list", {"show"}},
        {"all", {"{c}", "show", "all"}},
        {"temp", {"{c}", "show", "temperature"}},
        {"vall", {"{c}/vall", "show", "all"}},
        {"pall", {"{c}/eall/sall", "show", "all"}},
        {"sall", {"{c}/sall", "show", "all"}},
        {"cv", {"{c}/cv", "show", "all"}},
        {"bbu", {"{c}/bbu", "show", "all"}},
        {"patrol", {"{c}", "show", "patrolread"}},
        {"cc", {"{c}", "show", "cc"}},
        {"vcc", {"{c}/vall", "show", "cc"}},
        {"rebuild", {"{c}/eall/sall", "show", "rebuild"}},
        {"phyerrors", {"{c}/pall", "show", "all"}},
        {"eall", {"{c}/eall", "show", "all"}},
        // controller event log, last 200 entries; text only (no "J"): parsed by storcliEvents()
        {"events", {"{c}", "show", "events", "type=latest=200"}},
    };
    return q;
}

bool textQuery(const std::string& q) { return q == "events"; }

// Read-only queries of the other vendors' tools; "{n}" is the controller number.
const std::map<std::string, std::map<std::string, std::vector<std::string>>>& toolQueries() {
    static const std::map<std::string, std::map<std::string, std::vector<std::string>>> q = {
        {"ssacli", {{"detail", {"ctrl", "all", "show", "detail"}},
                    {"config", {"ctrl", "slot={n}", "show", "config", "detail"}}}},
        {"arcconf", {{"list", {"LIST"}},
                     {"ad", {"GETCONFIG", "{n}", "AD"}},
                     {"ld", {"GETCONFIG", "{n}", "LD"}},
                     {"pd", {"GETCONFIG", "{n}", "PD"}}}},
        {"cli64", {{"sys", {"curctrl={n}", "sys", "info"}},
                   {"hw", {"curctrl={n}", "hw", "info"}},
                   {"vsf", {"curctrl={n}", "vsf", "info"}},
                   {"disk", {"curctrl={n}", "disk", "info"}}}},
    };
    return q;
}

// storcli and perccli answer the same queries: the "storcli" requests run the first trusted of
// both (or the one chosen in the settings)
std::vector<std::string> storcliFamily() {
    auto c = toolCandidates("storcli");
    for (auto& p : toolCandidates("perccli")) c.push_back(p);
    return c;
}

std::string pickStorcli(const std::string& prefer) {
    auto cands = storcliFamily();
    if (!prefer.empty())
        for (auto& c : cands) if (c == prefer && toolUntrusted(c).empty()) return c;
    for (auto& c : cands) if (toolUntrusted(c).empty()) return c;
    return "";
}

Json candidatesOf(const std::vector<std::string>& cands) {
    Json list = Json::array();
    std::vector<std::string> seen;
    for (auto& c : cands) {
        if (!exists(c) || std::find(seen.begin(), seen.end(), realPath(c)) != seen.end()) continue;
        seen.push_back(realPath(c));
        Json e = Json::object();
        e["path"] = c;
        std::string why = toolUntrusted(c);
        e["trusted"] = why.empty();
        if (!why.empty()) e["why"] = why;
        list.push(e);
    }
    return list;
}

Json storcliInfo(const std::string& prefer) {
    Json s = Json::object();
    s["candidates"] = candidatesOf(storcliFamily());
    s["path"] = pickStorcli(prefer);
    Json marker = readJsonFile(toolDir("storcli") + "/.installed-by-storageadapter.json");
    if (marker.isObject()) s["installedByApp"] = marker;
    return s;
}

Json toolsInfo(const std::string& prefer) {
    Json all = Json::object();
    for (auto& t : vendorTools()) {
        Json e = Json::object();
        e["vendor"] = t.vendor;
        e["label"] = t.label;
        e["page"] = t.page;
        e["drivers"] = t.drivers;
        e["candidates"] = candidatesOf(toolCandidates(t.id));
        std::string id = t.id;
        e["path"] = id == "storcli" ? pickStorcli(prefer) : pickTool(id, "");
        if (id == "perccli") e["path"] = pickTool(id, "");
        Json marker = readJsonFile(toolDir(id) + "/.installed-by-storageadapter.json");
        if (marker.isObject()) e["installedByApp"] = marker;
        all[id] = e;
    }
    return all;
}

Json runTool(std::vector<std::string> argv) {
    Json out = Json::object();
    std::string wd = rootWorkDir();
    mkdir(wd.c_str(), 0700);
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    int code = 0;
    std::string text = capture(argv, 90, &code, wd, 8 * 1024 * 1024, true);
    clock_gettime(CLOCK_MONOTONIC, &b);
    out["exit"] = code;
    out["ms"] = (long long)((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000);
    out["out"] = text;
    out["bin"] = argv[0];
    return out;
}

Json doStorcli(const Json& req) {
    Json out = Json::object();
    auto it = queries().find(req.get("q").str());
    if (it == queries().end()) { out["ok"] = false; out["error"] = "query_not_allowed"; return out; }
    long long ctl = req.get("ctl").i(-1);
    bool needsCtl = it->second[0] == "{c}" || startsWith(it->second[0], "{c}/");
    if (needsCtl && (ctl < 0 || ctl > 63)) { out["ok"] = false; out["error"] = "bad_controller"; return out; }
    std::string bin = pickStorcli(req.get("prefer").str());
    if (bin.empty()) { out["ok"] = false; out["error"] = "no_storcli"; return out; }
    std::vector<std::string> argv = {bin};
    for (auto& a : it->second) {
        std::string x = a;
        if (startsWith(x, "{c}")) x = "/c" + std::to_string(ctl) + x.substr(3);
        argv.push_back(x);
    }
    bool text = textQuery(req.get("q").str());
    if (!text) argv.push_back("J");
    argv.push_back("nolog");
    out = runTool(argv);
    out["ok"] = text ? out.get("exit").i() == 0 && !out.get("out").str().empty()
                     : out.get("exit").i() == 0 || out.get("out").str().find('{') != std::string::npos;   // storcli exits non-zero on "Failure" with valid JSON
    return out;
}

Json doTool(const Json& req) {
    Json out = Json::object();
    std::string tool = req.get("tool").str();
    auto t = toolQueries().find(tool);
    if (t == toolQueries().end()) { out["ok"] = false; out["error"] = "tool_not_allowed"; return out; }
    auto it = t->second.find(req.get("q").str());
    if (it == t->second.end()) { out["ok"] = false; out["error"] = "query_not_allowed"; return out; }
    long long n = req.get("ctl").i(-1);
    if (n < 0 || n > 63) { out["ok"] = false; out["error"] = "bad_controller"; return out; }
    std::string bin = pickTool(tool, "");
    if (bin.empty()) { out["ok"] = false; out["error"] = "no_tool"; return out; }
    std::vector<std::string> argv = {bin};
    for (auto& a : it->second) {
        std::string x = a;
        size_t p = x.find("{n}");
        if (p != std::string::npos) x.replace(p, 3, std::to_string(n));
        argv.push_back(x);
    }
    out = runTool(argv);
    out["ok"] = out.get("exit").i() == 0 && !out.get("out").str().empty();
    return out;
}


// PCIe link of one device, from the PCI Express capability of its configuration space (root: the
// package account only sees the first 64 bytes). Needed on kernels without current_link_speed.
// Also the Advanced Error Reporting status of the device (extended space, 4 KB, root only):
// unmasked error bits latched since they were last cleared, the only AER information on kernels
// without aer_dev_* files (DSM kernels 4.4). Read only: the bits are never cleared here.
Json aerFromConfig(const std::string& cfg) {
    if (cfg.size() < 0x200) return Json();
    const unsigned char* d = (const unsigned char*)cfg.data();
    auto r32 = [&](size_t o) { return (unsigned)d[o] | ((unsigned)d[o + 1] << 8) | ((unsigned)d[o + 2] << 16) | ((unsigned)d[o + 3] << 24); };
    size_t at = 0x100;
    for (int guard = 0; at >= 0x100 && at + 0x18 <= cfg.size() && guard < 64; guard++) {
        unsigned h = r32(at);
        if (h == 0 || h == 0xffffffffu) break;
        if ((h & 0xffff) == 0x0001) {   // Advanced Error Reporting
            unsigned unc = r32(at + 4) & ~r32(at + 8), sev = r32(at + 0x0c), cor = r32(at + 0x10) & ~r32(at + 0x14);
            Json a = Json::object();
            a["cor"] = (long long)cor;
            a["nonfatal"] = (long long)(unc & ~sev);
            a["fatal"] = (long long)(unc & sev);
            return a;
        }
        at = (h >> 20) & 0xffc;
    }
    return Json();
}

bool validAddr(const std::string& a) {
    bool valid = a.size() == 12 && a[4] == ':' && a[7] == ':' && a[10] == '.';
    for (size_t i = 0; valid && i < a.size(); i++)
        if (i != 4 && i != 7 && i != 10 && !isxdigit((unsigned char)a[i])) valid = false;
    return valid;
}

Json fail(const char* e) { Json r = Json::object(); r["ok"] = false; r["error"] = e; return r; }

// SMART data of a disk the RAID card hides from DSM, with DSM's own smartctl: megaraid_sas
// (MegaRAID, PERC) through /dev/bus/<host>, hpsa through the controller's SCSI generic device.
Json doSmart(const Json& req) {
    std::string addr = req.get("addr").str(), kind = req.get("kind").str();
    long long n = req.get("n").i(-1);
    if (!validAddr(addr)) return fail("bad_address");
    if (kind != "megaraid" && kind != "cciss") return fail("bad_kind");
    if (n < 0 || n > 255) return fail("bad_disk");
    std::string bin = pickTool("smartctl", "");
    if (bin.empty()) return fail("no_smartctl");
    std::string pdev = sysRoot() + "/sys/bus/pci/devices/" + addr, dev;
    for (auto& h : listDir(pdev))
        if (startsWith(h, "host") && h.size() > 4 && isdigit((unsigned char)h[4])) { dev = "/dev/bus/" + std::to_string(atol(h.c_str() + 4)); break; }
    if (kind == "cciss") {
        dev.clear();
        std::string real = realPath(pdev);
        for (auto& g : listDir(sysRoot() + "/sys/class/scsi_generic"))
            if (startsWith(realPath(sysRoot() + "/sys/class/scsi_generic/" + g), real + "/")) { dev = "/dev/" + g; break; }
    }
    if (dev.empty()) return fail("no_device");
    Json out = runTool({bin, "-i", "-H", "-A", "-d", kind + "," + std::to_string(n), dev});
    // smartctl's exit status is a bit mask (bit 2: a command failed, bit 3: disk failing...)
    out["ok"] = contains(out.get("out").str(), "=== START OF");
    return out;
}

// The only commands that change anything: a locate LED, and silencing a MegaRAID alarm that is
// sounding. Arguments are numbers or fixed patterns checked here; the command line is built here.
Json doAction(const Json& req) {
    std::string act = req.get("act").str(), tool = req.get("tool").str(), user = req.get("user").str().substr(0, 64);
    if (act != "locate_on" && act != "locate_off" && act != "silence") return fail("action_not_allowed");
    bool on = act == "locate_on";
    long long ctl = req.get("ctl").i(-1), eid = req.get("eid").i(-1), slot = req.get("slot").i(-1);
    Json out;
    if (tool == "ses") {   // kernel enclosure class: write 1 or 0 to the bay's locate attribute
        if (act == "silence") return fail("action_not_allowed");
        std::string encl = req.get("encl").str(), comp = req.get("comp").str();
        for (auto* s : {&encl, &comp})
            if (s->empty() || s->size() > 64 || s->find('/') != std::string::npos || *s == "." || *s == "..") return fail("bad_bay");
        std::string f = sysRoot() + "/sys/class/enclosure/" + encl + "/" + comp + "/locate";
        if (!exists(f)) return fail("no_bay");
        int fd = open(f.c_str(), O_WRONLY | O_CLOEXEC | O_NOFOLLOW);
        bool ok = fd >= 0 && write(fd, on ? "1" : "0", 1) == 1;
        if (fd >= 0) close(fd);
        out = Json::object();
        out["ok"] = ok;
        if (!ok) out["error"] = "write_failed";
        hlog(act + " " + encl + "/" + comp + (ok ? "" : " FAILED") + " for " + user);
        return out;
    }
    if (ctl < 0 || ctl > 63) return fail("bad_controller");
    if (tool == "storcli" || tool == "perccli") {
        std::string bin = pickStorcli(req.get("prefer").str());
        if (bin.empty()) return fail("no_storcli");
        std::vector<std::string> argv = {bin};
        if (act == "silence") argv.insert(argv.end(), {"/c" + std::to_string(ctl), "set", "alarm=silence"});
        else {
            if (slot < 0 || slot > 255 || eid > 255) return fail("bad_disk");
            argv.push_back("/c" + std::to_string(ctl) + (eid >= 0 ? "/e" + std::to_string(eid) : std::string()) + "/s" + std::to_string(slot));
            argv.insert(argv.end(), {on ? "start" : "stop", "locate"});
        }
        argv.insert(argv.end(), {"J", "nolog"});
        out = runTool(argv);
        bool good = false;
        storcliResponse(out.get("out").str(), &good);
        out["ok"] = good;
    } else if (tool == "ssacli") {
        if (act == "silence") return fail("action_not_allowed");
        // physical drive id "1I:1:1" (port, box, bay)
        std::string pd = req.get("pd").str();
        int colons = 0;
        bool valid = !pd.empty() && pd.size() <= 12 && isdigit((unsigned char)pd[0]);
        for (char ch : pd) { if (ch == ':') colons++; else if (!isalnum((unsigned char)ch)) valid = false; }
        if (!valid || colons != 2) return fail("bad_disk");
        std::string bin = pickTool("ssacli", "");
        if (bin.empty()) return fail("no_tool");
        out = runTool({bin, "ctrl", "slot=" + std::to_string(ctl), "pd", pd, "modify", on ? "led=on" : "led=off"});
        out["ok"] = out.get("exit").i() == 0;
    } else return fail("tool_not_allowed");
    hlog(act + " " + tool + " /c" + std::to_string(ctl) + " " + (eid >= 0 ? std::to_string(eid) + ":" : "") + std::to_string(slot) + " " +
         req.get("pd").str() + (out.get("ok").b() ? "" : " FAILED") + " for " + user);
    return out;
}

Json doPcie(const Json& req) {
    Json res = Json::object();
    std::string a = req.get("addr").str();
    if (!validAddr(a)) { res["ok"] = false; res["error"] = "bad_address"; return res; }
    std::string cfg = readTextFile(sysRoot() + "/sys/bus/pci/devices/" + a + "/config");
    if (cfg.size() < 256) { res["ok"] = false; res["error"] = "no_config"; res["size"] = (long long)cfg.size(); return res; }
    const unsigned char* d = (const unsigned char*)cfg.data();
    auto r8 = [&](size_t o) { return (unsigned)d[o]; };
    auto r16 = [&](size_t o) { return (unsigned)d[o] | ((unsigned)d[o + 1] << 8); };
    auto r32 = [&](size_t o) { return r16(o) | (r16(o + 2) << 16); };
    Json aer = aerFromConfig(cfg);
    if (!aer.isNull()) res["aer"] = aer;
    if (!(r16(6) & 0x10)) { res["ok"] = false; res["error"] = "no_capabilities"; return res; }
    size_t cap = r8(0x34) & 0xfc;
    for (int guard = 0; cap >= 0x40 && cap < 0xff && guard < 48; guard++) {
        if (r8(cap) == 0x10) {   // PCI Express
            unsigned lcap = r32(cap + 0x0c), lsta = r16(cap + 0x12);
            res["ok"] = true;
            res["maxGen"] = (long long)(lcap & 0xf);
            res["maxWidth"] = (long long)((lcap >> 4) & 0x3f);
            res["gen"] = (long long)(lsta & 0xf);
            res["width"] = (long long)((lsta >> 4) & 0x3f);
            return res;
        }
        cap = r8(cap + 1) & 0xfc;
    }
    res["ok"] = false;
    res["error"] = "no_pcie_capability";
    return res;
}

// SMBIOS "System Slots" (type 9) from the DMI table, which only root can read: what the motherboard's
// BIOS says about each slot. Offsets and codes as in the SMBIOS specification 3.x, section 7.10.
namespace {
int slotLanes(unsigned code) {   // 7.10.2 data bus width, also used for the 3.4 physical width
    switch (code) { case 0x08: return 1; case 0x09: return 2; case 0x0A: return 4; case 0x0B: return 8;
                    case 0x0C: return 12; case 0x0D: return 16; case 0x0E: return 32; default: return 0; }
}
// 7.10.1 slot type: PCI Express codes give the generation and the mechanical size (0 when the code says none)
bool slotPcie(unsigned t, int& gen, int& size) {
    static const int sz[5] = {1, 2, 4, 8, 16};
    gen = 0; size = 0;
    if (t == 0xA5) return true;                                   // PCI Express
    if (t >= 0xA6 && t <= 0xAA) { size = sz[t - 0xA6]; return true; }
    if (t == 0xAB) { gen = 2; return true; }
    if (t >= 0xAC && t <= 0xB0) { gen = 2; size = sz[t - 0xAC]; return true; }
    if (t == 0xB1) { gen = 3; return true; }
    if (t >= 0xB2 && t <= 0xB6) { gen = 3; size = sz[t - 0xB2]; return true; }
    if (t == 0xB8) { gen = 4; return true; }                      // 0xB7 is reserved
    if (t >= 0xB9 && t <= 0xBD) { gen = 4; size = sz[t - 0xB9]; return true; }
    if (t == 0xBE) { gen = 5; return true; }
    if (t >= 0xBF && t <= 0xC3) { gen = 5; size = sz[t - 0xBF]; return true; }
    if (t == 0xC4) { gen = 6; return true; }                      // PCI Express Gen 6 and beyond
    return false;
}
}  // namespace

Json doSlots(const Json&) {
    Json res = Json::object(), list = Json::array();
    std::string t = readTextFile(sysRoot() + "/sys/firmware/dmi/tables/DMI");
    if (t.size() < 4) { res["ok"] = false; res["error"] = "no_dmi_table"; return res; }
    const unsigned char* d = (const unsigned char*)t.data();
    size_t n = t.size(), o = 0;
    for (int guard = 0; o + 4 <= n && guard < 4096; guard++) {
        unsigned type = d[o], len = d[o + 1];
        if (len < 4 || o + len > n) break;
        // the strings follow the formatted area and end with two NULs
        size_t p = o + len, end = p;
        while (end + 1 < n && !(d[end] == 0 && d[end + 1] == 0)) end++;
        std::vector<std::string> strs;
        for (size_t q = p; q < end;) {
            size_t e = q;
            while (e < end && d[e]) e++;
            strs.push_back(std::string((const char*)d + q, e - q));
            q = e + 1;
        }
        if (type == 9 && len >= 0x0C) {
            int gen = 0, size = 0;
            if (slotPcie(d[o + 5], gen, size)) {
                Json x = Json::object();
                unsigned di = d[o + 4];
                x["name"] = di && di <= strs.size() ? trim(strs[di - 1]) : std::string();
                x["type"] = (long long)d[o + 5];
                x["gen"] = (long long)gen;
                x["size"] = (long long)size;                        // mechanical, from the slot type
                x["width"] = (long long)slotLanes(d[o + 6]);        // electrical: data bus width
                x["inUse"] = d[o + 7] == 0x04;                      // 7.10.3 current usage: 4 = in use
                if (len >= 0x11) {
                    unsigned seg = d[o + 0x0D] | (d[o + 0x0E] << 8), bus = d[o + 0x0F], df = d[o + 0x10];
                    if (!(bus == 0xff && df == 0xff)) x["addr"] = fmt("%04x:%02x:%02x.%x", seg, bus, df >> 3, df & 7);
                }
                if (len >= 0x13) {   // SMBIOS 3.4: the physical width, after the peer groups
                    unsigned peers = d[o + 0x12];
                    if (len >= 0x17 + peers * 5 && slotLanes(d[o + 0x14 + peers * 5])) x["size"] = (long long)slotLanes(d[o + 0x14 + peers * 5]);
                }
                list.push(x);
            }
        }
        if (type == 127) break;   // end of table
        o = end + 2;
    }
    res["ok"] = true;
    res["slots"] = list;
    return res;
}

Json doKmsg(const Json& req) {
    Json out = Json::object();
    long long since = req.get("since").i(-1);
    std::string dev = "/dev/kmsg";
#ifdef STA_DEV
    if (!envStr("STA_KMSG").empty()) dev = envStr("STA_KMSG");
#endif
    Json recs = Json::array();
    long long last = since;
    if (dev != "/dev/kmsg") {   // development: a text file with one record per line
        std::stringstream ss(readTextFile(dev));
        for (std::string l; std::getline(ss, l);) {
            long long seq = 0, us = 0;
            size_t semi = l.find(';');
            if (semi == std::string::npos || sscanf(l.c_str(), "%*d,%lld,%lld", &seq, &us) != 2) continue;
            if (seq <= since) continue;
            last = std::max(last, seq);
            if (!kmsgInteresting(l.substr(semi + 1))) continue;
            Json r = Json::object(); r["seq"] = seq; r["us"] = us; r["msg"] = l.substr(semi + 1);
            recs.push(r);
        }
    } else {
        int fd = open(dev.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) { out["ok"] = false; out["error"] = std::string("kmsg: ") + strerror(errno); return out; }
        char buf[8192];
        for (int i = 0; i < 20000; i++) {
            ssize_t n = read(fd, buf, sizeof buf - 1);
            if (n < 0 && errno == EPIPE) continue;   // overwritten records
            if (n <= 0) break;
            buf[n] = 0;
            long long seq = 0, us = 0;
            char* semi = strchr(buf, ';');
            if (!semi || sscanf(buf, "%*d,%lld,%lld", &seq, &us) != 2) continue;
            if (seq <= since) continue;
            last = std::max(last, seq);
            std::string msg(semi + 1);
            size_t nl = msg.find('\n');
            if (nl != std::string::npos) msg.resize(nl);
            if (!kmsgInteresting(msg)) continue;
            Json r = Json::object(); r["seq"] = seq; r["us"] = us; r["msg"] = msg;
            recs.push(r);
            if (recs.size() > 2000) break;
        }
        close(fd);
    }
    out["ok"] = true;
    out["last"] = last;
    out["records"] = recs;
    return out;
}

void startInstall(const std::string& key, const std::string& user, const std::string& source) {
    std::string statusFile = helperDir() + "/install.json";
    Json st = readJsonFile(statusFile);
    std::string s = st.get("state").str();
    if ((s == "downloading" || s == "verifying" || s == "extracting") && time(nullptr) - st.get("t").i() < 120) return;
    Json st0 = Json::object();
    st0["state"] = "starting";
    st0["key"] = key;
    st0["source"] = source;
    st0["t"] = (long long)time(nullptr);
    writeFileAtomic(statusFile, st0.dump() + "\n", 0644);
    pid_t pid = fork();
    if (pid == 0) {
        if (fork() == 0) {
            setsid();
            installPackage(key, user, source, statusFile);
            hlog("install " + key + " finished: " + readJsonFile(statusFile).get("state").str());
            _exit(0);
        }
        _exit(0);
    }
    if (pid > 0) waitpid(pid, nullptr, 0);
}

struct BinId { dev_t dev = 0; ino_t ino = 0; time_t mtime = 0; off_t size = 0; };
BinId binId(const std::string& f) {
    BinId b;
    struct stat st;
    if (stat(f.c_str(), &st) == 0) { b.dev = st.st_dev; b.ino = st.st_ino; b.mtime = st.st_mtime; b.size = st.st_size; }
    return b;
}

}  // namespace

std::string helperSocket() { return helperDir() + "/helper.sock"; }

int runHelper(int argc, char** argv) {
    (void)argc; (void)argv;
    if (geteuid() != 0 && !devMode()) { fprintf(stderr, "sta helper must run as root (systemd unit %s)\n", kUnitName); return 1; }
    signal(SIGPIPE, SIG_IGN);
    umask(022);
    std::string dir = helperDir();
    mkdir(dir.c_str(), 0755);
    chmod(dir.c_str(), 0755);
    setLogFile(dir + "/helper.log");   // the installer's lines (download, digest, refusals) land next to the helper's own
    std::string sock = helperSocket();
    unlink(sock.c_str());
    int lfd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof sa.sun_path, "%s", sock.c_str());
    if (lfd < 0 || bind(lfd, (struct sockaddr*)&sa, sizeof sa) != 0 || listen(lfd, 8) != 0) {
        hlog(std::string("cannot listen on ") + sock + ": " + strerror(errno));
        return 1;
    }
    chmod(sock.c_str(), 0666);   // access is decided per connection, from the peer's uid
    const std::string self = std::string(kPkgTarget) + "/bin/sta";
    BinId start = binId(self);
    long pkgUid = packageUid();
    {
        std::string found;
        for (auto& t : vendorTools()) {
            std::string p = std::string(t.id) == "storcli" ? pickStorcli("") : pickTool(t.id, "");
            if (std::string(t.id) == "perccli") p = pickTool(t.id, "");
            if (!p.empty()) found += ", " + std::string(t.id) + " " + p;
        }
        hlog("started, version " STA_PACKAGE_VERSION ", package account uid " + std::to_string(pkgUid) + (found.empty() ? ", no vendor tool" : found));
    }
    time_t lastCheck = time(nullptr);
    for (;;) {
        struct pollfd p = {lfd, POLLIN, 0};
        int r = poll(&p, 1, 5000);
        if (time(nullptr) - lastCheck >= 15 && !devMode()) {
            lastCheck = time(nullptr);
            if (!isDir(std::string("/var/packages/") + kPkg)) { hlog("package removed: exiting"); return 0; }
            BinId now = binId(self);
            if (now.ino != start.ino || now.mtime != start.mtime || now.size != start.size || now.dev != start.dev) {
                hlog("package program changed (upgrade): exiting so systemd restarts the checked new version");
                return 0;
            }
        }
        if (r <= 0) continue;
        int cfd = accept4(lfd, nullptr, nullptr, SOCK_CLOEXEC);
        if (cfd < 0) continue;
        struct ucred cr;
        socklen_t cl = sizeof cr;
        bool allowed = getsockopt(cfd, SOL_SOCKET, SO_PEERCRED, &cr, &cl) == 0 &&
                       (cr.uid == 0 || (pkgUid >= 0 && (long)cr.uid == pkgUid) || devMode());
        if (!allowed) { hlog("refused a connection from uid " + std::to_string((long)cr.uid)); close(cfd); continue; }
        struct timeval tv = {10, 0};
        setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        std::string line;
        char buf[4096];
        while (line.size() < 65536 && line.find('\n') == std::string::npos) {
            ssize_t n = read(cfd, buf, sizeof buf);
            if (n <= 0) break;
            line.append(buf, (size_t)n);
        }
        bool parsed = false;
        Json req = Json::parse(trim(line), &parsed);
        Json res = Json::object();
        std::string op = req.get("op").str();
        if (!parsed) { res["ok"] = false; res["error"] = "bad_request"; }
        else if (op == "ping") {
            res["ok"] = true;
            res["version"] = STA_PACKAGE_VERSION;
            res["uid"] = (long)geteuid();
            res["pid"] = (long)getpid();
            // capability bounding set the unit gave it (CapabilityBoundingSet), shown in the diagnostic
            {
                Json pr = Json::object();
                std::istringstream st(readTextFile("/proc/self/status"));
                for (std::string l; std::getline(st, l);)
                    if (l.rfind("CapBnd:", 0) == 0 || l.rfind("CapEff:", 0) == 0 || l.rfind("NoNewPrivs:", 0) == 0)
                        pr[l.substr(0, l.find(':'))] = trim(l.substr(l.find(':') + 1));
                res["proc"] = pr;
            }
            res["storcli"] = storcliInfo(req.get("prefer").str());
            res["tools"] = toolsInfo(req.get("prefer").str());
            Json pk = Json::array();
            for (auto& s : toolPackages()) {
                Json e = Json::object();
                e["key"] = s.key; e["tool"] = s.tool; e["version"] = s.version; e["url"] = s.url; e["file"] = s.file; e["size"] = s.size;
                e["notes"] = s.notes; e["sha256"] = s.sha256; e["fetch"] = s.fetch; e["drivers"] = s.drivers;
                pk.push(e);
            }
            res["packages"] = pk;
            res["install"] = readJsonFile(dir + "/install.json");
        } else if (op == "storcli") res = doStorcli(req);
        else if (op == "tool") res = doTool(req);
        else if (op == "smart") res = doSmart(req);
        else if (op == "action") res = doAction(req);
        else if (op == "kmsg") res = doKmsg(req);
        else if (op == "pcie") res = doPcie(req);
        else if (op == "slots") res = doSlots(req);
        else if (op == "install") {
            std::string key = req.get("key").str(), source = req.get("source").str();
            if (source.empty()) source = "download";
            const ToolPackage* pkg = findPackage(key);
            if (!pkg) { res["ok"] = false; res["error"] = "unknown_package"; }
            else if (source != "download" && source != "upload") { res["ok"] = false; res["error"] = "bad_source"; }
            else if (!contains(pkg->fetch, source)) { res["ok"] = false; res["error"] = "source_not_allowed"; }
            else if (!req.get("accept").b()) { res["ok"] = false; res["error"] = "licence_not_accepted"; }
            else {
                hlog("install " + key + " (" + pkg->tool + ", " + source + ") requested by " + req.get("user").str() + " (licence accepted)");
                startInstall(key, req.get("user").str(), source);
                res["ok"] = true;
            }
        } else if (op == "install_status") { res["ok"] = true; res["install"] = readJsonFile(dir + "/install.json"); }
        else if (op == "remove") {
            std::string err, tool = req.get("tool").str().empty() ? "storcli" : req.get("tool").str();
            res["ok"] = removeTool(tool, err);
            if (!err.empty()) res["error"] = err;
            hlog("remove " + tool + ": " + (err.empty() ? std::string("done") : err));
        } else { res["ok"] = false; res["error"] = "unknown_op"; }
        std::string reply = res.dump() + "\n";
        size_t off = 0;
        while (off < reply.size()) {
            ssize_t n = write(cfd, reply.data() + off, reply.size() - off);
            if (n <= 0) break;
            off += (size_t)n;
        }
        close(cfd);
    }
}

Json helperCall(const Json& req, int timeoutS) {
    Json err = Json::object();
    err["ok"] = false;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof sa.sun_path, "%s", helperSocket().c_str());
    if (fd < 0 || connect(fd, (struct sockaddr*)&sa, sizeof sa) != 0) {
        err["error"] = "no_helper";
        err["detail"] = strerror(errno);
        if (fd >= 0) close(fd);
        return err;
    }
    std::string line = req.dump() + "\n";
    if (write(fd, line.data(), line.size()) < 0) { close(fd); err["error"] = "helper_write"; return err; }
    std::string out;
    char buf[65536];
    time_t deadline = time(nullptr) + timeoutS;
    for (;;) {
        struct pollfd p = {fd, POLLIN, 0};
        int left = (int)(deadline - time(nullptr));
        if (left <= 0) { close(fd); err["error"] = "helper_timeout"; return err; }
        int r = poll(&p, 1, left * 1000);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) continue;
        ssize_t n = read(fd, buf, sizeof buf);
        if (n <= 0) break;
        out.append(buf, (size_t)n);
        if (out.size() > 16 * 1024 * 1024) break;
    }
    close(fd);
    bool parsed = false;
    Json j = Json::parse(trim(out), &parsed);
    if (!parsed) { err["error"] = "helper_bad_answer"; return err; }
    return j;
}

}  // namespace sta
