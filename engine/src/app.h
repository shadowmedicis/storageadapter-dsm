// Storage Adapter for DSM: SAS HBA and RAID card monitoring (Broadcom/LSI, Dell, HPE, Microchip, Areca).
// One program, several roles (see main.cpp): monitor, root helper, web API, dump.
#pragma once
#include "json.h"

#include <ctime>
#include <string>
#include <vector>

#ifndef STA_PACKAGE_VERSION
#define STA_PACKAGE_VERSION "0.1.0"
#endif
// Beta builds add the diagnostic file and the detailed debug log; stable builds have neither.
#ifndef STA_BETA
#define STA_BETA 1
#endif

namespace sta {

extern const char* const kPkg;        // "storageadapter"
extern const char* const kPkgVar;     // /var/packages/storageadapter/var
extern const char* const kPkgTarget;  // /var/packages/storageadapter/target
extern const char* const kHelperDir;  // /run/storageadapter-helper (socket, install status)
extern const char* const kRootDir;    // /run/storageadapter-root (root-only copy of the program)
extern const char* const kUnitName;   // pkg-storageadapter-root.service

// ---------------------------------------------------------------- util.cpp
bool writeFileAtomic(const std::string& file, const std::string& content, int mode = 0644);
std::string readTextFile(const std::string& file, bool* ok = nullptr);
std::string readSmall(const std::string& file);   // trimmed, at most 64 KB (sysfs attributes)
Json readJsonFile(const std::string& file);
void setLogFile(const std::string& file);
void logLine(const char* who, const std::string& message);
void setDebugFile(const std::string& file);
bool debugOn();
void debugLine(const char* who, const std::string& message);
std::vector<std::string> listDir(const std::string& dir);   // sorted names, without . entries
long long fileSize(const std::string& file);
bool isDir(const std::string& p);
bool exists(const std::string& p);
std::string realPath(const std::string& p);
std::string envStr(const char* k);
std::string trim(const std::string& s);
std::string lower(std::string s);
bool startsWith(const std::string& s, const std::string& p);
bool contains(const std::string& s, const std::string& p);
bool kmsgInteresting(const std::string& msg);          // storage drivers, SAS transport, PCIe AER
double toNum(const std::string& s, double def = -1);
std::string isoLocal(time_t t);
std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
// Runs a program without a shell, at most timeout seconds; returns stdout+stderr.
std::string capture(const std::vector<std::string>& argv, int timeoutS = 10, int* exitCode = nullptr,
                    const std::string& cwd = "", size_t maxBytes = 4 * 1024 * 1024, bool clearEnv = false);
bool pidAlive(long pid);
// Package service account uid (sc-storageadapter in /etc/passwd), -1 if unknown.
long packageUid();

// ---------------------------------------------------------------- sha256.cpp
std::string sha256Hex(const std::string& data);
std::string sha256File(const std::string& file);   // empty if unreadable

// ---------------------------------------------------------------- settings.cpp
Json defaultSettings();
Json loadSettings(const std::string& file);
Json sanitizeSettings(const Json& candidate);

// ---------------------------------------------------------------- sysfs.cpp
// Root of the sysfs tree ("/" on the NAS; a simulated tree in the development harness).
std::string sysRoot();
// Every SAS / RAID adapter handled by a supported driver, with ports, link and disks.
Json scanAdapters();
// Sectors read and written so far by each sd* block device: {"sda": [read, written], ...} (/sys/block/*/stat).
Json blockCounters();
// PCI identity table: chip and marketing names.
std::string chipName(unsigned device);
std::string boardFromSubsystem(unsigned device, unsigned subVendor, unsigned subDevice);

// ---------------------------------------------------------------- storcli.cpp
// Parses the JSON storcli prints with "J"; fills an adapter entry (temperature, versions,
// virtual and physical drives, CacheVault, background tasks).
Json storcliResponse(const std::string& text, bool* ok = nullptr);
void applyStorcliAll(Json& card, const Json& resp);
void applyStorcliVd(Json& card, const Json& resp);
void applyStorcliPd(Json& card, const Json& resp);
void applyStorcliCv(Json& card, const Json& resp);
void applyStorcliBg(Json& card, const Json& patrol, const Json& cc, const Json& rebuild);
int storcliTemperature(const Json& resp);   // -1 if absent
std::string storcliPciAddress(const Json& resp);   // "0000:01:00.0" or ""
std::string maskSerials(const std::string& text);
std::string maskHexRuns(const std::string& text);      // 12+ hex digits → "…" + last 4
Json storcliEvents(const std::string& text);            // "show events" text → [{seq, time, at, cls, code, desc}]

// ---------------------------------------------------------------- health.cpp
Json parseSmartctl(const std::string& text);            // smartctl -i -H -A → health, reallocated, pending…
Json storcliEnclosures(const Json& resp);               // /cN/eall show all → enclosures and their sensors
Json scanEnclosures();                                  // /sys/class/enclosure: bays, status, locate LED, disk

// ---------------------------------------------------------------- helper.cpp (root)
int runHelper(int argc, char** argv);
// Client side, used by the monitor and the web API: one request, one answer.
Json helperCall(const Json& req, int timeoutS = 90);
std::string helperSocket();

// ---------------------------------------------------------------- tools.cpp
struct VendorTool {
    const char* id;        // storcli, perccli, ssacli, arcconf, cli64
    const char* vendor;    // Broadcom, Dell, HPE, Microchip, Areca
    const char* label;
    const char* dir;       // folder the application installs it in
    const char* bin;       // program name in that folder
    const char* page;      // the vendor's download and licence page
    const char* drivers;   // kernel drivers of the cards it reads
    std::vector<const char*> paths;   // where it is looked for, the application's own place first
};
const std::vector<VendorTool>& vendorTools();
const VendorTool* findTool(const std::string& id);
struct ToolPackage {
    const char* key;       // p39, p28, perc7.2313, ssacli6.60, arcconf5.09, arcconf3.07
    const char* tool;
    const char* version;   // version of the tool inside
    const char* url;       // download URL, or the vendor's page when the archive is uploaded
    const char* file;      // the archive's file name
    const char* sha256;
    long long size;        // 0 when unknown
    const char* fetch;     // "download", "upload" or both: "download,upload"
    const char* inner;     // RPM inside the zip / tar.gz (matched on its end); "" when the archive is the RPM
    const char* member;    // the program inside the RPM
    const char* licence;   // licence file inside the archive or the RPM, installed next to the program
    const char* drivers;   // drivers of the cards it is recommended for
    const char* notes;
};
const std::vector<ToolPackage>& toolPackages();
const ToolPackage* findPackage(const std::string& key);
std::string toolDir(const std::string& tool);
std::string uploadFile(const std::string& key);   // where the interface leaves an uploaded archive
std::vector<std::string> toolCandidates(const std::string& tool);
// Why a program is not trusted to run as root ("" if it is): root-owned, in root-only folders.
std::string toolUntrusted(const std::string& path);
std::string pickTool(const std::string& tool, const std::string& prefer);
std::string toolForCard(const std::string& driver, unsigned subVendor);
std::string packageForCard(const std::string& driver, unsigned subVendor);

// ---------------------------------------------------------------- install.cpp
// Extracts the program (and the licence) from a vendor archive whose digest was checked.
bool extractPackage(const std::string& archiveFile, const ToolPackage& p, std::string& binary,
                    std::string& licence, std::string& err);
// Root helper: download (curl) or take the upload, verify, extract, install. Progress in statusFile.
void installPackage(const std::string& key, const std::string& user, const std::string& source, const std::string& statusFile);
bool removeTool(const std::string& tool, std::string& err);
extern const char* const kStorcliDir;   // /opt/MegaRAID/storcli
// zip.cpp
bool zipRead(const std::string& zipData, const std::string& name, std::string& out, std::string& err);
std::vector<std::string> zipNames(const std::string& zipData);
bool gunzip(const std::string& in, std::string& out, std::string& err);
bool tarFind(const std::string& tar, const std::string& suffix, std::string& out, std::string* foundName = nullptr);
bool inflateRaw(const unsigned char* in, size_t inLen, std::string& out, size_t expect);
bool xzDecode(const std::string& in, std::string& out, std::string& err);

// ---------------------------------------------------------------- vendors.cpp
// Text outputs of ssacli, arcconf and cli64, read into the same card fields as storcli's JSON:
// card["storcli"] (controller: model, serial, fw, status, temp…) and card["raid"] (vds, pds, cv).
struct VendorCtl { int ctl; std::string pci; std::string model; Json data; };
std::vector<VendorCtl> ssacliControllers(const std::string& showDetail);
void applySsacliConfig(Json& data, const std::string& configDetail);
std::vector<VendorCtl> arcconfList(const std::string& list);
void applyArcconfAd(Json& data, const std::string& ad);
void applyArcconfLd(Json& data, const std::string& ld);
void applyArcconfPd(Json& data, const std::string& pd);
std::string arcconfPci(const std::string& ad);
void applyAreca(Json& data, const std::string& sys, const std::string& hw, const std::string& vsf, const std::string& disk);
int arecaTemperature(const std::string& hw);

// ---------------------------------------------------------------- firmware.cpp
Json loadFirmwareIndex(const std::string& var);
Json firmwareStatus(const Json& cards, const Json& index);
int compareVersions(const std::string& a, const std::string& b);

// ---------------------------------------------------------------- monitor.cpp
int runMonitor(const std::string& var, bool once);
std::string runDir(const std::string& var);
bool monitorAlive(const std::string& var);

// ---------------------------------------------------------------- cgi.cpp / dump.cpp
int runCgi();
int runDump();
int runRootCmd();   // sta root: run by the DSM Task Scheduler boot-up task
std::string diagnosticBundle(const std::string& var, const std::string& user);

}  // namespace sta
