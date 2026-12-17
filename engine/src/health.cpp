// Disk health and enclosures:
//  - smartctl's text output (DSM's smartmontools), for disks behind a RAID card that DSM cannot
//    see: ATA attribute table or the SAS health page, reduced to the values that predict a failure;
//  - storcli's enclosure data (/cN/eall show all): backplane or disk shelf sensors through SES;
//  - the kernel's enclosure class (/sys/class/enclosure, ses driver): one folder per bay with its
//    status, fault and locate LEDs, and the disk in it. Works without any vendor tool.
#include "app.h"

#include <cstdlib>
#include <functional>
#include <map>
#include <sstream>

namespace sta {

namespace {

std::string after(const std::string& line, const std::string& label) {
    size_t p = line.find(label);
    return p == std::string::npos ? std::string() : trim(line.substr(p + label.size()));
}

long long firstInt(const std::string& s) {
    size_t i = 0;
    while (i < s.size() && !isdigit((unsigned char)s[i])) i++;
    return i < s.size() ? atoll(s.c_str() + i) : -1;
}

std::string sv(const Json& v) {
    if (v.isString()) return trim(v.str());
    if (v.isNumber()) { double d = v.num(); return d == (long long)d ? std::to_string((long long)d) : fmt("%g", d); }
    return "";
}

const Json* field(const Json& row, std::initializer_list<const char*> names) {
    if (!row.isObject()) return nullptr;
    for (const char* n : names)
        for (auto& kv : row.items()) if (startsWith(lower(kv.first), n)) return &kv.second;
    return nullptr;
}

}  // namespace

// smartctl -i -H -A: {health, model, serial, sas, realloc, pending, uncorrectable, crc, hours, temp, failing}
Json parseSmartctl(const std::string& text) {
    Json r = Json::object();
    std::istringstream in(text);
    bool table = false;
    Json failing = Json::array();
    for (std::string l; std::getline(in, l);) {
        std::string t = trim(l);
        if (t.empty()) { table = false; continue; }
        std::string v;
        if (!(v = after(t, "SMART overall-health self-assessment test result:")).empty()) r["health"] = v;
        else if (!(v = after(t, "SMART Health Status:")).empty()) { r["health"] = v; r["sas"] = true; }
        else if (startsWith(t, "Device Model:") || startsWith(t, "Product:")) r["model"] = trim(t.substr(t.find(':') + 1));
        else if (startsWith(lower(t), "serial number:")) r["serial"] = trim(t.substr(t.find(':') + 1));
        else if (startsWith(t, "Current Drive Temperature:")) r["temp"] = firstInt(t.substr(26));
        else if (startsWith(t, "Elements in grown defect list:")) r["realloc"] = firstInt(t.substr(30));
        else if (startsWith(t, "Non-medium error count:")) r["nonMedium"] = firstInt(t.substr(23));
        else if (startsWith(t, "Accumulated power on time")) { size_t c = t.rfind(' '); r["hours"] = firstInt(t.substr(c == std::string::npos ? 0 : c)); }
        else if (startsWith(t, "ID# ATTRIBUTE_NAME")) { table = true; continue; }
        if (!table) continue;
        // ID# ATTRIBUTE_NAME FLAG VALUE WORST THRESH TYPE UPDATED WHEN_FAILED RAW_VALUE
        std::istringstream ls(t);
        std::string id, name, flag, value, worst, thresh, type, updated, whenFailed, raw;
        if (!(ls >> id >> name >> flag >> value >> worst >> thresh >> type >> updated >> whenFailed)) continue;
        std::getline(ls, raw);
        long long n = firstInt(raw);
        int a = atoi(id.c_str());
        if (a == 5) r["realloc"] = n;
        else if (a == 9) r["hours"] = n;
        else if (a == 194 || (a == 190 && !r.has("temp"))) { if (n > 0 && n < 120) r["temp"] = n; }
        else if (a == 197) r["pending"] = n;
        else if (a == 198) r["uncorrectable"] = n;
        else if (a == 199) r["crc"] = n;
        if (whenFailed == "FAILING_NOW") failing.push(name);
    }
    if (failing.size()) r["failing"] = failing;
    if (r.has("health")) {
        std::string h = lower(r.get("health").str());
        r["ok"] = h == "passed" || h == "ok";
    }
    return r;
}

// storcli /cN/eall show all: enclosures and, when the enclosure has an SES processor (expander
// backplane, disk shelf), its fans, power supplies and temperature sensors. Key names vary
// between releases: rows are recognised by their columns.
Json storcliEnclosures(const Json& resp) {
    std::map<long long, Json> encl;
    auto get = [&](long long eid) -> Json& {
        Json& e = encl[eid];
        if (!e.isObject()) {
            e = Json::object();
            e["eid"] = eid;
            e["temps"] = Json::array(); e["fanList"] = Json::array(); e["psus"] = Json::array();
        }
        return e;
    };
    std::function<void(const Json&, long long, const std::string&)> walk = [&](const Json& v, long long eid, const std::string& name) {
        if (v.isObject()) {
            for (auto& kv : v.items()) {
                long long e = eid;
                size_t p = kv.first.find("/e");
                if (startsWith(kv.first, "Enclosure /c") && p != std::string::npos) e = atoll(kv.first.c_str() + p + 2);
                walk(kv.second, e, lower(kv.first));
            }
            return;
        }
        if (!v.isArray()) return;
        for (auto& row : v.elems()) {
            if (!row.isObject()) { walk(row, eid, name); continue; }
            if (row.has("EID") && (row.has("ProdID") || row.has("Slots"))) {   // the enclosure list
                Json& e = get(row.get("EID").i(eid));
                e["state"] = sv(row.get("State"));
                e["slots"] = row.get("Slots").i(0);
                e["pds"] = row.get("PD").i(0);
                e["ps"] = row.get("PS").i(0);
                e["fans"] = row.get("Fans").i(0);
                e["tss"] = row.get("TSs").i(0);
                e["alarms"] = row.get("Alms").i(0);
                e["prodId"] = sv(row.get("ProdID"));
                e["vendor"] = sv(row.get("VendorSpecific"));
                std::string pid = lower(e.get("prodId").str());
                e["virtual"] = contains(pid, "sgpio") || contains(pid, "virtual");
                continue;
            }
            if (eid < 0) continue;
            const Json* st = field(row, {"status", "state"});
            if (!st) continue;
            Json s = Json::object();
            s["status"] = sv(*st);
            if (contains(name, "temperature")) {
                const Json* t = field(row, {"temp"});
                double d = t ? toNum(sv(*t), -1000) : -1000;
                if (d > -50 && d < 200) s["temp"] = (long long)d;
                get(eid)["temps"].push(s);
            } else if (contains(name, "fan")) {
                const Json* sp = field(row, {"speed", "rpm"});
                if (sp) s["speed"] = sv(*sp);
                get(eid)["fanList"].push(s);
            } else if (contains(name, "power suppl")) {
                get(eid)["psus"].push(s);
            }
        }
    };
    walk(resp, -1, "");
    Json out = Json::array();
    for (auto& kv : encl) out.push(kv.second);
    return out;
}

// /sys/class/enclosure/<scsi id>/<component>/{status,fault,locate,type,slot} and the disk behind
// component/device. "path" is the enclosure's device path, which holds the card's PCI address.
Json scanEnclosures() {
    Json out = Json::array();
    std::string base = sysRoot() + "/sys/class/enclosure";
    for (auto& name : listDir(base)) {
        std::string d = base + "/" + name;
        Json e = Json::object();
        e["name"] = name;
        e["path"] = realPath(d);
        e["id"] = readSmall(d + "/id");
        Json slots = Json::array();
        for (auto& c : listDir(d)) {
            std::string cd = d + "/" + c;
            if (!exists(cd + "/status")) continue;
            Json s = Json::object();
            s["comp"] = c;
            s["status"] = readSmall(cd + "/status");
            s["fault"] = readSmall(cd + "/fault") == "1";
            s["locate"] = readSmall(cd + "/locate") == "1";
            s["type"] = readSmall(cd + "/type");
            std::string sl = readSmall(cd + "/slot");
            s["slot"] = sl.empty() ? (long long)slots.size() : atoll(sl.c_str());
            if (exists(cd + "/device")) {
                auto blk = listDir(cd + "/device/block");
                if (!blk.empty()) s["dev"] = blk[0];
            }
            slots.push(s);
        }
        e["slots"] = slots;
        out.push(e);
    }
    return out;
}

}  // namespace sta
