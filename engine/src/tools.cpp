// The vendors' command-line tools Storage Adapter can read cards with, the archives it knows how
// to install them from, and where it looks for them. None of them is shipped with the package:
// each is proprietary, and the administrator installs it under the vendor's licence.
//
//   storcli   Broadcom (LSI) HBAs and MegaRAID       mpt2sas, mpt3sas, mpi3mr, megaraid_sas
//   perccli   Dell PERC (rebranded MegaRAID)         megaraid_sas with Dell's subsystem id
//   ssacli    HPE Smart Array and SR controllers     hpsa, smartpqi with HPE's subsystem id
//   arcconf   Microchip (Adaptec) SmartRAID / HBA    smartpqi (arcconf 4+), aacraid (arcconf 3)
//   cli64     Areca RAID                             arcmsr
//
// An archive is installed only if its SHA-256 matches the digest pinned here. Archives that a
// vendor serves only after a licence page (Microchip) or refuses to scripts (Dell, at times)
// are downloaded by the administrator in a browser and uploaded in the interface; the root
// helper checks them the same way.
#include "app.h"

#include <sys/stat.h>
#include <unistd.h>

namespace sta {

const std::vector<VendorTool>& vendorTools() {
    static const std::vector<VendorTool> t = {
        {"storcli", "Broadcom", "StorCLI", "/opt/MegaRAID/storcli", "storcli64",
         "https://www.broadcom.com/support/download-search?dk=storcli", "mpt2sas,mpt3sas,mpi3mr,megaraid_sas,mptsas",
         {"/opt/MegaRAID/storcli/storcli64", "/opt/MegaRAID/storcli/storcli", "/usr/local/bin/storcli64", "/usr/local/bin/storcli",
          "/usr/local/sbin/storcli64", "/usr/sbin/storcli64", "/usr/bin/storcli64", "/usr/sbin/storcli", "/usr/bin/storcli"}},
        {"perccli", "Dell", "PERCCLI", "/opt/MegaRAID/perccli", "perccli64",
         "https://www.dell.com/support/home/drivers/driversdetails?driverid=mgkfv", "megaraid_sas",
         {"/opt/MegaRAID/perccli/perccli64", "/usr/local/bin/perccli64", "/usr/sbin/perccli64", "/usr/bin/perccli64"}},
        {"ssacli", "HPE", "HPE Smart Storage Administrator CLI", "/opt/smartstorageadmin/ssacli/bin", "ssacli",
         "https://downloads.linux.hpe.com/SDR/project/mcp/", "hpsa,smartpqi",
         {"/opt/smartstorageadmin/ssacli/bin/ssacli", "/usr/sbin/ssacli", "/usr/local/bin/ssacli", "/usr/bin/ssacli"}},
        {"arcconf", "Microchip", "Microchip (Adaptec) ARCCONF", "/opt/Arcconf", "arcconf",
         "https://www.microchip.com/en-us/products/storage/adaptec-smartraid-storage-controllers", "smartpqi,aacraid",
         {"/opt/Arcconf/arcconf", "/usr/Arcconf/arcconf", "/usr/sbin/arcconf", "/usr/local/bin/arcconf", "/usr/bin/arcconf"}},
        {"cli64", "Areca", "Areca CLI", "/opt/Areca", "cli64",
         "https://www.areca.com.tw/support/downloads.html", "arcmsr",
         {"/opt/Areca/cli64", "/usr/local/sbin/cli64", "/usr/local/bin/cli64", "/usr/sbin/cli64", "/usr/bin/cli64"}},
        // not a vendor tool: DSM's own smartmontools, for the SMART data of disks hidden behind a
        // RAID card (smartctl -d megaraid,N / -d cciss,N). Never installed by the application.
        {"smartctl", "smartmontools", "smartctl", "/usr/bin", "smartctl",
         "https://www.smartmontools.org/", "megaraid_sas,hpsa",
         {"/usr/bin/smartctl", "/usr/sbin/smartctl", "/usr/syno/bin/smartctl", "/bin/smartctl"}},
    };
    return t;
}

const VendorTool* findTool(const std::string& id) {
    for (auto& t : vendorTools()) if (id == t.id) return &t;
    return nullptr;
}

const std::vector<ToolPackage>& toolPackages() {
    // Digests checked against the vendors' files: Broadcom and HPE on 2026-12-15/16, by download;
    // Dell and Microchip as pinned by Arch Linux's AUR perccli and arcconf packages, the archives
    // being served only to browsers or after a licence page.
    static const std::vector<ToolPackage> list = {
        {"p39", "storcli", "007.3811.0000",
         "https://docs.broadcom.com/docs-and-downloads/host-bus-adapters/host-bus-adapters-common-files/sas_sata_nvme_12g_p39/STORCLI_SAS3.5_P39.zip",
         "STORCLI_SAS3.5_P39.zip", "8487c1d099b451b2045e0d615cb081cba354891ee663cb30b621f2f51c94a40d", 55296707, "download",
         "STORCLI_SAS3.5_P39/univ_viva_cli_rel/Unified_storcli_all_os/Linux/storcli-007.3811.0000-1.noarch.rpm",
         "opt/MegaRAID/storcli/storcli64", "ThirdPartyLicenseNotice.pdf", "mpi3mr,megaraid_sas",
         "current: MegaRAID 93xx/94xx/95xx/96xx, HBA 94xx/95xx/96xx"},
        {"p28", "storcli", "007.2703.0000.0000",
         "https://docs.broadcom.com/docs-and-downloads/host-bus-adapters/host-bus-adapters-common-files/sas_sata_nvme_12g_p28/STORCLI_SAS3.5_P28.zip",
         "STORCLI_SAS3.5_P28.zip", "c15ef2d5b66f1d5988aa2bc318c49025f248d69058533e02a8f0acc86681cc85", 35305088, "download",
         "STORCLI_SAS3.5_P28/univ_viva_cli_rel/Unified_storcli_all_os/Linux/storcli-007.2703.0000.0000-1.noarch.rpm",
         "opt/MegaRAID/storcli/storcli64", "ThirdPartyLicenseNotice.pdf", "mpt2sas,mpt3sas,mptsas",
         "legacy: also SAS3 HBAs such as the 9300 and 9305, dropped by later releases"},
        {"perc7.2313", "perccli", "007.2313.0000.0000",
         "https://dl.dell.com/FOLDER09770976M/1/PERCCLI_7.2313.0_A14_Linux.tar.gz",
         "PERCCLI_7.2313.0_A14_Linux.tar.gz", "db518857870e62ac3690ffdafcb16f55d8f69537c21eaa717c1daff4232e0a75", 0, "download,upload",
         "perccli-007.2313.0000.0000-1.noarch.rpm", "opt/MegaRAID/perccli/perccli64", "", "megaraid_sas",
         "Dell PERC H330/H730/H740/H830/H840 and later (A14)"},
        {"ssacli6.60", "ssacli", "6.60-8.0",
         "https://downloads.linux.hpe.com/SDR/repo/mcp/CEL/9/x86_64/2026.06.00.00/ssacli-6.60-8.0.x86_64.rpm",
         "ssacli-6.60-8.0.x86_64.rpm", "f0e5d18946adf2ececd2676205f8d3134bbe3b7a2bec731f9e751e893442a76c", 13232125, "download",
         "", "opt/smartstorageadmin/ssacli/bin/ssacli", "opt/smartstorageadmin/ssacli/bin/ssacli.license", "hpsa,smartpqi",
         "HPE Smart Array P/E series and SR Gen10/Gen11 controllers"},
        {"arcconf5.09", "arcconf", "5.09-28391",
         "https://www.microchip.com/en-us/software-library/arcconf",
         "arcconf_B28391.zip", "58897538963c45073f0f62d5aab986ca8b295dc5f43e6b81d14aa69d9c22f032", 0, "upload",
         "linux_x64/rpm/Arcconf-5.09-28391.x86_64.rpm", "usr/Arcconf/arcconf", "usr/Arcconf/License.txt", "smartpqi",
         "SmartRAID/SmartHBA 3100/3200, HBA 1100/1200 (smartpqi driver)"},
        {"arcconf3.07", "arcconf", "3.07-23980",
         "https://www.microchip.com/en-us/software-library/arcconf",
         "arcconf_v3_07_23980.zip", "7041ff8dad06dfb1ef3559af60227ac9f864183bbaf0dcbbe0c148293868b873", 0, "upload",
         "linux_64/rpm/Arcconf-3.07-23980.x86_64.rpm", "usr/Arcconf/arcconf", "usr/Arcconf/License.txt", "aacraid",
         "legacy: Adaptec Series 6/7/8 and HBA 1000 (aacraid driver)"},
    };
    return list;
}

const ToolPackage* findPackage(const std::string& key) {
    for (auto& p : toolPackages()) if (key == p.key) return &p;
    return nullptr;
}

namespace {
std::string devToolsRoot() {
#ifdef STA_DEV
    return envStr("STA_TOOLS_ROOT");
#else
    return "";
#endif
}
}  // namespace

std::string toolDir(const std::string& tool) {
    const VendorTool* t = findTool(tool);
    return t ? devToolsRoot() + t->dir : "";
}

std::string uploadFile(const std::string& key) {
    std::string var = kPkgVar;
#ifdef STA_DEV
    if (!envStr("STA_VAR").empty()) var = envStr("STA_VAR");
#endif
    return var + "/upload/" + key + ".archive";
}

std::vector<std::string> toolCandidates(const std::string& tool) {
    std::vector<std::string> c;
    const VendorTool* t = findTool(tool);
    if (!t) return c;
#ifdef STA_DEV
    // development: STA_TOOL_<TOOL> (STA_STORCLI for storcli) lists simulated programs
    std::string var = "STA_TOOL_" + tool;
    for (auto& ch : var) ch = (char)toupper((unsigned char)ch);
    std::string extra = tool == "storcli" ? envStr("STA_STORCLI") : envStr(var.c_str());
    for (size_t p = 0; !extra.empty() && p <= extra.size();) {
        size_t q = extra.find(':', p);
        c.push_back(extra.substr(p, q == std::string::npos ? std::string::npos : q - p));
        if (q == std::string::npos) break;
        p = q + 1;
    }
    if (!devToolsRoot().empty()) c.push_back(toolDir(tool) + "/" + t->bin);
#endif
    for (auto& p : t->paths) c.push_back(p);
    return c;
}

std::string toolUntrusted(const std::string& path) {
    if (path.empty() || path[0] != '/') return "not an absolute path";
    std::string real = realPath(path);
    if (real.empty()) return "missing";
    struct stat st;
    if (stat(real.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return "not a regular file";
    if (access(real.c_str(), X_OK) != 0) return "not executable";
#ifdef STA_DEV
    return "";
#endif
    if (st.st_uid != 0) return "not owned by root";
    if (st.st_mode & 022) return "writable by others than root";
    for (std::string d = real.substr(0, real.rfind('/')); !d.empty(); d = d.substr(0, d.rfind('/'))) {
        if (stat(d.c_str(), &st) != 0) return "folder missing";
        if (st.st_uid != 0 || (st.st_mode & 022)) return "folder " + d + " is not root-only";
    }
    return "";
}

std::string pickTool(const std::string& tool, const std::string& prefer) {
    auto cands = toolCandidates(tool);
    if (!prefer.empty())
        for (auto& c : cands) if (c == prefer && toolUntrusted(c).empty()) return c;
    for (auto& c : cands) if (toolUntrusted(c).empty()) return c;
    return "";
}

// The archive to install for a card: storcli P28 for the SAS2/SAS3 HBAs later releases dropped,
// arcconf 3 for the aacraid cards, otherwise the current release of the card's tool ("" if none).
std::string packageForCard(const std::string& driver, unsigned subVendor) {
    std::string tool = toolForCard(driver, subVendor), first;
    for (auto& p : toolPackages()) {
        if (tool != p.tool) continue;
        if (first.empty()) first = p.key;
        std::string d = std::string(",") + p.drivers + ",";
        if (contains(d, "," + driver + ",")) return p.key;
    }
    return first;
}

// Which tool reads a card: from its driver and its PCI subsystem vendor (Dell 1028, HPE 103c/1590).
std::string toolForCard(const std::string& driver, unsigned subVendor) {
    if (driver == "megaraid_sas") return subVendor == 0x1028 ? "perccli" : "storcli";
    if (driver == "hpsa") return "ssacli";
    if (driver == "smartpqi") return subVendor == 0x103c || subVendor == 0x1590 ? "ssacli" : "arcconf";
    if (driver == "aacraid") return "arcconf";
    if (driver == "arcmsr") return "cli64";
    return "storcli";
}

}  // namespace sta
