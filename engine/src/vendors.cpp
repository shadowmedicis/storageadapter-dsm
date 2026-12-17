// Text outputs of the other vendors' tools, read into the fields storcli's JSON fills
// (storcli.cpp), so that the interface and the alert rules do not depend on the vendor:
//   card["storcli"]  controller: model, serial, fw, bios, status, temp, memory, mode, cli
//   card["raid"]     vds (logical drives), pds (physical drives), cv (cache backup unit)
// States are normalised to storcli's keys: optimal / degraded / partially_degraded / offline /
// recovery for logical drives, online / rebuild / unconfigured / hotspare / jbod / failed for
// physical drives.
//
// The formats follow the vendors' manuals and the outputs published by the projects that read
// them (Zabbix, Checkmk and Nagios plugins, Prometheus exporters). The parsers are tolerant:
// unknown lines are skipped, missing values stay empty.
#include "app.h"

#include <cstring>
#include <sstream>

namespace sta {

namespace {

struct Line { int indent; std::string text, key, value; bool kv; };

std::vector<Line> lines(const std::string& text) {
    std::vector<Line> out;
    std::stringstream ss(text);
    for (std::string l; std::getline(ss, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        Line x;
        x.indent = 0;
        while (x.indent < (int)l.size() && (l[x.indent] == ' ' || l[x.indent] == '\t')) x.indent++;
        x.text = trim(l);
        if (x.text.empty()) continue;
        // "key : value" or "key: value"; a value may itself hold colons (PCI address, times), and so
        // may a key, inside parentheses: "PCI Address (Domain:Bus:Device.Function): 0000:04:00.0"
        size_t c = std::string::npos;
        for (size_t i = 0, depth = 0; i < x.text.size(); i++) {
            if (x.text[i] == '(') depth++;
            else if (x.text[i] == ')' && depth) depth--;
            else if (x.text[i] == ':' && !depth) { c = i; break; }
        }
        x.kv = c != std::string::npos && c > 0;
        if (x.kv) { x.key = trim(x.text.substr(0, c)); x.value = trim(x.text.substr(c + 1)); }
        out.push_back(x);
    }
    return out;
}

int tempOf(const std::string& v) {   // "58 C/ 136 F (Normal)", "33", "40 (Celsius)", "25 deg C"
    if (v.empty() || !(isdigit((unsigned char)v[0]) || v[0] == '-')) return -1;
    double t = toNum(v, -1);
    return t > -50 && t < 200 ? (int)t : -1;
}

std::string vdKey(const std::string& s) {
    std::string l = lower(s);
    if (l == "ok" || l == "optimal" || l == "normal") return "optimal";
    if (contains(l, "interim recovery") || contains(l, "degraded") || contains(l, "impacted") || contains(l, "suboptimal")) return "degraded";
    if (contains(l, "rebuild") || contains(l, "recover") || contains(l, "ready for rebuild")) return "recovery";
    if (contains(l, "fail") || contains(l, "offline") || contains(l, "missing")) return "offline";
    return "other";
}

std::string pdKey(const std::string& s, bool inArray) {
    std::string l = lower(s);
    if (contains(l, "fail") || contains(l, "missing") || contains(l, "offline")) return "failed";
    if (contains(l, "rebuild")) return "rebuild";
    if (contains(l, "spare")) return "hotspare";
    if (l == "raw" || contains(l, "pass through") || contains(l, "jbod") || contains(l, "hba")) return "jbod";
    if (l == "ready" || l == "free" || contains(l, "unconfigured") || contains(l, "unassigned")) return "unconfigured";
    if (l == "ok" || l == "online" || contains(l, "predictive")) return inArray ? "online" : "unconfigured";
    return "other";
}

Json& raidOf(Json& data) {
    Json& r = data["raid"];
    if (!r.isObject()) r = Json::object();
    return r;
}

std::string ssacliLevel(const std::string& ft) {   // Fault Tolerance: 0, 1, 1+0, 5, 6, 50, 60, 1 (ADM)
    std::string f = trim(ft);
    if (f == "1+0") return "RAID10";
    if (startsWith(f, "1 (ADM)") || startsWith(f, "1ADM")) return "RAID1 ADM";
    if (f == "6" || contains(f, "ADG")) return "RAID6";
    return f.empty() ? "" : "RAID" + f.substr(0, f.find(' '));
}

}  // namespace

// ---------------------------------------------------------------- ssacli (HPE)

std::vector<VendorCtl> ssacliControllers(const std::string& text) {
    std::vector<VendorCtl> out;
    VendorCtl* cur = nullptr;
    for (auto& l : lines(text)) {
        if (l.indent == 0 && contains(l.text, " in Slot ")) {   // "Smart Array P420i in Slot 0 (Embedded)"
            out.push_back(VendorCtl());
            cur = &out.back();
            cur->model = trim(l.text.substr(0, l.text.find(" in Slot ")));
            cur->ctl = atoi(l.text.c_str() + l.text.find(" in Slot ") + 9);
            cur->data = Json::object();
            Json s = Json::object();
            s["model"] = cur->model;
            s["cli"] = "ssacli";
            cur->data["storcli"] = s;
            continue;
        }
        if (!cur || !l.kv) continue;
        Json& s = cur->data["storcli"];
        std::string k = lower(l.key);
        if (k == "slot") cur->ctl = atoi(l.value.c_str());
        else if (k == "serial number") s["serial"] = l.value;
        else if (k == "controller status") s["status"] = l.value;
        else if (k == "firmware version") s["fw"] = l.value;
        else if (k == "controller temperature (c)") { int t = tempOf(l.value); if (t >= 0) s["temp"] = t; }
        else if (k == "cache status") s["cacheStatus"] = l.value;
        else if (k == "total cache size") s["memory"] = l.value + " GB";
        else if (k == "controller mode") s["personality"] = l.value;
        else if (k == "number of ports") s["ports"] = l.value;
        else if (startsWith(k, "pci address")) cur->pci = lower(l.value);
        else if (k == "battery/capacitor status") { Json& cv = raidOf(cur->data)["cv"]; if (!cv.isObject()) cv = Json::object(); cv["present"] = true; cv["state"] = l.value; }
        else if (k == "cache backup power source") { Json& cv = raidOf(cur->data)["cv"]; if (!cv.isObject()) cv = Json::object(); cv["model"] = l.value; }
        else if (startsWith(k, "capacitor temperature")) { Json& cv = raidOf(cur->data)["cv"]; if (!cv.isObject()) cv = Json::object(); int t = tempOf(l.value); if (t >= 0) cv["temp"] = t; }
    }
    for (auto& c : out) {
        Json& s = c.data["storcli"];
        if (s.has("temp")) { c.data["temp"] = s.get("temp"); }
    }
    return out;
}

void applySsacliConfig(Json& data, const std::string& text) {
    Json& raid = raidOf(data);
    Json vds = Json::array(), pds = Json::array();
    std::string array;        // "A", "B"… "" when unassigned
    std::string section;      // array, unassigned, hba
    Json* obj = nullptr;      // current logical drive or physical drive
    bool isPd = false;
    int objIndent = 0;
    auto flush = [&]() { obj = nullptr; };
    for (auto& l : lines(text)) {
        if (obj && l.indent <= objIndent) {
            if (isPd) pds.push(*obj); else vds.push(*obj);
            delete obj;
            flush();
        }
        std::string low = lower(l.text);
        if (startsWith(low, "array: ") || startsWith(low, "array ")) {
            // "Array: A" (current) or "array A (SAS, Unused Space: 0  MB)" (older releases)
            std::string rest = trim(l.text.substr(5));
            if (!rest.empty() && rest[0] == ':') rest = trim(rest.substr(1));
            array = rest.substr(0, rest.find(' '));
            section = "array";
            continue;
        }
        if (low == "unassigned") { section = "unassigned"; array.clear(); continue; }
        if (startsWith(low, "hba drives")) { section = "hba"; array.clear(); continue; }
        if (startsWith(low, "logical drive: ")) {
            obj = new Json(Json::object());
            isPd = false;
            objIndent = l.indent;
            Json& d = *obj;
            d["id"] = atoi(l.value.c_str());
            d["dgvd"] = array + "/" + l.value;
            d["dg"] = array;
            d["pds"] = Json::array();
            continue;
        }
        if (startsWith(low, "physicaldrive ")) {
            if (obj) continue;   // "Mirror Group 1:" lists inside a logical drive
            obj = new Json(Json::object());
            isPd = true;
            objIndent = l.indent;
            Json& p = *obj;
            p["slot"] = trim(l.text.substr(14));
            p["dg"] = array;
            p["section"] = section;
            continue;
        }
        if (!obj || !l.kv) continue;
        Json& o = *obj;
        std::string k = lower(l.key);
        if (!isPd) {
            if (k == "size") o["size"] = l.value;
            else if (k == "fault tolerance") o["type"] = ssacliLevel(l.value);
            else if (k == "status") { o["state"] = l.value; o["stateKey"] = vdKey(l.value); }
            else if (k == "disk name") o["osDev"] = l.value;
            else if (k == "logical drive label") o["name"] = l.value;
            else if (k == "caching") o["cache"] = l.value;
            else if (k == "strip size") o["strip"] = l.value;
            else if (startsWith(k, "parity initialization status") || k == "rebuild progress" || startsWith(k, "recovery progress")) o["activeOps"] = l.value;
        } else {
            if (k == "status") o["state"] = l.value;
            else if (k == "drive type") o["driveType"] = l.value;
            else if (k == "interface type") { o["intf"] = contains(l.value, "SATA") ? "SATA" : contains(l.value, "NVMe") ? "NVMe" : "SAS"; o["med"] = contains(l.value, "Solid State") ? "SSD" : "HDD"; }
            else if (k == "size") o["size"] = l.value;
            else if (k == "model") { std::string m = l.value; size_t sp = m.find("  "); o["vendor"] = sp == std::string::npos ? "" : trim(m.substr(0, sp)); o["model"] = trim(sp == std::string::npos ? m : m.substr(sp)); }
            else if (k == "serial number") o["serial"] = l.value;
            else if (k == "firmware revision") o["fwRev"] = l.value;
            else if (k == "current temperature (c)") o["temp"] = tempOf(l.value);
            else if (k == "phy transfer rate") o["speed"] = trim(l.value.substr(0, l.value.find(',')));
        }
    }
    if (obj) { if (isPd) pds.push(*obj); else vds.push(*obj); delete obj; }
    // normalise the physical drives' states, and list them under their logical drives
    for (size_t i = 0; i < pds.size(); i++) {
        Json& p = pds.at(i);
        std::string sect = p.get("section").str(), st = p.get("state").str();
        bool spare = contains(lower(p.get("driveType").str()), "spare");
        std::string key = pdKey(st, sect == "array");
        if (sect == "hba" && key == "unconfigured") key = "jbod";
        if (spare && key == "online") key = "hotspare";
        p["stateKey"] = key;
        p["smart"] = contains(lower(st), "predictive");
        p.erase("section");
        p.erase("driveType");
        for (size_t v = 0; v < vds.size(); v++)
            if (!p.get("dg").str().empty() && vds.at(v).get("dg").str() == p.get("dg").str()) {
                Json mini = Json::object();
                mini["slot"] = p.get("slot"); mini["state"] = p.get("state"); mini["stateKey"] = p.get("stateKey");
                mini["size"] = p.get("size"); mini["model"] = p.get("model"); mini["intf"] = p.get("intf"); mini["med"] = p.get("med");
                vds.at(v)["pds"].push(mini);
            }
    }
    raid["vds"] = vds;
    raid["pds"] = pds;
}

// ---------------------------------------------------------------- arcconf (Microchip / Adaptec)

std::vector<VendorCtl> arcconfList(const std::string& text) {
    // "   Controller 1:             : Optimal, Slot 1, RAID (Expose RAW), Adaptec ASR71605, 7A4613A4E3C, 50000D1105B8EA80"
    std::vector<VendorCtl> out;
    for (auto& l : lines(text)) {
        if (!startsWith(l.text, "Controller ") || !isdigit((unsigned char)l.text[11])) continue;
        VendorCtl c;
        c.ctl = atoi(l.text.c_str() + 11);
        size_t p = l.text.find(": ", 11);
        std::string rest = p == std::string::npos ? "" : trim(l.text.substr(p + 1));
        if (!rest.empty() && rest[0] == ':') rest = trim(rest.substr(1));
        std::vector<std::string> f;
        std::stringstream ss(rest);
        for (std::string x; std::getline(ss, x, ',');) f.push_back(trim(x));
        c.data = Json::object();
        Json s = Json::object();
        s["cli"] = "arcconf";
        if (f.size() > 0) s["status"] = f[0];
        if (f.size() > 3) { c.model = f[3]; s["model"] = f[3]; }
        if (f.size() > 2) s["personality"] = f[2];
        c.data["storcli"] = s;
        out.push_back(c);
    }
    return out;
}

std::string arcconfPci(const std::string& text) {
    // "PCI Address (Domain:Bus:Device:Function) : 0:3:0:0", older "PCI Address (Bus:Device:Function) : 3:0:0"
    for (auto& l : lines(text)) {
        if (!l.kv || !startsWith(lower(l.key), "pci address")) continue;
        std::string v = l.text.substr(l.text.find(':', l.text.find(')')) + 1);
        unsigned a[4] = {0, 0, 0, 0};
        int n = sscanf(trim(v).c_str(), "%x:%x:%x:%x", &a[0], &a[1], &a[2], &a[3]);
        if (n == 4) return fmt("%04x:%02x:%02x.%x", a[0], a[1], a[2], a[3]);
        if (n == 3) return fmt("0000:%02x:%02x.%x", a[0], a[1], a[2]);
    }
    return "";
}

void applyArcconfAd(Json& data, const std::string& text) {
    Json s = data.get("storcli").isObject() ? data.get("storcli") : Json::object();
    s["cli"] = "arcconf";
    // work on copies: adding a key to data would move the objects a reference points into
    Json raid = data.get("raid").isObject() ? data.get("raid") : Json::object();
    std::string block;   // "version", "battery", "backup"…
    for (auto& l : lines(text)) {
        std::string low = lower(l.text);
        if (!l.kv) {
            if (contains(low, "version information")) block = "version";
            else if (contains(low, "battery information") || contains(low, "capacitor information") || contains(low, "zmm information") ||
                     contains(low, "backup unit") || contains(low, "supercap")) block = "backup";
            else if (startsWith(low, "controller information")) block = "";
            continue;
        }
        std::string k = lower(l.key), v = l.value;
        if (k == "controller status") s["status"] = v;
        else if (k == "controller mode") s["personality"] = v;
        else if (k == "controller model") s["model"] = v;
        else if (k == "controller serial number") s["serial"] = v;
        else if (k == "temperature" && block.empty()) { int t = tempOf(v); if (t >= 0) s["temp"] = t; }
        else if (k == "installed memory") s["memory"] = v;
        else if (k == "firmware" && block == "version") s["fw"] = trim(v.substr(0, v.find(' ')));
        else if (k == "bios" && block == "version") s["bios"] = trim(v.substr(0, v.find(' ')));
        else if (block == "backup") {
            Json& cv = raid["cv"];
            if (!cv.isObject()) cv = Json::object();
            if (k == "status" || k == "overall backup unit status") {
                if (contains(lower(v), "not installed") || contains(lower(v), "not present")) continue;
                cv["present"] = true;
                cv["state"] = v;
            } else if (k == "backup unit type" || k == "type") cv["model"] = v;
            else if (contains(k, "temperature")) { int t = tempOf(v); if (t >= 0) cv["temp"] = t; }
            else if (contains(k, "capacity remaining") || contains(k, "charge")) { double p = toNum(v, -1); if (p >= 0 && p <= 100) cv["charge"] = (int)p; }
        }
    }
    if (raid.get("cv").isObject() && !raid.get("cv").get("present").b()) raid.erase("cv");
    data["raid"] = raid;
    data["storcli"] = s;
    if (s.has("temp")) data["temp"] = s.get("temp");
}

void applyArcconfLd(Json& data, const std::string& text) {
    Json& raid = raidOf(data);
    Json vds = Json::array();
    Json* d = nullptr;
    for (auto& l : lines(text)) {
        if (startsWith(l.text, "Logical Device number ") || startsWith(l.text, "Logical device number ")) {
            if (d) { vds.push(*d); delete d; }
            d = new Json(Json::object());
            (*d)["id"] = atoi(l.text.c_str() + 22);
            (*d)["dgvd"] = std::to_string(atoi(l.text.c_str() + 22));
            (*d)["pds"] = Json::array();
            continue;
        }
        if (!d || !l.kv) continue;
        std::string k = lower(l.key), v = l.value;
        Json& o = *d;
        if (k == "logical device name") o["name"] = v;
        else if (k == "raid level") o["type"] = "RAID" + v;
        else if (k == "status of logical device" || k == "status of logical drive") { o["state"] = v; o["stateKey"] = vdKey(v); }
        else if (k == "size") o["size"] = v;
        else if (k == "disk name") o["osDev"] = trim(v.substr(0, v.find(' ')));
        else if (k == "stripe-unit size") o["strip"] = v;
        else if (k == "array") o["dg"] = v;
        else if (startsWith(k, "segment ") || startsWith(k, "device ")) {
            // "Present (953869MB, SATA, HDD, Connector:0, Device:0) WD-WCC4J…" ; "Missing"
            Json p = Json::object();
            p["state"] = trim(v.substr(0, v.find(' ')));
            p["stateKey"] = lower(p.get("state").str()) == "present" ? "online" : "failed";
            size_t a = v.find('('), b = v.find(')');
            if (a != std::string::npos && b != std::string::npos) {
                std::stringstream ss(v.substr(a + 1, b - a - 1));
                std::vector<std::string> f;
                for (std::string x; std::getline(ss, x, ',');) f.push_back(trim(x));
                if (f.size() > 0) p["size"] = f[0];
                if (f.size() > 1) p["intf"] = f[1];
                if (f.size() > 2) p["med"] = f[2];
                std::string slot;
                for (auto& x : f) if (startsWith(x, "Connector:") || startsWith(x, "Device:") || startsWith(x, "Enclosure:") || startsWith(x, "Slot:")) slot += (slot.empty() ? "" : " ") + x;
                p["slot"] = slot;
            }
            o["pds"].push(p);
        }
    }
    if (d) { vds.push(*d); delete d; }
    raid["vds"] = vds;
}

void applyArcconfPd(Json& data, const std::string& text) {
    Json& raid = raidOf(data);
    Json pds = Json::array();
    Json* p = nullptr;
    bool disk = false;
    auto push = [&]() { if (p && disk) pds.push(*p); delete p; p = nullptr; };
    for (auto& l : lines(text)) {
        if (startsWith(l.text, "Device #")) {
            push();
            p = new Json(Json::object());
            (*p)["did"] = atoi(l.text.c_str() + 8);
            disk = false;
            continue;
        }
        if (!p) continue;
        std::string low = lower(l.text);
        if (startsWith(low, "device is a")) { disk = contains(low, "hard drive") || contains(low, "solid state") || contains(low, "ssd"); continue; }
        if (!l.kv) continue;
        std::string k = lower(l.key), v = l.value;
        Json& o = *p;
        if (k == "state") o["state"] = v;
        else if (k == "reported location") o["slot"] = v;
        else if (k == "reported channel,device(t:l)" && !o.has("slot")) o["slot"] = v;
        else if (k == "vendor") o["vendor"] = v;
        else if (k == "model") o["model"] = v;
        else if (k == "firmware") o["fwRev"] = v;
        else if (k == "serial number") o["serial"] = v;
        else if (k == "size" || k == "total size") o["size"] = v;
        else if (k == "transfer speed") { o["speed"] = v; o["intf"] = startsWith(v, "SATA") ? "SATA" : startsWith(v, "SAS") ? "SAS" : ""; }
        else if (k == "ssd") o["med"] = lower(v) == "yes" ? "SSD" : "HDD";
        else if (k == "temperature" || k == "current temperature") o["temp"] = tempOf(v);
        else if (k == "s.m.a.r.t. warnings") o["predFail"] = (long long)toNum(v, 0);
        else if (k == "s.m.a.r.t.") o["smart"] = lower(v) == "yes";
        else if (k == "array") o["dg"] = v;
    }
    push();
    for (size_t i = 0; i < pds.size(); i++) {
        Json& o = pds.at(i);
        std::string st = o.get("state").str();
        o["stateKey"] = pdKey(st, true);
        if (o.get("predFail").i(0) > 0) o["smart"] = true;
    }
    raid["pds"] = pds;
}

// ---------------------------------------------------------------- cli64 (Areca)

int arecaTemperature(const std::string& hw) {
    int cpu = -1;
    for (auto& l : lines(hw)) {
        if (!l.kv) continue;
        std::string k = lower(l.key);
        if (startsWith(k, "controller temp")) { int t = tempOf(l.value); if (t >= 0) return t; }
        if (startsWith(k, "cpu temp")) cpu = tempOf(l.value);
    }
    return cpu;
}

void applyAreca(Json& data, const std::string& sys, const std::string& hw, const std::string& vsf, const std::string& disk) {
    Json s = data.get("storcli").isObject() ? data.get("storcli") : Json::object();
    s["cli"] = "cli64";
    for (auto& l : lines(sys)) {
        if (!l.kv) continue;
        std::string k = lower(l.key);
        if (k == "controller name") s["model"] = l.value;
        else if (k == "firmware version") s["fw"] = trim(l.value.substr(0, l.value.find(' ')));
        else if (k == "boot rom version") s["bios"] = trim(l.value.substr(0, l.value.find(' ')));
        else if (k == "serial number") s["serial"] = l.value;
        else if (k == "system memory") s["memory"] = trim(l.value.substr(0, l.value.find('/')));
    }
    Json raid = data.get("raid").isObject() ? data.get("raid") : Json::object();
    int t = arecaTemperature(hw);
    if (t >= 0) s["temp"] = t;
    for (auto& l : lines(hw)) {
        if (!l.kv || lower(l.key) != "battery status") continue;
        std::string v = lower(l.value);
        if (v.empty() || contains(v, "not installed") || contains(v, "n.a")) continue;
        Json cv = Json::object();
        cv["present"] = true;
        cv["model"] = "BBU";
        cv["bbu"] = true;
        double p = toNum(l.value, -1);
        if (p >= 0 && p <= 100) { cv["charge"] = (int)p; cv["state"] = p >= 50 ? "Optimal" : "Low"; }
        else cv["state"] = l.value;
        raid["cv"] = cv;
    }
    // "  1 ARC-1882-VOL#000 Raid Set # 000  Raid6   8000.0GB 00/00/00   Normal"
    Json vds = Json::array();
    for (auto& l : lines(vsf)) {
        if (l.text.empty() || !isdigit((unsigned char)l.text[0])) continue;
        std::vector<std::string> tok;
        std::stringstream ss(l.text);
        for (std::string x; ss >> x;) tok.push_back(x);
        if (tok.size() < 6) continue;
        size_t lv = 0;
        for (size_t i = 2; i < tok.size(); i++) if (startsWith(lower(tok[i]), "raid") && tok[i].size() > 4 && !startsWith(lower(tok[i + 1 < tok.size() ? i + 1 : i]), "set")) { lv = i; break; }
        if (!lv || lv + 2 >= tok.size()) continue;
        Json d = Json::object();
        d["id"] = atoi(tok[0].c_str());
        d["dgvd"] = tok[0];
        d["name"] = tok[1];
        std::string rs;
        for (size_t i = 2; i < lv; i++) rs += (rs.empty() ? "" : " ") + tok[i];
        d["dg"] = rs;
        d["type"] = tok[lv];
        d["size"] = tok[lv + 1];
        std::string st;
        for (size_t i = lv + 3; i < tok.size(); i++) st += (st.empty() ? "" : " ") + tok[i];
        d["state"] = st;
        d["stateKey"] = vdKey(st);
        d["pds"] = Json::array();
        vds.push(d);
    }
    // "  5  02  SLOT 01 WDC WD40EFRX-68WT0N0   4000.8GB  Raid Set # 000"   (older: "  1  1  WDC …  2000.4GB  Free")
    Json pds = Json::array();
    for (auto& l : lines(disk)) {
        if (l.text.empty() || !isdigit((unsigned char)l.text[0])) continue;
        std::vector<std::string> tok;
        std::stringstream ss(l.text);
        for (std::string x; ss >> x;) tok.push_back(x);
        size_t cap = 0;
        for (size_t i = 1; i < tok.size(); i++) {
            const std::string& x = tok[i];
            if (x.size() > 2 && isdigit((unsigned char)x[0]) && (x.substr(x.size() - 2) == "GB" || x.substr(x.size() - 2) == "TB")) { cap = i; break; }
        }
        if (!cap) continue;
        size_t i = 1;
        std::string slot;
        if (i < cap && tok[i].size() <= 3 && isdigit((unsigned char)tok[i][0])) { slot = "E" + tok[i]; i++; }
        if (i < cap && (startsWith(lower(tok[i]), "slot"))) {
            std::string sl = tok[i];
            if (lower(sl) == "slot" && i + 1 < cap) { sl += " " + tok[i + 1]; i++; }
            slot += (slot.empty() ? "" : " ") + sl;
            i++;
        }
        std::string model;
        for (; i < cap; i++) model += (model.empty() ? "" : " ") + tok[i];
        std::string usage;
        for (size_t j = cap + 1; j < tok.size(); j++) usage += (usage.empty() ? "" : " ") + tok[j];
        if (model == "N.A." || lower(usage) == "n.a.") continue;   // empty slot
        Json p = Json::object();
        p["did"] = atoi(tok[0].c_str());
        p["slot"] = slot.empty() ? tok[0] : slot;
        p["model"] = model;
        p["size"] = tok[cap];
        p["state"] = usage;
        std::string lu = lower(usage);
        bool inSet = startsWith(lu, "raid set");
        p["stateKey"] = inSet ? "online" : pdKey(usage, false);
        if (inSet) {
            p["dg"] = usage;
            for (size_t v = 0; v < vds.size(); v++)
                if (vds.at(v).get("dg").str() == usage) {
                    Json mini = Json::object();
                    mini["slot"] = p.get("slot"); mini["state"] = p.get("state"); mini["stateKey"] = p.get("stateKey"); mini["model"] = model; mini["size"] = tok[cap];
                    vds.at(v)["pds"].push(mini);
                }
        }
        pds.push(p);
    }
    // per-disk temperatures: "HDD #1  Temp.  : 30 (Celsius)"
    for (auto& l : lines(hw)) {
        if (!l.kv || !startsWith(lower(l.key), "hdd #")) continue;
        int n = atoi(l.key.c_str() + 5), tt = tempOf(l.value);
        for (size_t i = 0; i < pds.size(); i++) {
            std::string sl = pds.at(i).get("slot").str();
            size_t d = sl.find_last_of(" #");
            if (d != std::string::npos && atoi(sl.c_str() + d + 1) == n && tt >= 0) pds.at(i)["temp"] = tt;
        }
    }
    raid["vds"] = vds;
    raid["pds"] = pds;
    data["raid"] = raid;
    data["storcli"] = s;
    if (s.has("temp")) data["temp"] = s.get("temp");
}

}  // namespace sta
