// settings.json: alert rules and thresholds (Réglages › Règles d'alerte), polling, storcli.
// Defaults: chip temperatures from check_lsi_raid (warning 80/85 °C, critical 90/95 °C; the
// SAS3008/SAS3108 are specified up to 115 °C), link-error rates from Unraid-HBAviewer.
#include <set>
#include "app.h"

namespace sta {

namespace {

const char* kRules[] = {"card_missing", "vd_degraded", "pd_failed", "ctl_reset", "link_errors", "sync_errors",
                        "pcie_reduced", "cache_protection", "mem_errors", "temperature", "pcie_errors", "pcie_corrected",
                        "foreign_config", "spare_used", "ctl_event", "ctl_status", "pd_health", "pd_temp", "enclosure", nullptr};

Json pair(int w, int c) { Json j = Json::object(); j["warn"] = w; j["crit"] = c; return j; }

double clampN(const Json& v, double def, double lo, double hi) {
    if (!v.isNumber()) return def;
    double x = v.num();
    return x < lo ? lo : x > hi ? hi : x;
}

}  // namespace

Json defaultSettings() {
    Json s = Json::object();
    Json t = Json::object();
    t["hba"] = pair(80, 90);
    t["raid"] = pair(85, 95);
    t["cards"] = Json::object();
    s["temps"] = t;
    s["hysteresis"] = 5;
    Json n = Json::object();
    n["desktop"] = true; n["email"] = true; n["mobile"] = true;
    s["notify"] = n;
    Json c = Json::object();
    c["repeat"] = true; c["repeatMin"] = 30; c["shutdown"] = false;
    s["critical"] = c;
    Json r = Json::object();
    for (int i = 0; kRules[i]; i++) r[kRules[i]] = true;
    s["rules"] = r;
    s["link"] = pair(50, 500);
    s["sync"] = pair(1, 10);
    // disks behind a RAID card: drive makers specify 60 °C (3.5" NAS disks) as the limit
    s["disks"] = pair(55, 60);
    Json ac = Json::object();
    ac["locateMin"] = 30;   // a locate LED switched on from the interface goes off by itself
    s["actions"] = ac;
    Json f = Json::object();
    f["weekly"] = true; f["notify"] = true;
    f["indexUrl"] = "https://raw.githubusercontent.com/shadowmedicis/storageadapter-dsm/main/share/firmware-index.json";
    s["firmware"] = f;
    Json iv = Json::object();
    iv["links"] = 30; iv["temps"] = 300; iv["tempsAlert"] = 60; iv["raid"] = 3600;
    s["intervals"] = iv;
    Json sc = Json::object();
    sc["prefer"] = "";
    s["storcli"] = sc;
    s["cacheFallback"] = "wt";
    Json h = Json::object();
    h["days"] = 30; h["debug"] = true;
    s["history"] = h;
    return s;
}

Json sanitizeSettings(const Json& in) {
    Json d = defaultSettings(), s = defaultSettings();
    const Json& t = in.get("temps");
    for (const char* k : {"hba", "raid"}) {
        double w = clampN(t.get(k).get("warn"), d.get("temps").get(k).get("warn").num(), 30, 120);
        double c = clampN(t.get(k).get("crit"), d.get("temps").get(k).get("crit").num(), 35, 125);
        if (c <= w) c = w + 5;
        s["temps"][k] = pair((int)w, (int)c);
    }
    Json cards = Json::object();
    for (auto& kv : t.get("cards").items()) {
        if (kv.first.size() > 64 || !kv.second.isObject()) continue;
        double w = clampN(kv.second.get("warn"), 80, 30, 120), c = clampN(kv.second.get("crit"), 90, 35, 125);
        if (c <= w) c = w + 5;
        cards[kv.first] = pair((int)w, (int)c);
    }
    s["temps"]["cards"] = cards;
    s["hysteresis"] = (int)clampN(in.get("hysteresis"), 5, 1, 20);
    for (const char* k : {"desktop", "email", "mobile"}) if (in.get("notify").get(k).isBool()) s["notify"][k] = in.get("notify").get(k).b();
    if (in.get("critical").get("repeat").isBool()) s["critical"]["repeat"] = in.get("critical").get("repeat").b();
    s["critical"]["repeatMin"] = (int)clampN(in.get("critical").get("repeatMin"), 30, 5, 240);
    s["critical"]["shutdown"] = false;   // read-only beta: never shuts the NAS down
    for (int i = 0; kRules[i]; i++) if (in.get("rules").get(kRules[i]).isBool()) s["rules"][kRules[i]] = in.get("rules").get(kRules[i]).b();
    for (const char* k : {"link", "sync"}) {
        double w = clampN(in.get(k).get("warn"), d.get(k).get("warn").num(), 1, 100000);
        double c = clampN(in.get(k).get("crit"), d.get(k).get("crit").num(), 1, 1000000);
        if (c < w) c = w;
        s[k] = pair((int)w, (int)c);
    }
    {
        double w = clampN(in.get("disks").get("warn"), 55, 30, 80), c = clampN(in.get("disks").get("crit"), 60, 35, 90);
        if (c <= w) c = w + 1;
        s["disks"] = pair((int)w, (int)c);
    }
    s["actions"]["locateMin"] = (int)clampN(in.get("actions").get("locateMin"), 30, 1, 240);
    for (const char* k : {"weekly", "notify"}) if (in.get("firmware").get(k).isBool()) s["firmware"][k] = in.get("firmware").get(k).b();
    std::string url = in.get("firmware").get("indexUrl").str();
    if (startsWith(url, "https://") && url.size() < 400 && url.find_first_of(" \"'\\") == std::string::npos) s["firmware"]["indexUrl"] = url;
    s["intervals"]["links"] = (int)clampN(in.get("intervals").get("links"), 30, 10, 600);
    s["intervals"]["temps"] = (int)clampN(in.get("intervals").get("temps"), 300, 60, 3600);
    s["intervals"]["tempsAlert"] = (int)clampN(in.get("intervals").get("tempsAlert"), 60, 30, 600);
    s["intervals"]["raid"] = (int)clampN(in.get("intervals").get("raid"), 3600, 300, 86400);
    std::string pref = in.get("storcli").get("prefer").str();
    if (pref.size() < 200) s["storcli"]["prefer"] = pref;   // the helper only uses it if it is one of its own candidates
    for (const char* k : {"accepted", "acceptedBy"}) {
        std::string v = in.get("storcli").get(k).str();
        if (!v.empty() && v.size() < 80) s["storcli"][k] = v;
    }
    std::string cf = in.get("cacheFallback").str();
    if (cf == "wt" || cf == "keep") s["cacheFallback"] = cf;
    s["history"]["days"] = (int)clampN(in.get("history").get("days"), 30, 1, 365);
    if (in.get("history").get("debug").isBool()) s["history"]["debug"] = in.get("history").get("debug").b();
    // what each connector's cable feeds, chosen by the user (no card reports it): "<card id>|<connector>" -> kind
    Json cables = Json::object();
    static const std::set<std::string> kinds = {"bp8087", "bp8643", "bp8654", "bp8611", "fanout", "jbod"};
    if (in.get("cables").isObject())
        for (auto& kv : in.get("cables").items()) {
            if (cables.size() >= 64) break;
            if (kv.first.empty() || kv.first.size() > 100 || kv.first.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:._|-") != std::string::npos) continue;
            if (kinds.count(kv.second.str())) cables[kv.first] = kv.second.str();
        }
    s["cables"] = cables;
    return s;
}

Json loadSettings(const std::string& file) {
    Json f = readJsonFile(file);
    return f.isObject() ? sanitizeSettings(f) : defaultSettings();
}

}  // namespace sta
