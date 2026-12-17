// Firmware page: compares what the cards report with the index of known releases: Broadcom's,
// and the vendors' own lines (Dell PERC, HPE Smart Array, Microchip, Areca) for their cards.
// The index ships with the package (share/firmware-index.json, seeded from Unraid-HBAviewer's
// list); the weekly check may replace it with a newer copy from the project's repository
// (var/firmware-index.json). Detection only: nothing is ever written to a card.
#include "app.h"

namespace sta {

int compareVersions(const std::string& a, const std::string& b) {
    // "16.00.10.00" vs "16.00.12.00", "24.21.0-0159": numeric fields in order
    size_t i = 0, j = 0;
    while (i < a.size() || j < b.size()) {
        while (i < a.size() && !isdigit((unsigned char)a[i])) i++;
        while (j < b.size() && !isdigit((unsigned char)b[j])) j++;
        long x = 0, y = 0;
        bool hx = false, hy = false;
        while (i < a.size() && isdigit((unsigned char)a[i])) { x = x * 10 + (a[i++] - '0'); hx = true; }
        while (j < b.size() && isdigit((unsigned char)b[j])) { y = y * 10 + (b[j++] - '0'); hy = true; }
        if (!hx && !hy) break;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

Json loadFirmwareIndex(const std::string& var) {
    std::string shipped = std::string(kPkgTarget) + "/share/storageadapter/firmware-index.json";
#ifdef STA_DEV
    if (!envStr("STA_SHARE").empty()) shipped = envStr("STA_SHARE") + "/firmware-index.json";
#endif
    Json a = readJsonFile(shipped), b = readJsonFile(var + "/firmware-index.json");
    if (!b.isObject() || compareVersions(b.get("revision").str(), a.get("revision").str()) <= 0) return a;
    return b;
}

Json firmwareStatus(const Json& cards, const Json& index) {
    Json out = Json::array();
    for (auto& c : cards.elems()) {
        const Json* entry = nullptr;
        std::string board = c.get("board").str(), chip = c.get("chip").str();
        // names as the card and its tool give them: "Dell PERC" + "PERC H730P Adapter", "Smart Array P420i"
        std::string names = " " + lower(board + " " + c.get("name").str() + " " + c.get("storcli").get("model").str()) + " ";
        for (auto& m : index.get("models").elems()) {
            const Json& drv = m.get("drivers");
            if (drv.isArray() && drv.size()) {
                bool ok = false;
                for (auto& d : drv.elems()) if (d.str() == c.get("driver").str()) ok = true;
                if (!ok) continue;
            }
            for (auto& n : m.get("boards").elems()) if (!board.empty() && lower(n.str()) == lower(board)) entry = &m;
            if (!entry && !chip.empty() && m.get("chip").str() == chip && m.get("chipMatch").b()) entry = &m;
            if (!entry)
                for (auto& n : m.get("match").elems())
                    if (contains(names, lower(n.str()))) {
                        bool excluded = false;
                        for (auto& x : m.get("exclude").elems()) if (contains(names, lower(x.str()))) excluded = true;
                        if (!excluded) entry = &m;
                    }
            if (entry) break;
        }
        for (const char* comp : {"firmware", "bios"}) {
            Json r = Json::object();
            r["card"] = c.get("id");
            r["cardName"] = c.get("name");
            r["component"] = comp;
            std::string inst = std::string(comp) == "firmware" ? c.get("fw").str() : c.get("bios").str();
            if (std::string(comp) == "bios" && (inst.empty() || c.get("kind").str() == "raid")) continue;   // MegaRAID: the firmware package carries the BIOS
            r["installed"] = inst;
            if (c.get("oem").str().size()) r["oem"] = c.get("oem");
            if (!entry) { r["state"] = "unknown_model"; out.push(r); continue; }
            const Json& e = entry->get(comp);
            std::string latest = e.get("latest").str();
            r["latest"] = latest;
            r["branch"] = entry->get("branch");
            r["frozen"] = entry->get("frozen");
            r["confirmed"] = e.get("confirmed");
            r["url"] = entry->get("url");
            r["vendor"] = entry->get("vendor").str().empty() ? Json("Broadcom") : entry->get("vendor");
            r["notes"] = e.get("notes");
            r["fixesSataResets"] = e.get("fixesSataResets");
            if (latest.empty() || inst.empty()) r["state"] = "unknown";
            // Dell, HPE, Lenovo cards built on a Broadcom chip follow their own firmware: not compared with
            // Broadcom's, only with an entry of their vendor's own line
            else if (!c.get("oem").str().empty() && (entry->get("vendor").str().empty() || entry->get("vendor").str() == "Broadcom")) r["state"] = "oem";
            else {
                int cmp = compareVersions(inst, latest);
                r["state"] = cmp < 0 ? "newer" : "current";
            }
            out.push(r);
        }
    }
    return out;
}

}  // namespace sta
