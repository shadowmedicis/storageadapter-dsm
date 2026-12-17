// `sta dump` (SSH) and the diagnostic file (beta): everything that helps to understand a report.
// Serial numbers are masked to their last 4 characters; no file read here holds a password.
#include "app.h"

#include <algorithm>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace sta {

namespace {

std::string pathInfo(const std::string& p) {
    struct stat st;
    if (lstat(p.c_str(), &st) != 0) return p + ": missing\n";
    std::string kind = S_ISDIR(st.st_mode) ? "dir" : S_ISLNK(st.st_mode) ? "link" : S_ISSOCK(st.st_mode) ? "socket" : "file";
    std::string r = fmt("%s: %s %04o uid %u gid %u size %lld", p.c_str(), kind.c_str(), (unsigned)(st.st_mode & 07777), st.st_uid, st.st_gid, (long long)st.st_size);
    if (S_ISLNK(st.st_mode)) r += " -> " + realPath(p);
    return r + "\n";
}

// kernel command line without what identifies the NAS: serial number and MAC addresses
std::string maskCmdline(const std::string& cmd) {
    std::stringstream ss(cmd);
    std::string out;
    for (std::string w; ss >> w;) {
        size_t eq = w.find('=');
        std::string k = eq == std::string::npos ? "" : w.substr(0, eq);
        if (k == "sn" || startsWith(k, "mac") || k == "vid" || k == "pid") w = k + "=***";
        out += (out.empty() ? "" : " ") + w;
    }
    return out;
}

std::string attrs(const std::string& dir, const std::vector<std::string>& names) {
    std::string r;
    for (auto& n : names) {
        std::string v = readSmall(dir + "/" + n);
        if (n == "board_tracer" && v.size() > 4) v = "***" + v.substr(v.size() - 4);   // the card's serial number
        if (!v.empty()) r += "    " + n + " = " + v + "\n";
    }
    return r;
}

// What the kernel shows, raw: storage controllers on the PCI bus, SCSI hosts, SAS phys, disks.
std::string sysfsReport() {
    const std::string R = sysRoot();
    std::string r;
    r += "--- PCI storage controllers (class 01xx)\n";
    for (auto& d : listDir(R + "/sys/bus/pci/devices")) {
        std::string b = R + "/sys/bus/pci/devices/" + d;
        std::string cls = readSmall(b + "/class");
        if (!startsWith(cls, "0x01")) continue;
        unsigned dev = (unsigned)strtoul(readSmall(b + "/device").c_str(), nullptr, 16);
        std::string drv = realPath(b + "/driver");
        r += d + " class " + cls + " " + readSmall(b + "/vendor") + ":" + readSmall(b + "/device") + " sub " + readSmall(b + "/subsystem_vendor") + ":" +
             readSmall(b + "/subsystem_device") + " chip " + chipName(dev) + " driver " + (drv.empty() ? "-" : drv.substr(drv.rfind('/') + 1)) + "\n";
        r += attrs(b, {"current_link_speed", "current_link_width", "max_link_speed", "max_link_width", "numa_node", "irq"});
    }
    r += "--- SCSI hosts\n";
    for (auto& h : listDir(R + "/sys/class/scsi_host")) {
        std::string b = R + "/sys/class/scsi_host/" + h;
        r += h + " -> " + realPath(b) + "\n";
        r += attrs(b, {"proc_name", "board_name", "board_assembly", "board_tracer", "version_fw", "version_bios", "version_mpi", "version_product",
                       "version_nvdata_persistent", "version_nvdata_default", "ioc_reset_count", "host_sas_address", "fw_queue_depth",
                       "fw_crash_buffer_size", "fw_crash_state", "ldio_outstanding", "fw_cmds_outstanding", "raid_map_id", "unique_id", "state"});
    }
    r += "--- enclosures (/sys/class/enclosure, ses driver)\n";
    {
        Json enc = scanEnclosures();
        r += enc.size() ? enc.dump(1) + "\n" : std::string("(none: no SES backplane, or the ses module is not loaded)\n");
    }
    r += "--- SAS phys (/sys/class/sas_phy)\n";
    for (auto& p : listDir(R + "/sys/class/sas_phy")) {
        std::string b = R + "/sys/class/sas_phy/" + p;
        r += fmt("%-12s rate %-10s max %-10s invalid %s disparity %s lossSync %s resetProblem %s sas %s\n", p.c_str(), readSmall(b + "/negotiated_linkrate").c_str(),
                 readSmall(b + "/maximum_linkrate").c_str(), readSmall(b + "/invalid_dword_count").c_str(), readSmall(b + "/running_disparity_error_count").c_str(),
                 readSmall(b + "/loss_of_dword_sync_count").c_str(), readSmall(b + "/phy_reset_problem_count").c_str(), readSmall(b + "/sas_address").c_str());
    }
    for (const char* cls : {"sas_port", "sas_end_device", "sas_expander", "enclosure"}) {
        auto l = listDir(R + "/sys/class/" + cls);
        if (l.empty()) continue;
        r += std::string("--- /sys/class/") + cls + ":";
        for (auto& x : l) r += " " + x;
        r += "\n";
    }
    r += "--- disks\n";
    for (auto& b : listDir(R + "/sys/block")) {
        if (!startsWith(b, "sd") && !startsWith(b, "sata") && !startsWith(b, "sas")) continue;
        std::string d = R + "/sys/block/" + b;
        r += b + " -> " + realPath(d) + "\n    " + trim(readSmall(d + "/device/vendor")) + " " + trim(readSmall(d + "/device/model")) + " rev " +
             trim(readSmall(d + "/device/rev")) + " size " + readSmall(d + "/size") + " sectors\n";
    }
    // DSM's own disk naming (slot of each disk), to learn how DSM maps the HBA's disks
    for (const char* p : {"/run/synostorage/disks", "/var/run/synostorage/disks"}) {
        auto l = listDir(R + p);
        if (l.empty()) continue;
        r += std::string("--- ") + p + "\n";
        for (auto& d : l) {
            std::string b = R + p + "/" + d;
            r += d + ":";
            for (auto& f : listDir(b)) { std::string v = readSmall(b + "/" + f); if (v.size() < 60 && f.find("serial") == std::string::npos) r += " " + f + "=" + v; }
            r += "\n";
        }
        break;
    }
    return r;
}

std::string keyLines(const std::string& file, const char* prefix) {
    std::string res;
    std::stringstream ss(readTextFile(file));
    for (std::string l; std::getline(ss, l);) if (!prefix || startsWith(l, prefix)) res += l + "\n";
    return res;
}

std::string tail(const std::string& text, size_t max) {
    return text.size() > max ? "[… " + std::to_string(text.size() - max) + " bytes cut]\n" + text.substr(text.size() - max) : text;
}

}  // namespace

int runDump() {
    printf("Storage Adapter %s — adapter dump, %s, uid %ld\n\n", STA_PACKAGE_VERSION, isoLocal(time(nullptr)).c_str(), (long)geteuid());
    printf("%s\n", sysfsReport().c_str());
    printf("--- adapters as Storage Adapter sees them\n%s\n", scanAdapters().dump(1).c_str());
    printf("--- vendor tools\n");
    std::string bin;
    for (auto& t : vendorTools()) {
        for (auto& c : toolCandidates(t.id)) {
            if (!exists(c)) continue;
            std::string why = toolUntrusted(c);
            printf("%s (%s): %s\n", c.c_str(), t.id, why.empty() ? "trusted" : why.c_str());
            if ((std::string(t.id) == "storcli" || std::string(t.id) == "perccli") && bin.empty() && why.empty()) bin = c;
        }
    }
    if (geteuid() == 0) {   // the other vendors' tools: the queries the monitor runs
        for (const char* id : {"ssacli", "arcconf", "cli64"}) {
            std::string b = pickTool(id, "");
            if (b.empty()) continue;
            std::vector<std::vector<std::string>> qs;
            if (std::string(id) == "ssacli") qs = {{"ctrl", "all", "show", "detail"}, {"ctrl", "all", "show", "config", "detail"}};
            else if (std::string(id) == "arcconf") qs = {{"LIST"}, {"GETCONFIG", "1", "AD"}, {"GETCONFIG", "1", "LD"}, {"GETCONFIG", "1", "PD"}};
            else qs = {{"curctrl=1", "sys", "info"}, {"curctrl=1", "hw", "info"}, {"curctrl=1", "vsf", "info"}, {"curctrl=1", "disk", "info"}};
            for (auto& q : qs) {
                std::vector<std::string> argv = {b};
                std::string label;
                for (auto& x : q) { argv.push_back(x); label += x + " "; }
                int code = 0;
                printf("\n== %s %s\n%s\n", id, label.c_str(), maskSerials(capture(argv, 90, &code, "/tmp")).c_str());
            }
        }
    }
    if (bin.empty()) printf("no usable storcli\n");
    else if (geteuid() != 0) printf("run as root (sudo) to include storcli's output\n");
    else {
        int code = 0;
        std::string list = capture({bin, "show", "J", "nolog"}, 90, &code, "/tmp");
        printf("\n== storcli show J\n%s\n", maskSerials(list).c_str());
        Json l = storcliResponse(list);
        long long n = l.get("Number of Controllers").i(0);
        for (long long c = 0; c < n && c < 16; c++)
            for (std::vector<std::string> q : {std::vector<std::string>{"show", "all"}, {"show", "temperature"}, {"/vall", "show", "all"},
                                               {"/eall/sall", "show", "all"}, {"/cv", "show", "all"}, {"show", "patrolread"}, {"show", "cc"}}) {
                std::vector<std::string> argv = {bin};
                std::string first = "/c" + std::to_string(c);
                if (q[0][0] == '/') { first += q[0]; q.erase(q.begin()); }
                argv.push_back(first);
                for (auto& x : q) argv.push_back(x);
                argv.push_back("J");
                argv.push_back("nolog");
                std::string label;
                for (size_t i = 1; i < argv.size(); i++) label += argv[i] + " ";
                printf("\n== storcli %s\n%s\n", label.c_str(), maskSerials(capture(argv, 90, &code, "/tmp")).c_str());
            }
    }
    return 0;
}

std::string diagnosticBundle(const std::string& var, const std::string& user) {
    std::string out;
    auto section = [&](const std::string& title, const std::string& body) {
        out += "\n===== " + title + "\n" + (body.empty() ? std::string("(empty)\n") : body);
        if (out.back() != '\n') out += "\n";
    };
    const std::string run = runDir(var);
    out += "Storage Adapter diagnostic file\n";
    out += "generated " + isoLocal(time(nullptr)) + " for " + user + ", package " STA_PACKAGE_VERSION + ", monitor " + (monitorAlive(var) ? "running" : "NOT running") + "\n";
    section("DSM version (/etc.defaults/VERSION)", keyLines("/etc.defaults/VERSION", nullptr));
    std::string model;
    for (const char* k : {"upnpmodelname", "unique", "synobios", "maxdisks", "supportraid", "support_sas"}) model += keyLines("/etc.defaults/synoinfo.conf", k);
    section("NAS model (synoinfo.conf)", model);
    section("kernel", readSmall("/proc/version") + "\n" + "cmdline: " + maskCmdline(readSmall("/proc/cmdline")) + "\n");
    std::string mods;
    {
        std::stringstream ss(readTextFile("/proc/modules"));
        for (std::string l; std::getline(ss, l);) if (contains(l, "sas") || contains(l, "megaraid") || contains(l, "mpi3") || contains(l, "scsi")) mods += l + "\n";
    }
    section("storage kernel modules", mods);
    section("kernel and sysfs", sysfsReport());
    section("adapters as Storage Adapter sees them (sysfs scan only: a PCIe link read by the root helper appears in state.json)", scanAdapters().dump(1));
    // root helper and systemd unit
    std::string h;
    for (const std::string& p : std::vector<std::string>{"/usr/local/lib/systemd/system/" + std::string(kUnitName), "/etc/systemd/system/multi-user.target.wants/" + std::string(kUnitName),
                                 std::string("/var/packages/") + kPkg + "/conf/systemd/" + kUnitName, std::string(kHelperDir), helperSocket(), std::string(kRootDir),
                                 std::string(kStorcliDir), std::string(kPkgTarget) + "/bin/sta", std::string("/dev/kmsg"), std::string("/usr/bin/curl"), std::string("/usr/syno/bin/synodsmnotify")})
        h += pathInfo(p);
    for (const char* sc : {"/bin/systemctl", "/usr/bin/systemctl"}) {
        if (access(sc, X_OK) != 0) continue;
        h += "--- systemctl show\n" + capture({sc, "show", "--no-pager", "-p", "Id,LoadState,ActiveState,SubState,UnitFileState,Result,ExecMainStatus,ExecMainStartTimestamp,FragmentPath,NRestarts", kUnitName});
        h += "--- systemctl status\n" + capture({sc, "status", "--no-pager", "-n", "20", kUnitName});
        h += "--- systemctl --version\n" + capture({sc, "--version"}).substr(0, 200);
        break;
    }
    std::string unit = readTextFile("/usr/local/lib/systemd/system/" + std::string(kUnitName));
    size_t k = unit.find("# sta-sha256: ");
    h += "unit fingerprint: " + (k == std::string::npos ? std::string("missing") : unit.substr(k + 14, 64)) + "\n";
    h += "package program sha256: " + sha256File(std::string(kPkgTarget) + "/bin/sta") + "\n";
    Json ping = Json::object();
    ping["op"] = "ping";
    h += "--- helper ping\n" + helperCall(ping, 10).dump(1) + "\n";
    h += "--- helper.log\n" + tail(readTextFile(std::string(kHelperDir) + "/helper.log.1") + readTextFile(std::string(kHelperDir) + "/helper.log"), 100 * 1024);
    section("root helper (systemd unit " + std::string(kUnitName) + ")", h);
    section("settings.json", readTextFile(var + "/settings.json"));
    section("persist.json", readTextFile(var + "/persist.json"));
    section("state.json", maskSerials(readJsonFile(run + "/state.json").dump(1)));
    std::string raw;
    for (auto& f : listDir(run + "/storcli")) raw += "--- " + f + "\n" + maskSerials(tail(readTextFile(run + "/storcli/" + f), 400 * 1024)) + "\n";
    section("vendor tool output, last read (serial numbers masked)", raw);
    section("alerts.json", tail(readTextFile(var + "/alerts.json"), 200 * 1024));
    section("events.json (end)", tail(readTextFile(var + "/events.json"), 200 * 1024));
    section("history files", pathInfo(var + "/history/temps.csv") + pathInfo(var + "/history/phy-hours.csv"));
    section("phy-hours.csv (end)", tail(readTextFile(var + "/history/phy-hours.csv"), 60 * 1024));
    section("firmware index in use", loadFirmwareIndex(var).dump(1).substr(0, 20000));
    section("sta.log", tail(readTextFile(var + "/sta.log.1") + readTextFile(var + "/sta.log"), 600 * 1024));
    std::string dbg;
    for (const char* f : {"/debug.log.3", "/debug.log.2", "/debug.log.1", "/debug.log"}) dbg += readTextFile(var + f);
    section("debug.log", tail(maskSerials(dbg), 4 * 1024 * 1024));
    return out;
}

}  // namespace sta
