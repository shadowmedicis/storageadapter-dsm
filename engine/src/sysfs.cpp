// What the kernel shows about the adapters, readable without any privilege:
//   /sys/class/scsi_host/hostN      driver (proc_name), board, firmware, reset count (mpt3sas,
//                                   arcmsr), model and firmware (smartpqi, aacraid, hpsa, arcmsr)
//   /sys/bus/pci/devices/<addr>     PCI identity and PCIe link (current and maximum)
//   /sys/class/sas_phy/phy-H:I      link rate and error counters of each port (HBA only:
//                                   megaraid_sas does not register the SAS transport class)
//   /sys/block/sdX                  disks, attached to their port through the device path
#include "app.h"

#include <sstream>

#include <algorithm>
#include <cstring>
#include <map>
#include <set>

namespace sta {

std::string sysRoot() {
#ifdef STA_DEV
    std::string r = envStr("STA_SYSROOT");
    if (!r.empty()) return r;
#endif
    return "";
}

std::string chipName(unsigned device) {
    static const std::map<unsigned, const char*> chips = {
        {0x0072, "SAS2008"}, {0x0086, "SAS2308"}, {0x0087, "SAS2308"}, {0x0097, "SAS3008"}, {0x00c4, "SAS3224"},
        {0x0079, "SAS2108"}, {0x005b, "SAS2208"}, {0x005d, "SAS3108"}, {0x0016, "SAS3508"}, {0x00ac, "SAS3416"}, {0x00ae, "SAS3408"},
    };
    auto it = chips.find(device);
    return it == chips.end() ? "" : it->second;
}

std::string boardFromSubsystem(unsigned device, unsigned subVendor, unsigned subDevice) {
    if (subVendor != 0x1000) return "";
    static const std::map<std::pair<unsigned, unsigned>, const char*> boards = {
        {{0x0072, 0x3020}, "SAS 9211-8i"}, {{0x0087, 0x3020}, "SAS 9207-8i"}, {{0x0087, 0x3040}, "SAS 9207-8e"},
        {{0x0097, 0x30e0}, "SAS 9300-8i"}, {{0x0097, 0x30e1}, "SAS 9300-8e"}, {{0x005d, 0x9361}, "MegaRAID 9361-8i"},
        {{0x005b, 0x9271}, "MegaRAID 9271-8i"},
    };
    auto it = boards.find({device, subDevice});
    return it == boards.end() ? "" : it->second;
}

namespace {

unsigned hexAttr(const std::string& f) { return (unsigned)strtoul(readSmall(f).c_str(), nullptr, 16); }

bool isPciAddr(const std::string& s) {
    // dddd:bb:dd.f
    return s.size() == 12 && s[4] == ':' && s[7] == ':' && s[10] == '.';
}

int linkGen(const std::string& speed) {
    double gt = toNum(speed, 0);
    if (gt >= 63) return 6;
    if (gt >= 31) return 5;
    if (gt >= 15) return 4;
    if (gt >= 7.9) return 3;
    if (gt >= 4.9) return 2;
    if (gt >= 2.4) return 1;
    return 0;
}

std::string sasGen(const std::string& chip, const std::string& board) {
    std::string c = chip.empty() ? board : chip;
    if (contains(c, "SAS2") || contains(board, "92")) return "SAS2";
    if (contains(c, "SAS34") || contains(c, "SAS35") || contains(board, "94")) return "SAS3.5";
    if (contains(c, "SAS38") || contains(c, "SAS39") || contains(board, "95") || contains(board, "96")) return "SAS4";
    if (contains(c, "SAS3") || contains(board, "93")) return "SAS3";
    return "";
}

// "SAS9300-8i" → "SAS 9300-8i"
std::string prettyBoard(std::string b) {
    b = trim(b);
    if (startsWith(b, "SAS9") || startsWith(b, "LSI9")) b = b.substr(0, 3) + " " + b.substr(3);
    return b;
}

std::string connectorType(const std::string& gen, const std::string& board) {
    bool ext = board.size() > 1 && (board.back() == 'e' || contains(board, "-8e") || contains(board, "-16e"));
    if (gen == "SAS2") return ext ? "Mini-SAS · SFF-8088" : "Mini-SAS · SFF-8087";
    if (gen == "SAS4") return ext ? "Mini-SAS HD · SFF-8644" : "SlimSAS · SFF-8654";
    return ext ? "Mini-SAS HD · SFF-8644" : "Mini-SAS HD · SFF-8643";
}

long long num(const std::string& f) { return atoll(readSmall(f).c_str()); }

}  // namespace

Json blockCounters() {
    const std::string R = sysRoot();
    Json out = Json::object();
    for (auto& b : listDir(R + "/sys/block")) {
        if (!startsWith(b, "sd")) continue;
        // fields: reads, merged, sectors read, ms, writes, merged, sectors written, ...
        std::istringstream in(readSmall(R + "/sys/block/" + b + "/stat"));
        long long v[7] = {0};
        int n = 0;
        while (n < 7 && in >> v[n]) n++;
        if (n < 7) continue;
        Json a = Json::array();
        a.push(v[2]);
        a.push(v[6]);
        out[b] = a;
    }
    return out;
}

Json scanAdapters() {
    const std::string R = sysRoot();
    static const std::set<std::string> drivers = {"mpt2sas", "mpt3sas", "megaraid_sas", "mpi3mr", "mptsas",
                                                  "hpsa", "smartpqi", "aacraid", "arcmsr"};
    Json cards = Json::array();
    for (auto& h : listDir(R + "/sys/class/scsi_host")) {
        std::string base = R + "/sys/class/scsi_host/" + h;
        std::string drv = readSmall(base + "/proc_name");
        if (!drivers.count(drv)) continue;
        int hostNo = atoi(h.c_str() + 4);
        std::string dev = realPath(base + "/device");
        if (dev.empty()) dev = realPath(base);
        std::string addr;
        std::vector<std::string> pciPath;   // root port … card, e.g. 00:01.0 / 01:00.0 (switch up) / 02:00.0 (switch down) / 03:00.0
        for (size_t p = 0; p < dev.size();) {
            size_t q = dev.find('/', p);
            std::string part = dev.substr(p, q == std::string::npos ? std::string::npos : q - p);
            if (isPciAddr(part)) { addr = part; pciPath.push_back(part); }
            if (q == std::string::npos) break;
            p = q + 1;
        }
        std::string pci = R + "/sys/bus/pci/devices/" + addr;
        Json c = Json::object();
        c["id"] = addr.empty() ? h : addr;
        c["host"] = hostNo;
        c["driver"] = drv;
        const bool lsi = drv == "mpt2sas" || drv == "mpt3sas" || drv == "megaraid_sas" || drv == "mpi3mr" || drv == "mptsas";
        c["kind"] = lsi && drv != "megaraid_sas" ? "hba" : "raid";
        unsigned vid = hexAttr(pci + "/vendor"), did = hexAttr(pci + "/device"), svid = hexAttr(pci + "/subsystem_vendor"), sdid = hexAttr(pci + "/subsystem_device");
        c["pciId"] = fmt("%04x:%04x %04x:%04x", vid, did, svid, sdid);
        std::string chip = lsi ? chipName(did) : "";
        std::string board = lsi ? prettyBoard(readSmall(base + "/board_name")) : "";
        if (board.empty() && lsi) board = boardFromSubsystem(did, svid, sdid);
        if (board.empty() && drv == "megaraid_sas" && svid == 0x1028) board = "Dell PERC";   // perccli gives the model
        std::string fw = readSmall(base + "/version_fw"), bios = readSmall(base + "/version_bios");
        // the other drivers' own attributes
        if (drv == "smartpqi") {   // "model" = "P408i-a SR Gen10", "SmartRAID 3154-8i"; "firmware_version"
            std::string vendor = trim(readSmall(base + "/vendor")), model = trim(readSmall(base + "/model"));
            board = trim((vendor == "HPE" || vendor == "Adaptec" ? vendor + " " : "") + model);
            fw = readSmall(base + "/firmware_version");
        } else if (drv == "aacraid") {   // "model" = "ASR71605", "kernel_version" = firmware
            std::string vendor = trim(readSmall(base + "/vendor")), model = trim(readSmall(base + "/model"));
            board = trim(model.empty() ? "" : (vendor.empty() ? "Adaptec" : vendor) + " " + model);
            fw = trim(readSmall(base + "/kernel_version"));
            bios = trim(readSmall(base + "/bios_version"));
        } else if (drv == "hpsa") {
            fw = readSmall(base + "/firmware_revision");
            board = "HPE Smart Array";
        } else if (drv == "arcmsr") {   // "host_fw_model" = "ARC-1882", "host_fw_version" = "V1.52 2014-11-03"
            board = trim(readSmall(base + "/host_fw_model"));
            fw = trim(readSmall(base + "/host_fw_version"));
            fw = fw.substr(0, fw.find(' '));
            if (exists(base + "/host_driver_reset_counter")) c["resets"] = num(base + "/host_driver_reset_counter");
            if (startsWith(board, "ARC")) board = "Areca " + board;
        }
        c["chip"] = chip;
        c["board"] = board;
        c["name"] = board.empty() ? (chip.empty() ? fmt("%s %s", drv.c_str(), addr.c_str()) : chip) : board;
        c["gen"] = lsi ? sasGen(chip, board) : "";
        c["oem"] = lsi && svid != 0 && svid != 0x1000 ? fmt("%04x", svid) : "";   // Dell 1028, HPE 103c/1590, Lenovo 17aa, Fujitsu 1734...
        c["tool"] = toolForCard(drv, svid);
        c["toolPackage"] = packageForCard(drv, svid);   // what the interface proposes to install for this card
        if (c.get("toolPackage").str() == "p28" && (c.get("gen").str() == "SAS3.5" || c.get("gen").str() == "SAS4")) c["toolPackage"] = "p39";
        c["vendor"] = c.get("tool").str() == "storcli" ? "Broadcom" : findTool(c.get("tool").str())->vendor;
        c["fw"] = fw;
        c["bios"] = bios;
        if (exists(base + "/ioc_reset_count")) c["resets"] = num(base + "/ioc_reset_count");
        if (c.get("kind").str() == "hba") c["mode"] = "IT";
        // PCIe link of the slot: the device right below the root port. It is the card itself, or the
        // upstream port of a switch on the card (9300-16i: two SAS3008 behind a PEX switch).
        std::string slot = pciPath.size() >= 2 ? pciPath[1] : addr;
        std::string sp = R + "/sys/bus/pci/devices/" + slot;
        Json l = Json::object();
        std::string cs = readSmall(sp + "/current_link_speed"), ms = readSmall(sp + "/max_link_speed");
        l["gen"] = linkGen(cs);
        l["maxGen"] = linkGen(ms);
        l["width"] = atoi(readSmall(sp + "/current_link_width").c_str());
        l["maxWidth"] = atoi(readSmall(sp + "/max_link_width").c_str());
        l["speed"] = cs;
        l["reduced"] = l.get("gen").i() > 0 && (l.get("gen").i() < l.get("maxGen").i() || l.get("width").i() < l.get("maxWidth").i());
        l["slot"] = slot;
        l["root"] = pciPath.empty() ? "" : pciPath[0];   // root port: reports the errors of the slot's link
        // the other end of the link: what the motherboard's port can do (its own link capability)
        if (pciPath.size() >= 2) {
            std::string rp = R + "/sys/bus/pci/devices/" + pciPath[0];
            int pg = linkGen(readSmall(rp + "/max_link_speed")), pw = atoi(readSmall(rp + "/max_link_width").c_str());
            if (pg) l["portMaxGen"] = (long long)pg;
            if (pw) l["portMaxWidth"] = (long long)pw;
        }
        // slot name the kernel knows (ACPI or hotplug), readable without root; the BIOS table read by the helper is richer
        for (const std::string& sl : listDir(R + "/sys/bus/pci/slots")) {
            std::string a = trim(readSmall(R + "/sys/bus/pci/slots/" + sl + "/address"));
            if (!a.empty() && slot.compare(0, a.size(), a) == 0) { l["slotName"] = sl; break; }
        }
        l["viaSwitch"] = slot != addr;
        // kernels before 4.13 (DSM 7 on apollolake, geminilake…) have no link files: the root helper
        // reads the PCIe capability in the configuration space instead
        l["source"] = cs.empty() ? "" : "sysfs";
        // PCIe Advanced Error Reporting counters since boot (kernels 4.19+), of the card and of the
        // slot's device when a switch sits in between; DSM 4.4 kernels: through the helper
        Json aer = Json::object();
        std::vector<std::string> aerDevs = {addr};
        if (slot != addr) aerDevs.push_back(slot);
        for (const std::string& dev : aerDevs) {
            std::string db = R + "/sys/bus/pci/devices/" + dev;
            if (!exists(db + "/aer_dev_correctable")) continue;
            aer["source"] = "sysfs";
            const char* files[][2] = {{"aer_dev_correctable", "cor"}, {"aer_dev_nonfatal", "nonfatal"}, {"aer_dev_fatal", "fatal"}};
            for (auto& f : files) {
                long long total = 0;
                std::istringstream in(readTextFile(db + "/" + f[0]));
                std::string name;
                long long v = 0;
                while (in >> name >> v) if (startsWith(name, "TOTAL_ERR")) total = v;
                aer[f[1]] = aer.get(f[1]).i(0) + total;
            }
        }
        if (aer.has("source")) l["aer"] = aer;
        c["pcie"] = l;
        c["numaNode"] = atoi(readSmall(pci + "/numa_node").c_str());

        // ports: direct phys of this host (phy-H:I); expander phys (phy-H:E:I) are not ports of the card
        std::map<std::string, int> phyIndex;   // "phy-0:3" → index in ports
        Json ports = Json::array();
        for (auto& p : listDir(R + "/sys/class/sas_phy")) {
            if (!startsWith(p, "phy-" + std::to_string(hostNo) + ":")) continue;
            std::string rest = p.substr(4 + std::to_string(hostNo).size() + 1);
            if (rest.find(':') != std::string::npos) continue;
            std::string pb = R + "/sys/class/sas_phy/" + p;
            Json port = Json::object();
            int idx = atoi(rest.c_str());
            port["phy"] = idx;
            std::string rate = readSmall(pb + "/negotiated_linkrate");
            port["rate"] = rate;
            port["rateG"] = toNum(rate, 0);
            port["maxRate"] = readSmall(pb + "/maximum_linkrate");
            port["linked"] = toNum(rate, 0) > 0;
            Json cnt = Json::object();
            cnt["invalid"] = num(pb + "/invalid_dword_count");
            cnt["disparity"] = num(pb + "/running_disparity_error_count");
            cnt["lossSync"] = num(pb + "/loss_of_dword_sync_count");
            cnt["resetProblem"] = num(pb + "/phy_reset_problem_count");
            port["raw"] = cnt;
            port["disk"] = Json();
            phyIndex[p] = (int)ports.size();
            ports.push(port);
        }
        // sort by phy number
        {
            std::vector<Json> v(ports.elems().begin(), ports.elems().end());
            std::sort(v.begin(), v.end(), [](const Json& a, const Json& b) { return a.get("phy").i() < b.get("phy").i(); });
            ports = Json::array();
            phyIndex.clear();
            for (auto& x : v) { phyIndex["phy-" + std::to_string(hostNo) + ":" + std::to_string(x.get("phy").i())] = (int)ports.size(); ports.push(x); }
        }

        // disks and RAID volumes behind this host
        Json osDevs = Json::array();
        int diskCount = 0;
        // every drive on an HBA (behind an expander too), by kind: what they can ask of the PCIe link together
        Json drives = Json::object();
        Json blockDevs = Json::array();   // every block device of this host, for the bandwidth in use
        std::string hostTag = "/host" + std::to_string(hostNo) + "/";
        for (auto& b : listDir(R + "/sys/block")) {
            if (!startsWith(b, "sd")) continue;
            std::string rp = realPath(R + "/sys/block/" + b);
            if (!contains(rp, hostTag)) continue;
            blockDevs.push(b);
            std::string dv = R + "/sys/block/" + b + "/device";
            Json d = Json::object();
            d["dev"] = b;
            d["vendor"] = trim(readSmall(dv + "/vendor"));
            d["model"] = trim(readSmall(dv + "/model"));
            d["rev"] = trim(readSmall(dv + "/rev"));
            d["bytes"] = num(R + "/sys/block/" + b + "/size") * 512;
            d["sata"] = d.get("vendor").str() == "ATA";
            std::string rot = readSmall(R + "/sys/block/" + b + "/queue/rotational");
            if (!rot.empty()) d["ssd"] = rot == "0";
            {   // end_device-H:N/sas_device/end_device-H:N/target_port_protocols: "sata" for a SATA disk
                size_t ed = rp.find("/end_device-");
                if (ed != std::string::npos) {
                    size_t e2 = rp.find('/', ed + 1);
                    std::string edName = rp.substr(ed + 1, e2 == std::string::npos ? std::string::npos : e2 - ed - 1);
                    std::string proto = readSmall(R + "/sys/class/sas_device/" + edName + "/target_port_protocols");
                    if (!proto.empty()) d["sata"] = contains(proto, "sata");
                }
            }
            // port-H:I in the path; its phy-* entries are the phys of that (possibly wide) port
            size_t pp = rp.find("/port-" + std::to_string(hostNo) + ":");
            std::vector<std::string> phys;
            if (pp != std::string::npos) {
                size_t end = rp.find('/', pp + 1);
                std::string portDir = rp.substr(0, end);
                for (auto& e : listDir(portDir)) if (startsWith(e, "phy-")) phys.push_back(e);
                d["expander"] = contains(rp.substr(end), "/expander-");
            }
            bool placed = false;
            for (auto& ph : phys) {
                auto it = phyIndex.find(ph);
                if (it == phyIndex.end()) continue;
                Json& port = ports.at((size_t)it->second);
                if (port.get("disk").isNull()) { port["disk"] = d; placed = true; }
                else if (!port.get("disk").has("more")) { Json& pd = port["disk"]; pd["more"] = 1; placed = true; }
            }
            if (c.get("kind").str() == "raid" || !placed) osDevs.push(d);
            if (c.get("kind").str() == "hba") {
                diskCount++;
                std::string k = !d.has("ssd") ? "unknown" : !d.get("ssd").b() ? "hdd" : d.get("sata").b() ? "sataSsd" : "sasSsd";
                drives[k] = drives.get(k).i(0) + 1;
            }
        }
        if (c.get("kind").str() == "hba") c["drives"] = drives;
        for (size_t i = 0; i < ports.size(); i++) {
            Json& p = ports.at(i);
            p["state"] = !p.get("linked").b() ? "free" : "ok";
        }
        c["ports"] = ports;
        c["osDevs"] = osDevs;
        c["blockDevs"] = blockDevs;
        c["disks"] = diskCount;
        c["sataDisks"] = 0;
        int sata = 0;
        for (auto& p : ports.elems()) if (p.get("disk").get("sata").b()) sata++;
        for (auto& d : osDevs.elems()) if (d.get("sata").b()) sata++;
        c["sataDisks"] = sata;
        // connectors: 4 phys each
        Json conns = Json::array();
        int n = (int)ports.size();
        std::string ctype = connectorType(c.get("gen").str(), board);
        for (int i = 0; i < n; i += 4) {
            Json k = Json::object();
            k["name"] = "C" + std::to_string(i / 4);
            k["type"] = ctype;
            Json ph = Json::array();
            for (int j = i; j < std::min(n, i + 4); j++) ph.push(ports.at((size_t)j).get("phy"));
            k["phys"] = ph;
            conns.push(k);
        }
        c["connectors"] = conns;
        c["_tracer"] = readSmall(base + "/board_tracer");   // only to group controllers of one board, removed below
        cards.push(c);
    }
    std::map<std::string, std::vector<size_t>> boards;
    for (size_t i = 0; i < cards.size(); i++) {
        const Json& c = cards.at(i);
        // two chips of one board (9300-16i, 9305-24i) sit behind the PCIe switch on that board, share
        // its upstream port and report the same board name and tracer: anything else is two cards
        if (c.get("board").str().empty() || !c.get("pcie").get("viaSwitch").b()) continue;
        boards[c.get("pcie").get("slot").str() + "|" + c.get("board").str() + "|" + c.get("_tracer").str()].push_back(i);
    }
    for (auto& kv : boards) {
        auto& v = kv.second;
        if (v.size() < 2) continue;
        std::sort(v.begin(), v.end(), [&](size_t a, size_t b) { return cards.at(a).get("id").str() < cards.at(b).get("id").str(); });
        int offset = 0;
        for (size_t k = 0; k < v.size(); k++) {
            Json& c = cards.at(v[k]);
            c["name"] = c.get("board").str() + fmt(" (%zu/%zu)", k + 1, v.size());
            c["controller"] = (long long)(k + 1);
            c["controllers"] = (long long)v.size();
            c["boardGroup"] = cards.at(v[0]).get("id");
            Json conns = c.get("connectors");
            for (size_t j = 0; j < conns.size(); j++) conns.at(j)["name"] = "C" + std::to_string(offset + (int)j);
            offset += (int)conns.size();
            c["connectors"] = conns;
        }
    }
    for (size_t i = 0; i < cards.size(); i++) cards.at(i).erase("_tracer");
    return cards;
}

}  // namespace sta
