// Web API: /webman/3rdparty/storageadapter/api.cgi, run by DSM's web server as the package
// account. It never touches an adapter: it reads what the monitor published and leaves
// requests for it. Every call must come from a logged-in DSM administrator (DSM's own
// authenticate.cgi, which also checks the SynoToken against CSRF), as in UPS Insight.
#include "app.h"

#include <algorithm>
#include <array>
#include <fcntl.h>
#include <fstream>
#include <map>
#include <sstream>
#include <sys/stat.h>
#include <time.h>
#include <sys/wait.h>
#include <unistd.h>

namespace sta {

namespace {

// Port error counts per hour. A monitor restart (package upgrade) writes the hour it stopped in,
// and the next monitor writes the rest of that hour again: add the rows of one hour together.
struct PhyHour { long long t, phy; std::string card; std::array<long long, 4> v; };
std::vector<PhyHour> phyHours(const std::string& var, long long from) {
    std::vector<PhyHour> out;
    std::map<std::string, size_t> at;
    std::ifstream f(var + "/history/phy-hours.csv");
    for (std::string l; std::getline(f, l);) {
        if (atoll(l.c_str()) < from) continue;
        std::stringstream ss(l);
        std::vector<std::string> c;
        for (std::string x; std::getline(ss, x, ',');) c.push_back(x);
        if (c.size() < 7) continue;
        std::string key = c[0] + "," + c[1] + "," + c[2];
        auto it = at.find(key);
        if (it == at.end()) {
            at[key] = out.size();
            out.push_back({atoll(c[0].c_str()), atoll(c[2].c_str()), c[1], {0, 0, 0, 0}});
            it = at.find(key);
        }
        for (int i = 0; i < 4; i++) out[it->second].v[(size_t)i] += atoll(c[(size_t)i + 3].c_str());
    }
    return out;
}

std::string urlDecode(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '+') o += ' ';
        else if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
            o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        } else o += s[i];
    }
    return o;
}

std::map<std::string, std::string> parseQuery(const std::string& q) {
    std::map<std::string, std::string> m;
    std::stringstream ss(q);
    for (std::string kv; std::getline(ss, kv, '&');) {
        size_t eq = kv.find('=');
        if (!kv.empty()) m[urlDecode(kv.substr(0, eq))] = eq == std::string::npos ? "" : urlDecode(kv.substr(eq + 1));
    }
    return m;
}

void reply(int status, const Json& body) {
    const char* text = status == 200 ? "OK" : status == 400 ? "Bad Request" : status == 401 ? "Unauthorized" : status == 403 ? "Forbidden"
                     : status == 404 ? "Not Found" : status == 405 ? "Method Not Allowed" : "Error";
    std::string b = body.dump();
    printf("Status: %d %s\r\nContent-Type: application/json; charset=utf-8\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n\r\n", status, text);
    fwrite(b.data(), 1, b.size(), stdout);
    printf("\n");
}

void fail(int status, const std::string& code) {
    Json j = Json::object();
    j["ok"] = false;
    j["error"] = code;
    reply(status, j);
}

std::string dsmUser() {
    const char* auth = "/usr/syno/synoman/webman/modules/authenticate.cgi";
    if (access(auth, X_OK) != 0) auth = "/usr/syno/synoman/webman/authenticate.cgi";
    if (access(auth, X_OK) != 0) return "";
    int fds[2];
    if (pipe(fds) != 0) return "";
    pid_t pid = fork();
    if (pid < 0) { close(fds[0]); close(fds[1]); return ""; }
    if (pid == 0) {
        close(fds[0]);
        dup2(fds[1], 1);
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) { dup2(devnull, 0); dup2(devnull, 2); }
        std::string token = envStr("HTTP_X_SYNO_TOKEN"), q = envStr("QUERY_STRING");
        if (!token.empty() && q.find("SynoToken=") == std::string::npos) {
            bool safe = std::all_of(token.begin(), token.end(), [](char c) { return isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_'; });
            if (safe) setenv("QUERY_STRING", (q.empty() ? "" : q + "&").append("SynoToken=").append(token).c_str(), 1);
        }
        setenv("REQUEST_METHOD", "GET", 1);
        unsetenv("CONTENT_LENGTH");
        execl(auth, auth, (char*)nullptr);
        _exit(127);
    }
    close(fds[1]);
    std::string out;
    char buf[256];
    ssize_t n;
    while ((n = read(fds[0], buf, sizeof buf)) > 0 && out.size() < 1024) out.append(buf, (size_t)n);
    close(fds[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) return "";
    out = trim(out);
    bool clean = !out.empty() && out.size() <= 256 && std::none_of(out.begin(), out.end(), [](char c) { return c == ':' || c == ',' || c == '\n' || c == '/'; });
    return clean ? out : "";
}

bool isAdmin(const std::string& user) {
    std::ifstream f("/etc/group");
    for (std::string line; std::getline(f, line);) {
        if (line.compare(0, 15, "administrators:") != 0) continue;
        std::stringstream ss(line.substr(line.rfind(':') + 1));
        for (std::string m; std::getline(ss, m, ',');) if (m == user) return true;
    }
    return false;
}

std::string readBody() {
    long len = atol(envStr("CONTENT_LENGTH").c_str());
    if (len <= 0 || len > 65536) return "";
    std::string b((size_t)len, '\0');
    size_t got = 0;
    while (got < (size_t)len) {
        ssize_t n = read(0, &b[got], (size_t)len - got);
        if (n <= 0) break;
        got += (size_t)n;
    }
    b.resize(got);
    return b;
}

Json request(const std::string& var, const Json& req, int waitSeconds) {
    Json res = Json::object();
    std::string run = runDir(var);
    if (!monitorAlive(var)) { res["ok"] = false; res["error"] = "service_not_running"; return res; }
    unsigned char rnd[8] = {0};
    int ur = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (ur >= 0) { if (read(ur, rnd, sizeof rnd) < 0) {} close(ur); }
    std::string id;
    for (unsigned char c : rnd) id += fmt("%02x", c);
    id += std::to_string((long)getpid());
    if (!writeFileAtomic(run + "/requests/" + id + ".req", req.dump(), 0644)) { res["ok"] = false; res["error"] = "cannot_queue"; return res; }
    std::string resFile = run + "/responses/" + id + ".res";
    for (int i = 0; i < waitSeconds * 5; i++) {
        usleep(200 * 1000);
        bool ok = false;
        std::string text = readTextFile(resFile, &ok);
        if (ok && !text.empty()) {
            unlink(resFile.c_str());
            bool parsed = false;
            Json j = Json::parse(text, &parsed);
            if (parsed) return j;
        }
    }
    res["ok"] = false;
    res["error"] = "timeout";
    return res;
}

// The systemd unit of the root helper, as DSM installed it.
Json unitInfo() {
    Json u = Json::object();
    std::string f = "/usr/local/lib/systemd/system/" + std::string(kUnitName);
    u["installed"] = exists(f);
    u["enabled"] = exists("/etc/systemd/system/multi-user.target.wants/" + std::string(kUnitName)) ||
                   exists("/usr/local/lib/systemd/system/multi-user.target.wants/" + std::string(kUnitName));
    u["socket"] = exists(helperSocket());
    u["name"] = kUnitName;
#ifdef STA_DEV
    if (envStr("STA_UNIT") == "disabled") { u["installed"] = true; u["enabled"] = false; }   // screenshots of the boot banner
#endif
    return u;
}

}  // namespace

int runCgi() {
    std::string var = kPkgVar, user;
#ifdef STA_DEV
    if (!envStr("STA_VAR").empty()) var = envStr("STA_VAR");
    const bool devNoAuth = envStr("STA_DEV_NOAUTH") == "1";
#else
    const bool devNoAuth = false;
#endif
    setLogFile(var + "/sta.log");
    if (!devNoAuth) {
        user = dsmUser();
        if (user.empty()) { logLine("api", "refused: no DSM session"); fail(401, "not_logged_in"); return 0; }
        if (!isAdmin(user)) { logLine("api", "refused: " + user + " is not an administrator"); fail(403, "admin_required"); return 0; }
    } else user = "dev";

    auto q = parseQuery(envStr("QUERY_STRING"));
    const std::string m = q["m"];
    const bool post = envStr("REQUEST_METHOD") == "POST";
    const std::string run = runDir(var);
    Json out = Json::object();
    out["ok"] = true;

    if (m == "state") {
        out["version"] = STA_PACKAGE_VERSION;
        out["beta"] = STA_BETA != 0;
        out["serviceRunning"] = monitorAlive(var);
        out["now"] = (long long)time(nullptr);
        out["settings"] = loadSettings(var + "/settings.json");
        out["state"] = readJsonFile(run + "/state.json");
        out["unit"] = unitInfo();
        {   // the build installed, "0.1.0-16": the page compares it with its own to spot a copy kept in the browser cache
            std::string infoFile = "/var/packages/" + std::string(kPkg) + "/INFO";
#ifdef STA_DEV
            if (!envStr("STA_INFO").empty()) infoFile = envStr("STA_INFO");
#endif
            std::string info = readTextFile(infoFile);
            size_t at = info.find("\nversion=\"");
            if (at != std::string::npos) {
                at += 10;
                size_t end = info.find('"', at);
                if (end != std::string::npos && end - at < 40) out["package"] = info.substr(at, end - at);
            }
        }
        reply(200, out);
        return 0;
    }
    if (m == "io") {   // raw disk counters, read twice by the page for the bandwidth in use right now
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        out["ms"] = (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
        out["devs"] = blockCounters();
        reply(200, out);
        return 0;
    }
    if (m == "temps") {   // t,card,temp for the last `hours`
        long long hours = std::max(1LL, std::min(24LL * 30, atoll(q["hours"].c_str()) ? atoll(q["hours"].c_str()) : 24));
        long long from = (long long)time(nullptr) - hours * 3600;
        Json rows = Json::array();
        std::ifstream f(var + "/history/temps.csv");
        for (std::string l; std::getline(f, l);) {
            if (atoll(l.c_str()) < from) continue;
            std::stringstream ss(l);
            std::string t, id, v;
            std::getline(ss, t, ','); std::getline(ss, id, ','); std::getline(ss, v, ',');
            Json r = Json::array(); r.push(atoll(t.c_str())); r.push(id); r.push(atoi(v.c_str()));
            rows.push(r);
        }
        out["rows"] = rows;
        reply(200, out);
        return 0;
    }
    if (m == "phyhours") {   // hour,invalid,disparity,lossSync,resetProblem of one port
        long long days = std::max(1LL, std::min(30LL, atoll(q["days"].c_str()) ? atoll(q["days"].c_str()) : 7));
        long long from = (long long)time(nullptr) - days * 86400;
        std::string card = q["card"];
        long long phy = atoll(q["phy"].c_str());
        Json rows = Json::array();
        for (auto& h : phyHours(var, from)) {
            if (h.card != card || h.phy != phy) continue;
            Json r = Json::array();
            r.push(h.t);
            for (long long v : h.v) r.push(v);
            rows.push(r);
        }
        out["rows"] = rows;
        reply(200, out);
        return 0;
    }
    if (m == "alerts") {
        Json a = readJsonFile(var + "/alerts.json");
        out["active"] = a.get("active").isArray() ? a.get("active") : Json::array();
        out["resolved"] = a.get("resolved").isArray() ? a.get("resolved") : Json::array();
        reply(200, out);
        return 0;
    }
    if (m == "events") {
        Json e = readJsonFile(var + "/events.json");
        out["events"] = e.isArray() ? e : Json::array();
        reply(200, out);
        return 0;
    }
    if (m == "diag" && STA_BETA) {
        std::string text = diagnosticBundle(var, user);
        printf("Status: 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
               "Content-Disposition: attachment; filename=\"storageadapter-diagnostic.txt\"\r\n\r\n");
        fwrite(text.data(), 1, text.size(), stdout);
        logLine("api", "diagnostic file downloaded by " + user);
        return 0;
    }
    if (m == "export") {   // history as CSV: card temperatures, port errors per hour, disk temperatures
        std::string what = q["what"];
        const char* file = what == "ports" ? "/history/phy-hours.csv" : what == "disks" ? "/history/disks.csv" : "/history/temps.csv";
        const char* head = what == "ports" ? "time,card,port,invalid_dwords,disparity_errors,loss_of_sync,phy_resets\n"
                         : what == "disks" ? "time,card,slot,temperature_c\n" : "time,card,temperature_c\n";
        if (what != "ports" && what != "disks") what = "temps";
        long long days = std::max(1LL, std::min(365LL, atoll(q["days"].c_str()) ? atoll(q["days"].c_str()) : 30));
        long long from = (long long)time(nullptr) - days * 86400;
        std::string csv = head;
        if (what == "ports") {
            for (auto& h : phyHours(var, from))
                csv += isoLocal((time_t)h.t) + fmt(",%s,%lld,%lld,%lld,%lld,%lld\n", h.card.c_str(), h.phy, h.v[0], h.v[1], h.v[2], h.v[3]);
            file = "/history/none";
        }
        std::ifstream f(var + file);
        for (std::string l; std::getline(f, l);) {
            long long t = atoll(l.c_str());
            if (t < from) continue;
            csv += isoLocal((time_t)t) + l.substr(l.find(',')) + "\n";
        }
        printf("Status: 200 OK\r\nContent-Type: text/csv; charset=utf-8\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
               "Content-Disposition: attachment; filename=\"storageadapter-%s.csv\"\r\n\r\n", what.c_str());
        fwrite(csv.data(), 1, csv.size(), stdout);
        return 0;
    }
    if (m == "log") {
        std::string text = readTextFile(var + "/sta.log.1") + readTextFile(var + "/sta.log");
        if (text.size() > 300 * 1024) text = text.substr(text.size() - 300 * 1024);
        out["log"] = text;
        reply(200, out);
        return 0;
    }
    if (m == "installStatus") {   // straight to the helper: the monitor may be busy with a slow storcli
        Json req = Json::object();
        req["op"] = "install_status";
        reply(200, helperCall(req, 10));
        return 0;
    }

    if (!post) { fail(405, "post_required"); return 0; }
    if (m == "upload") {
        // a vendor archive the administrator downloaded in their browser, sent in chunks of at most
        // 8 MB: m=upload&key=K&offset=N appends, &done=1 closes it. The root helper checks its
        // SHA-256 against the pinned digest before using it.
        const ToolPackage* pkg = findPackage(q["key"]);
        if (!pkg || !contains(pkg->fetch, "upload")) { fail(400, "unknown_package"); return 0; }
        std::string dest = uploadFile(pkg->key), part = dest + ".part";
        mkdir(dest.substr(0, dest.rfind('/')).c_str(), 0755);
        long long offset = atoll(q["offset"].c_str());
        long len = atol(envStr("CONTENT_LENGTH").c_str());
        if (len < 0 || len > 8 * 1024 * 1024) { fail(413, "chunk_too_large"); return 0; }
        long long have = offset == 0 ? 0 : fileSize(part);
        if (offset != have) { fail(409, "bad_offset"); return 0; }
        if (offset + len > 160LL * 1024 * 1024) { unlink(part.c_str()); fail(413, "archive_too_large"); return 0; }
        int fd = open(part.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW | (offset == 0 ? O_TRUNC : O_APPEND), 0644);
        if (fd < 0) { fail(500, "cannot_write"); return 0; }
        char buf[65536];
        long left = len;
        while (left > 0) {
            ssize_t n = read(0, buf, (size_t)std::min(left, (long)sizeof buf));
            if (n <= 0) break;
            if (write(fd, buf, (size_t)n) != n) { close(fd); fail(500, "cannot_write"); return 0; }
            left -= n;
        }
        close(fd);
        if (left > 0) { fail(400, "short_body"); return 0; }
        out["received"] = fileSize(part);
        if (q["done"] == "1") {
            if (pkg->size > 0 && fileSize(part) != pkg->size) {
                unlink(part.c_str());
                out["ok"] = false; out["error"] = "wrong_size"; out["expected"] = pkg->size;
                reply(200, out);
                return 0;
            }
            rename(part.c_str(), dest.c_str());
            logLine("api", std::string("archive ") + pkg->file + " uploaded by " + user + " (" + std::to_string(fileSize(dest)) + " bytes)");
        }
        reply(200, out);
        return 0;
    }
    Json body;
    {
        std::string raw = readBody();
        bool parsed = false;
        body = raw.empty() ? Json::object() : Json::parse(raw, &parsed);
        if (!raw.empty() && !parsed) { fail(400, "bad_json"); return 0; }
    }
    if (m == "clientlog") { logLine("ui", body.get("message").str().substr(0, 2000)); reply(200, out); return 0; }
    logLine("api", "call " + m + " by " + user);
    Json req = Json::object();
    if (m == "settings") {
        Json clean = sanitizeSettings(body);
        Json old = loadSettings(var + "/settings.json");
        clean["storcli"]["accepted"] = old.get("storcli").get("accepted");   // only m=install records the licence acceptance
        clean["storcli"]["acceptedBy"] = old.get("storcli").get("acceptedBy");
        if (!writeFileAtomic(var + "/settings.json", clean.dump(2) + "\n", 0644)) { fail(500, "cannot_save"); return 0; }
        req["cmd"] = "reload";
        Json res = request(var, req, 20);
        out["settings"] = clean;
        out["applied"] = res.get("ok").b();
        reply(200, out);
        return 0;
    }
    if (m == "ack") { req["cmd"] = "ack"; req["id"] = body.get("id").str().substr(0, 200); reply(200, request(var, req, 20)); return 0; }
    if (m == "resetCounters") { req["cmd"] = "resetCounters"; req["card"] = body.get("card").str().substr(0, 64); reply(200, request(var, req, 20)); return 0; }
    if (m == "watch") { req["cmd"] = "watch"; req["card"] = body.get("card").str().substr(0, 64); req["phy"] = body.get("phy").i(); reply(200, request(var, req, 20)); return 0; }
    if (m == "action") {   // locate LED on/off, silence a RAID alarm: the only writes to a card
        std::string act = body.get("act").str();
        if (act != "locate_on" && act != "locate_off" && act != "silence") { fail(400, "action_not_allowed"); return 0; }
        req["cmd"] = "action"; req["act"] = act; req["user"] = user.empty() ? "admin" : user;
        req["card"] = body.get("card").str().substr(0, 64);
        req["slot"] = body.get("slot").str().substr(0, 32);
        req["dev"] = body.get("dev").str().substr(0, 32);
        reply(200, request(var, req, 90));
        return 0;
    }
    if (m == "refresh") { req["cmd"] = "refresh"; reply(200, request(var, req, 20)); return 0; }
    if (m == "firmwareCheck") { req["cmd"] = "firmwareCheck"; reply(200, request(var, req, 60)); return 0; }
    if (m == "testNotify") { req["cmd"] = "testNotify"; reply(200, request(var, req, 20)); return 0; }
    if (m == "install") {
        if (!body.get("accept").b()) { fail(400, "licence_not_accepted"); return 0; }
        std::string key = body.get("key").str(), source = body.get("source").str().empty() ? "download" : body.get("source").str();
        const ToolPackage* pkg = findPackage(key);
        if (!pkg) { fail(400, "unknown_package"); return 0; }
        if ((source != "download" && source != "upload") || !contains(pkg->fetch, source)) { fail(400, "bad_source"); return 0; }
        if (source == "upload" && !exists(uploadFile(key))) { fail(400, "no_upload"); return 0; }
        const VendorTool* tool = findTool(pkg->tool);
        Json s = loadSettings(var + "/settings.json");
        if (std::string(pkg->tool) == "storcli") {
            s["storcli"]["accepted"] = isoLocal(time(nullptr));
            s["storcli"]["acceptedBy"] = user;
            writeFileAtomic(var + "/settings.json", s.dump(2) + "\n", 0644);
        }
        logLine("api", std::string(pkg->tool) + " " + key + ": " + tool->vendor + " licence accepted by " + user + ", installation under the administrator's responsibility");
        req["op"] = "install"; req["key"] = key; req["accept"] = true; req["user"] = user; req["source"] = source;
        Json res = helperCall(req, 30);
        logLine("api", std::string(pkg->tool) + " install " + key + " (" + source + ") handed to the root helper: " + res.dump());
        reply(200, res);
        return 0;
    }
    if (m == "remove") {
        std::string tool = body.get("tool").str().empty() ? "storcli" : body.get("tool").str();
        if (!findTool(tool)) { fail(400, "unknown_tool"); return 0; }
        req["op"] = "remove"; req["user"] = user; req["tool"] = tool;
        Json res = helperCall(req, 30);
        logLine("api", tool + " removal by " + user + ": " + res.dump());
        Json r2 = Json::object(); r2["cmd"] = "refresh"; request(var, r2, 2);   // the monitor notices on its next ping anyway
        reply(200, res);
        return 0;
    }
    fail(404, "unknown_method");
    return 0;
}

}  // namespace sta
