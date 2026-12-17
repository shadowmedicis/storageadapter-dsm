// storcli's JSON output ("J"), read the way megaraid-dashboard and the node-exporter storcli
// collector do. Broadcom changes key names between releases, so every lookup is tolerant: keys
// are matched case-insensitively and on prefixes, and anything missing stays null.
#include "app.h"

#include <algorithm>
#include <cstring>
#include <ctime>
#include <sstream>

namespace sta {

namespace {

const Json& key(const Json& o, const char* k) {
    static const Json nul;
    if (!o.isObject()) return nul;
    std::string want = lower(k);
    for (auto& kv : o.items()) if (lower(kv.first) == want) return kv.second;
    for (auto& kv : o.items()) if (startsWith(lower(kv.first), want)) return kv.second;
    return nul;
}

std::string sv(const Json& v) {
    if (v.isString()) return trim(v.str());
    if (v.isNumber()) { double d = v.num(); return d == (long long)d ? std::to_string((long long)d) : fmt("%g", d); }
    return "";
}

// Property/Value lists (CacheVault, controller properties) flattened into one object.
void flattenProps(const Json& v, Json& out) {
    if (v.isArray()) {
        for (auto& e : v.elems()) {
            if (e.isObject() && (e.has("Property") || e.has("Ctrl_Prop")) && e.has("Value"))
                out[sv(e.has("Property") ? e.get("Property") : e.get("Ctrl_Prop"))] = e.get("Value");
            else flattenProps(e, out);
        }
    } else if (v.isObject()) {
        for (auto& kv : v.items()) {
            if (kv.second.isArray() || kv.second.isObject()) flattenProps(kv.second, out);
        }
    }
}

int tempIn(const std::string& s) {
    // "39C (102.20 F)", "31 C", "58"
    double v = toNum(s, -1);
    return v > -50 && v < 200 ? (int)v : -1;
}

int findTemp(const Json& v, int depth) {
    if (depth > 8) return -1;
    if (v.isObject()) {
        for (auto& kv : v.items()) {
            std::string k = lower(kv.first);
            if (contains(k, "temperature") && (contains(k, "roc") || contains(k, "degree") || contains(k, "controller")) && !contains(k, "sensor")) {
                int t = tempIn(sv(kv.second));
                if (t >= 0) return t;
            }
            // {"Ctrl_Prop":"ROC temperature(Degree Celsius)","Value":"58"}
            if ((k == "ctrl_prop" || k == "property") && contains(lower(sv(kv.second)), "temperature") && !contains(lower(sv(kv.second)), "sensor")) {
                int t = tempIn(sv(v.get("Value")));
                if (t >= 0) return t;
            }
        }
        for (auto& kv : v.items()) { int t = findTemp(kv.second, depth + 1); if (t >= 0) return t; }
    } else if (v.isArray()) {
        for (auto& e : v.elems()) { int t = findTemp(e, depth + 1); if (t >= 0) return t; }
    }
    return -1;
}

std::string vdStateKey(const std::string& s) {
    std::string l = lower(s);
    if (l == "optl" || l == "optimal") return "optimal";
    if (l == "pdgd" || contains(l, "partially")) return "partially_degraded";
    if (l == "dgrd" || contains(l, "degraded")) return "degraded";
    if (l == "ofln" || contains(l, "offline")) return "offline";
    if (l == "rec" || contains(l, "recover")) return "recovery";
    return "other";
}

std::string pdStateKey(const std::string& s) {
    std::string l = lower(s);
    if (l == "onln" || l == "online") return "online";
    if (l == "rbld" || contains(l, "rebuild")) return "rebuild";
    if (l == "ugood" || l == "ugunsp") return "unconfigured";
    if (l == "dhs" || l == "ghs") return "hotspare";
    if (l == "jbod") return "jbod";
    if (l == "offln" || l == "offline") return "offline";
    if (contains(l, "failed") || l == "ubad" || l == "ubunsp" || l == "msng") return "failed";
    return "other";
}

Json pdRow(const Json& r) {
    Json p = Json::object();
    p["slot"] = sv(key(r, "EID:Slt"));
    p["did"] = key(r, "DID");
    p["state"] = sv(key(r, "State"));
    p["stateKey"] = pdStateKey(sv(key(r, "State")));
    p["dg"] = sv(key(r, "DG"));
    // drive of a configuration made on another controller, not imported (DG "F", state "Frgn")
    p["foreign"] = p.get("dg").str() == "F" || contains(lower(p.get("state").str()), "frgn");
    p["size"] = sv(key(r, "Size"));
    p["intf"] = sv(key(r, "Intf"));
    p["med"] = sv(key(r, "Med"));
    p["model"] = sv(key(r, "Model"));
    return p;
}

}  // namespace

Json storcliResponse(const std::string& text, bool* ok) {
    size_t brace = text.find('{');   // storcli may print a line before the JSON
    bool parsed = false;
    Json j = brace == std::string::npos ? Json() : Json::parse(text.substr(brace), &parsed);
    const Json& c0 = key(j, "Controllers").at(0);
    std::string status = sv(key(key(c0, "Command Status"), "Status"));
    if (ok) *ok = parsed && status == "Success";
    Json r = key(c0, "Response Data");
    if (r.isNull() && parsed) r = Json::object();
    if (!r.isNull()) {
        Json& rr = r;
        rr["_status"] = status;
        rr["_description"] = sv(key(key(c0, "Command Status"), "Description"));
        rr["_cli"] = sv(key(key(c0, "Command Status"), "CLI Version"));
    }
    return r;
}

int storcliTemperature(const Json& resp) { return findTemp(resp, 0); }

std::string storcliPciAddress(const Json& resp) {
    const Json& bus = key(resp, "Bus");
    if (bus.isObject() && !key(bus, "Bus Number").isNull())
        return fmt("0000:%02llx:%02llx.%llx", key(bus, "Bus Number").i(), key(bus, "Device Number").i(), key(bus, "Function Number").i());
    std::string a = sv(key(key(resp, "Basics"), "PCI Address"));   // "00:01:00:00": domain, bus, device, function
    unsigned v[4] = {0, 0, 0, 0};
    if (sscanf(a.c_str(), "%x:%x:%x:%x", &v[0], &v[1], &v[2], &v[3]) == 4) return fmt("%04x:%02x:%02x.%x", v[0], v[1], v[2], v[3]);
    return "";
}

void applyStorcliAll(Json& card, const Json& r) {
    const Json& basics = key(r, "Basics");
    const Json& ver = key(r, "Version");
    const Json& st = key(r, "Status");
    const Json& hw = key(r, "HwCfg");
    Json s = Json::object();
    s["model"] = sv(key(basics, "Model"));
    s["serial"] = sv(key(basics, "Serial Number"));
    s["fwPackage"] = sv(key(ver, "Firmware Package Build"));
    s["fw"] = sv(key(ver, "Firmware Version"));
    s["bios"] = sv(key(ver, "Bios Version"));
    s["nvdata"] = sv(key(ver, "NVDATA Version"));
    s["status"] = sv(key(st, "Controller Status"));
    s["memCorrectable"] = key(st, "Memory Correctable Errors");
    s["memUncorrectable"] = key(st, "Memory Uncorrectable Errors");
    s["memory"] = sv(key(hw, "On Board Memory Size"));
    s["bbu"] = sv(key(hw, "BBU"));
    s["backendPorts"] = key(hw, "Backend Port Count");
    s["alarm"] = sv(key(hw, "Alarm"));   // MegaRAID buzzer: "Present", "Absent"
    s["personality"] = sv(key(key(r, "Capabilities"), "Current Personality"));
    s["cli"] = r.get("_cli");
    int t = storcliTemperature(r);
    if (t >= 0) s["temp"] = t;
    card["storcli"] = s;
    if (!s.get("model").str().empty() && card.get("board").str().empty()) {
        std::string m = s.get("model").str();
        for (const char* pre : {"AVAGO ", "LSI ", "Broadcom ", "BROADCOM "}) if (startsWith(m, pre)) m = m.substr(strlen(pre));
        if (startsWith(m, "SAS9")) m = "SAS " + m.substr(3);
        card["board"] = m;
        card["name"] = m;
    }
    if (card.get("fw").str().empty()) card["fw"] = s.get("fwPackage").str().empty() ? s.get("fw").str() : s.get("fwPackage").str();
    if (card.get("kind").str() == "raid" && !s.get("fwPackage").str().empty()) card["fw"] = s.get("fwPackage").str();
    if (card.get("bios").str().empty()) {
        std::string b = s.get("bios").str();
        card["bios"] = b.substr(0, b.find('_'));
    }
    Json& raid = card["raid"];
    if (!raid.isObject()) raid = Json::object();
    if (r.has("VD LIST")) {
        Json vds = Json::array();
        for (auto& v : key(r, "VD LIST").elems()) {
            Json d = Json::object();
            std::string dgvd = sv(key(v, "DG/VD"));
            d["dgvd"] = dgvd;
            d["id"] = atoi(dgvd.substr(dgvd.find('/') + 1).c_str());
            d["type"] = sv(key(v, "TYPE"));
            d["state"] = sv(key(v, "State"));
            d["stateKey"] = vdStateKey(sv(key(v, "State")));
            d["size"] = sv(key(v, "Size"));
            d["cache"] = sv(key(v, "Cache"));
            d["consist"] = sv(key(v, "Consist"));
            d["name"] = sv(key(v, "Name"));
            vds.push(d);
        }
        raid["vds"] = vds;
    }
    if (r.has("PD LIST")) {
        Json pds = Json::array();
        for (auto& p : key(r, "PD LIST").elems()) pds.push(pdRow(p));
        raid["pds"] = pds;
    }
    if (r.has("Cachevault_Info")) {
        const Json& cv = key(r, "Cachevault_Info").at(0);
        Json c = raid.get("cv").isObject() ? raid.get("cv") : Json::object();
        c["model"] = sv(key(cv, "Model"));
        c["state"] = sv(key(cv, "State"));
        int t2 = tempIn(sv(key(cv, "Temp")));
        if (t2 >= 0) c["temp"] = t2;
        raid["cv"] = c;
    }
    if (r.has("BBU_Info")) {
        const Json& b = key(r, "BBU_Info").at(0);
        Json c = Json::object();
        c["model"] = sv(key(b, "Model"));
        c["state"] = sv(key(b, "State"));
        c["bbu"] = true;
        raid["cv"] = c;
    }
}

void applyStorcliVd(Json& card, const Json& r) {
    Json& raid = card["raid"];
    if (!raid.isObject()) raid = Json::object();
    Json vds = raid.get("vds").isArray() ? raid.get("vds") : Json::array();
    for (auto& kv : r.items()) {
        // "/c1/v0": [row]   "VD0 Properties": {...}   "PDs for VD 0": [...]
        size_t vp = kv.first.find("/v");
        if (kv.first[0] == '/' && vp != std::string::npos && kv.second.isArray()) {
            int id = atoi(kv.first.c_str() + vp + 2);
            const Json& row = kv.second.at(0);
            bool found = false;
            for (size_t i = 0; i < vds.size(); i++) if (vds.at(i).get("id").i() == id) found = true;
            if (!found) {
                Json d = Json::object();
                d["id"] = id;
                d["dgvd"] = sv(key(row, "DG/VD"));
                d["type"] = sv(key(row, "TYPE"));
                d["state"] = sv(key(row, "State"));
                d["stateKey"] = vdStateKey(sv(key(row, "State")));
                d["size"] = sv(key(row, "Size"));
                d["cache"] = sv(key(row, "Cache"));
                d["consist"] = sv(key(row, "Consist"));
                vds.push(d);
            }
        }
    }
    for (size_t i = 0; i < vds.size(); i++) {
        Json& d = vds.at(i);
        int id = (int)d.get("id").i();
        const Json& props = key(r, ("VD" + std::to_string(id) + " Properties").c_str());
        if (props.isObject()) {
            d["strip"] = sv(key(props, "Strip Size"));
            d["osDev"] = sv(key(props, "OS Drive Name"));
            d["drivesPerSpan"] = sv(key(props, "Number of Drives Per Span"));
            d["writeInitial"] = sv(key(props, "Write Cache(initial setting)"));
            d["activeOps"] = sv(key(props, "Active Operations"));
        }
        const Json& pds = key(r, ("PDs for VD " + std::to_string(id)).c_str());
        if (pds.isArray()) {
            Json list = Json::array();
            for (auto& p : pds.elems()) list.push(pdRow(p));
            d["pds"] = list;
        }
        // Cache column: R/NR read ahead, WB/WT/AWB write policy, C/D cached/direct IO
        std::string cache = d.get("cache").str();
        d["read"] = startsWith(cache, "NR") ? "NoReadAhead" : startsWith(cache, "R") ? "ReadAhead" : "";
        d["write"] = contains(cache, "AWB") ? "AlwaysWriteBack" : contains(cache, "WB") ? "WriteBack" : contains(cache, "WT") ? "WriteThrough" : "";
    }
    raid["vds"] = vds;
}

void applyStorcliPd(Json& card, const Json& r) {
    Json& raid = card["raid"];
    if (!raid.isObject()) raid = Json::object();
    Json pds = Json::array();
    for (auto& kv : r.items()) {
        // "Drive /c1/e252/s0": [row]   "Drive /c1/e252/s0 - Detailed Information": {...}
        if (!startsWith(kv.first, "Drive /") || contains(kv.first, " - ") || !kv.second.isArray()) continue;
        Json p = pdRow(kv.second.at(0));
        const Json& det = key(r, (kv.first + " - Detailed Information").c_str());
        const Json& state = key(det, (kv.first + " State").c_str());
        const Json& attr = key(det, (kv.first + " Device attributes").c_str());
        p["temp"] = tempIn(sv(key(state, "Drive Temperature")));
        p["mediaErr"] = key(state, "Media Error Count").i(0);
        p["otherErr"] = key(state, "Other Error Count").i(0);
        p["predFail"] = key(state, "Predictive Failure Count").i(0);
        p["smart"] = lower(sv(key(state, "S.M.A.R.T alert flagged by drive"))) == "yes";
        p["serial"] = sv(key(attr, "SN"));
        p["fwRev"] = sv(key(attr, "Firmware Revision"));
        p["vendor"] = sv(key(attr, "Manufacturer Id"));
        std::string mn = sv(key(attr, "Model Number"));
        if (!mn.empty()) p["model"] = mn;
        p["speed"] = sv(key(attr, "Link Speed"));
        p["deviceSpeed"] = sv(key(attr, "Device Speed"));
        pds.push(p);
    }
    if (pds.size()) raid["pds"] = pds;
}

void applyStorcliCv(Json& card, const Json& r) {
    Json& raid = card["raid"];
    if (!raid.isObject()) raid = Json::object();
    Json flat = Json::object();
    flattenProps(r, flat);
    Json c = raid.get("cv").isObject() ? raid.get("cv") : Json::object();
    c["present"] = true;
    for (auto& kv : flat.items()) {
        std::string k = lower(kv.first), v = sv(kv.second);
        if (k == "type" || k == "model") c["model"] = v;
        else if (k == "state") c["state"] = v;
        else if (k == "temperature") { int t = tempIn(v); if (t >= 0) c["temp"] = t; }
        else if (k == "capacitance" || k == "remaining capacity" || k == "relative state of charge") { double p = toNum(v, -1); if (p >= 0 && p <= 100) c["charge"] = (int)p; }
        else if (contains(k, "next learn")) c["nextLearn"] = trim(v.substr(0, v.find(" (")));
        else if (k == "replacement required") c["replace"] = lower(v) == "yes";
        else if (contains(k, "learn cycle status")) c["learnStatus"] = v;
        else if (k == "auto-learn mode" || k == "auto learn mode") c["learnMode"] = v;
        else if (contains(k, "learn") && (contains(k, "last") || contains(k, "previous"))) c["lastLearn"] = trim(v.substr(0, v.find(" (")));
    }
    raid["cv"] = c;
}

void applyStorcliBg(Json& card, const Json& patrol, const Json& cc, const Json& rebuild) {
    (void)rebuild;
    Json& raid = card["raid"];
    if (!raid.isObject()) raid = Json::object();
    Json bg = Json::object();
    Json pf = Json::object(), cf = Json::object();
    flattenProps(patrol, pf);
    flattenProps(cc, cf);
    for (auto& kv : pf.items()) {
        std::string k = lower(kv.first), v = sv(kv.second);
        if (k == "pr current state") {   // "Active 34", "Stopped"
            Json p = Json::object();
            p["active"] = startsWith(lower(v), "active");
            p["pct"] = p.get("active").b() ? Json((int)toNum(v.substr(v.find(' ') == std::string::npos ? v.size() : v.find(' ')), 0)) : Json();
            p["state"] = v;
            bg["patrol"] = p;
        } else if (k == "pr execution delay" || k == "pr rate" || k == "patrol read rate") bg["patrolRate"] = v;
        else if (k == "pr next start time") bg["patrolNext"] = v;
        else if (k == "pr mode") bg["patrolMode"] = v;           // Auto, Manual, Disable
        else if (k == "pr iterations completed") bg["patrolRuns"] = v;
    }
    for (auto& kv : cf.items()) {
        std::string k = lower(kv.first), v = sv(kv.second);
        if (k == "cc current state") bg["ccState"] = v;
        else if (k == "cc next starttime" || k == "cc next start time") bg["ccNext"] = v;
        else if (contains(k, "cc last") || contains(k, "last cc")) bg["ccLast"] = v;
        else if (k == "cc rate") bg["ccRate"] = v;
        else if (k == "cc operation mode") bg["ccMode"] = v;     // Concurrent, Sequential, Disable(d)
        else if (k == "cc number of iterations") bg["ccRuns"] = v;
    }
    // rebuild: any physical drive rebuilding
    for (auto& p : raid.get("pds").elems()) if (p.get("stateKey").str() == "rebuild") bg["rebuild"] = p.get("slot");
    raid["bg"] = bg;
}

std::string maskSerials(const std::string& text) {
    std::string out = text;
    // raw inquiry data holds the disk serial number in ASCII: drop it
    for (size_t pos = 0; (pos = out.find("\"Inquiry Data\"", pos)) != std::string::npos;) {
        size_t q = out.find('"', out.find(':', pos + 14) + 1), e = q == std::string::npos ? q : out.find('"', q + 1);
        if (q == std::string::npos || e == std::string::npos) break;
        out.replace(q + 1, e - q - 1, "(removed)");
        pos = q + 10;
    }
    // storcli's "show" names the NAS: drop it
    for (size_t pos = 0; (pos = out.find("\"Host Name\"", pos)) != std::string::npos;) {
        size_t q = out.find('"', out.find(':', pos + 11) + 1), e = q == std::string::npos ? q : out.find('"', q + 1);
        if (q == std::string::npos || e == std::string::npos) break;
        out.replace(q + 1, e - q - 1, "***");
        pos = q + 4;
    }
    // kernel lines "device_name(0x5000cca2...)" carry the disk's WWN: keep the last 4 digits
    for (size_t pos = 0; (pos = out.find("device_name(0x", pos)) != std::string::npos;) {
        size_t b = pos + 14, e = out.find(')', b);
        if (e == std::string::npos || e - b > 32) { pos = b; continue; }
        if (e - b > 4) out.replace(b, e - b - 4, "***");
        pos = b + 1;
    }
    for (const char* k : {"\"Serial Number\"", "\"SN\"", "\"Serial No\"", "\"serial\"", "\"Mfg. Serial\"", "\"Serial\"", "\"WWN\""}) {
        size_t pos = 0;
        while ((pos = out.find(k, pos)) != std::string::npos) {
            size_t q = out.find('"', out.find(':', pos + strlen(k)) + 1);
            size_t e = q == std::string::npos ? q : out.find('"', q + 1);
            if (q == std::string::npos || e == std::string::npos || e - q > 64) { pos += strlen(k); continue; }
            std::string val = out.substr(q + 1, e - q - 1);
            std::string t = trim(val);
            std::string masked = t.size() > 4 ? "***" + t.substr(t.size() - 4) : t;
            out.replace(q + 1, e - q - 1, masked);
            pos = q + 1 + masked.size();
        }
    }
    // text outputs (ssacli, arcconf, cli64): "Serial Number: X", "Serial number : X", "WWID: X",
    // "World-wide name : X", "Host Name : X" — the value keeps its last 4 characters
    std::string res;
    size_t start = 0;
    while (start < out.size()) {
        size_t nl = out.find('\n', start);
        std::string line = out.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        size_t colon = line.find(':');
        // arcconf LIST: "Controller 1: : Optimal, Slot 6, Mixed, <model>, <serial>, <WWN>"
        if (startsWith(trim(line), "Controller ") && std::count(line.begin(), line.end(), ',') >= 4 && line.find('"') == std::string::npos) {
            std::vector<std::string> f;
            std::stringstream ss(line);
            for (std::string x; std::getline(ss, x, ',');) f.push_back(x);
            for (size_t i = 4; i < f.size() && i < 6; i++) {
                std::string v = trim(f[i]);
                f[i] = " " + (v.size() > 4 ? "***" + v.substr(v.size() - 4) : std::string("***"));
            }
            line.clear();
            for (size_t i = 0; i < f.size(); i++) line += (i ? "," : "") + f[i];
            colon = std::string::npos;
        }
        if (colon != std::string::npos && line.find('"') == std::string::npos) {
            std::string k = lower(trim(line.substr(0, colon)));
            bool serial = contains(k, "serial") || k == "wwid" || k == "wwn" || contains(k, "world-wide") || contains(k, "world wide") ||
                          k == "unique id" || k == "host name" || k == "hostname";
            std::string v = trim(line.substr(colon + 1));
            if (serial && !v.empty() && k.size() < 48) {
                std::string masked = (k == "host name" || k == "hostname" || v.size() <= 4) ? "***" : "***" + v.substr(v.size() - 4);
                line = line.substr(0, colon + 1) + " " + masked;
            }
        }
        res += line;
        if (nl == std::string::npos) break;
        res += '\n';
        start = nl + 1;
    }
    return res;
}

// SAS addresses, WWNs and other runs of 12+ hexadecimal digits keep their last 4 digits.
std::string maskHexRuns(const std::string& v) {
    std::string d;
    for (size_t i = 0; i < v.size();) {
        size_t j = i;
        while (j < v.size() && isxdigit((unsigned char)v[j])) j++;
        if (j - i >= 12) { d += "…" + v.substr(j - 4, 4); i = j; }
        else if (j > i) { d += v.substr(i, j - i); i = j; }
        else d += v[i++];
    }
    return d;
}

// "show events" text: one block per event
//   seqNum: 0x00004a5b
//   Time: Mon Dec 15 10:12:01 2026          (or "Seconds since power on: 1234")
//   Code: 0x00000071
//   Class: 0                                 -2 debug, -1 progress, 0 info, 1 warning, 2 critical, 3 fatal, 4 dead
//   Event Description: Unexpected sense: PD 08(e0x20/s8) Path 5000c50012345678, ...
// SAS addresses and other long hexadecimal numbers keep their last 4 digits.
Json storcliEvents(const std::string& text) {
    Json list = Json::array();
    Json e;
    auto flush = [&]() { if (e.isObject() && e.has("seq")) list.push(e); e = Json(); };
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        size_t c = line.find(':');
        if (c == std::string::npos) continue;
        std::string k = lower(trim(line.substr(0, c))), v = trim(line.substr(c + 1));
        if (k == "seqnum") {
            flush();
            e = Json::object();
            e["seq"] = (long long)strtoll(v.c_str(), nullptr, 0);
            e["cls"] = 0;
        } else if (!e.isObject()) continue;
        else if (k == "time") {
            e["time"] = v;
            struct tm tm = {};
            if (strptime(v.c_str(), "%a %b %d %H:%M:%S %Y", &tm)) { tm.tm_isdst = -1; e["at"] = (long long)mktime(&tm); }
        } else if (k == "code") e["code"] = v;
        else if (k == "class") e["cls"] = (long long)atoi(v.c_str());
        else if (k == "event description") e["desc"] = maskHexRuns(v).substr(0, 300);
    }
    flush();
    return list;
}

}  // namespace sta
