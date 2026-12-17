// Installer of the vendors' tools (tools.cpp lists them), run by the root helper at the
// administrator's request, after they accept the vendor's licence: the tools are proprietary
// and never shipped in the package.
//
// The archive is downloaded with DSM's curl, or taken from the upload the interface received
// when the vendor serves it only to a browser; either way it is copied into the helper's
// root-only folder and installed only if its SHA-256 matches the digest pinned in tools.cpp
// (compiled into the program, which the root helper runs only after its own fingerprint check).
// Nothing is extracted from an archive that does not match.
//
// Layouts: zip → RPM (Broadcom, Microchip), tar.gz → RPM (Dell), RPM alone (HPE). An RPM's
// payload is a cpio archive compressed with xz or gzip.
#include "app.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <csignal>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace sta {

const char* const kStorcliDir = "/opt/MegaRAID/storcli";

namespace {

uint32_t be32(const unsigned char* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

// RPM: 96-byte lead, signature header (padded to 8), main header, then the payload.
bool rpmPayload(const std::string& rpm, std::string& payload, std::string& err) {
    const unsigned char* d = (const unsigned char*)rpm.data();
    size_t n = rpm.size(), off = 96;
    if (n < 112 || be32(d) != 0xedabeedb) { err = "not an RPM file"; return false; }
    for (int h = 0; h < 2; h++) {
        if (off + 16 > n || d[off] != 0x8e || d[off + 1] != 0xad || d[off + 2] != 0xe8) { err = "bad RPM header"; return false; }
        uint32_t entries = be32(d + off + 8), size = be32(d + off + 12);
        off += 16 + (size_t)entries * 16 + size;
        if (h == 0) off = (off + 7) / 8 * 8;
    }
    if (off >= n) { err = "RPM without payload"; return false; }
    payload.assign(rpm, off, std::string::npos);
    return true;
}

// cpio "newc" (070701): returns the content of the member whose name ends with wanted.
bool cpioFind(const std::string& c, const std::string& wanted, std::string& out) {
    size_t off = 0;
    auto hex = [&](size_t at) { return (size_t)strtoul(c.substr(at, 8).c_str(), nullptr, 16); };
    while (off + 110 <= c.size()) {
        if (c.compare(off, 6, "070701") != 0 && c.compare(off, 6, "070702") != 0) return false;
        size_t fsize = hex(off + 54), nsize = hex(off + 94);
        size_t nameAt = off + 110;
        if (nameAt + nsize > c.size()) return false;
        std::string name = c.substr(nameAt, nsize ? nsize - 1 : 0);
        if (name == "TRAILER!!!") return false;
        size_t data = (nameAt + nsize + 3) & ~(size_t)3;
        if (data + fsize > c.size()) return false;
        if (name.size() >= wanted.size() && name.compare(name.size() - wanted.size(), wanted.size(), wanted) == 0 && fsize > 0) {
            out = c.substr(data, fsize);
            return true;
        }
        off = (data + fsize + 3) & ~(size_t)3;
    }
    return false;
}

void status(const std::string& file, Json st) {
    st["t"] = (long long)time(nullptr);
    writeFileAtomic(file, st.dump() + "\n", 0644);
}

bool endsWith(const std::string& s, const std::string& e) { return s.size() >= e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0; }

std::string baseName(const std::string& p) { size_t s = p.rfind('/'); return s == std::string::npos ? p : p.substr(s + 1); }

// harmless command run once after installing, to see the program starts on this NAS
std::vector<std::string> firstRun(const std::string& tool, const std::string& bin) {
    if (tool == "storcli" || tool == "perccli") return {bin, "show", "J", "nolog"};
    if (tool == "ssacli") return {bin, "version"};
    if (tool == "arcconf") return {bin, "GETVERSION"};
    return {};
}

}  // namespace

bool extractPackage(const std::string& file, const ToolPackage& p, std::string& binary, std::string& licence, std::string& err) {
    bool ok = false;
    std::string outer = readTextFile(file, &ok);
    if (!ok || outer.size() < 8) { err = "cannot read the archive"; return false; }
    std::string inner = p.inner, lic = p.licence;
#ifdef STA_DEV
    if (!envStr("STA_PKG_INNER").empty()) inner = envStr("STA_PKG_INNER");
#endif
    std::string rpm;
    licence.clear();
    const unsigned char* d = (const unsigned char*)outer.data();
    if (d[0] == 'P' && d[1] == 'K' && d[2] == 3 && d[3] == 4) {
        std::string rpmName, licName;
        for (auto& n : zipNames(outer)) {
            if (rpmName.empty() && !inner.empty() && endsWith(n, inner)) rpmName = n;
            if (licName.empty() && !lic.empty() && endsWith(n, lic)) licName = n;
        }
        if (rpmName.empty()) { err = inner + " not found in the zip"; return false; }
        if (!zipRead(outer, rpmName, rpm, err)) return false;
        std::string e2;
        if (!licName.empty() && !zipRead(outer, licName, licence, e2)) licence.clear();
    } else if (d[0] == 0x1f && d[1] == 0x8b) {
        std::string tar;
        if (!gunzip(outer, tar, err)) return false;
        outer.clear();
        if (!tarFind(tar, inner, rpm)) { err = inner + " not found in the tar.gz"; return false; }
        if (!lic.empty() && !tarFind(tar, lic, licence)) licence.clear();
    } else {
        rpm.swap(outer);
    }
    outer.clear();
    std::string payload, cpio;
    if (!rpmPayload(rpm, payload, err)) return false;
    rpm.clear();
    if (payload.size() >= 6 && payload.compare(0, 6, "\xfd" "7zXZ\0", 6) == 0) { if (!xzDecode(payload, cpio, err)) return false; }
    else if (payload.size() >= 2 && (unsigned char)payload[0] == 0x1f && (unsigned char)payload[1] == 0x8b) { if (!gunzip(payload, cpio, err)) return false; }
    else { err = "RPM payload compression not supported (neither xz nor gzip)"; return false; }
    payload.clear();
    if (!cpioFind(cpio, p.member, binary)) { err = std::string(p.member) + " not found in the RPM"; return false; }
    if (licence.empty() && !lic.empty() && !cpioFind(cpio, lic, licence)) licence.clear();
    if (binary.size() < 4 || binary.compare(0, 4, "\x7f" "ELF") != 0) { err = baseName(p.member) + " is not an ELF program"; return false; }
    return true;
}

void installPackage(const std::string& key, const std::string& user, const std::string& source, const std::string& statusFile) {
    Json st = Json::object();
    st["key"] = key;
    st["user"] = user;
    st["source"] = source;
    st["started"] = (long long)time(nullptr);
    const ToolPackage* pkg = findPackage(key);
    const VendorTool* tool = pkg ? findTool(pkg->tool) : nullptr;
    if (!pkg || !tool) { st["state"] = "error"; st["error"] = "unknown_package"; status(statusFile, st); return; }
    st["tool"] = pkg->tool;
    std::string url = pkg->url, sha = pkg->sha256;
    long long size = pkg->size;
#ifdef STA_DEV
    // tests: a local archive built by the test suite
    if (!envStr("STA_PKG_URL").empty()) { url = envStr("STA_PKG_URL"); size = 0; }
    if (!envStr("STA_PKG_SHA").empty()) { sha = envStr("STA_PKG_SHA"); size = 0; }
#endif
    st["version"] = pkg->version;
    st["url"] = source == "upload" ? std::string(pkg->file) : url;
    st["total"] = size;
    logLine("install", std::string(pkg->tool) + " " + key + " " + pkg->version + " requested by " + user + " (licence accepted in the interface), " +
                           (source == "upload" ? "from the uploaded " + std::string(pkg->file) : "from " + url));

    std::string work = std::string(kRootDir) + "/download";
#ifdef STA_DEV
    if (!envStr("STA_ROOT_DIR").empty()) work = envStr("STA_ROOT_DIR") + "/download";
#endif
    mkdir(work.substr(0, work.rfind('/')).c_str(), 0700);
    mkdir(work.c_str(), 0700);
    std::string arch = work + "/package.archive";
    unlink(arch.c_str());
    auto fail = [&](const char* code, const std::string& detail) {
        st["state"] = "error"; st["error"] = code;
        if (!detail.empty()) st["detail"] = detail;
        status(statusFile, st);
        logLine("install", std::string(code) + (detail.empty() ? "" : ": " + detail));
        unlink(arch.c_str());
    };

    if (source == "upload") {
        // the package account wrote it: copy it into the root-only folder, then check the copy
        std::string up = uploadFile(key);
        bool ok = false;
        std::string data = readTextFile(up, &ok);
        unlink(up.c_str());
        if (!ok || data.empty()) { fail("no_upload", up); return; }
        st["bytes"] = (long long)data.size();
        if (!writeFileAtomic(arch, data, 0600)) { fail("write_failed", arch); return; }
    } else {
        std::string curl;
        for (const char* c : {"/usr/bin/curl", "/bin/curl", "/usr/syno/bin/curl", "/usr/local/bin/curl"}) if (access(c, X_OK) == 0) { curl = c; break; }
        if (curl.empty()) { fail("no_curl", ""); return; }
        st["state"] = "downloading";
        status(statusFile, st);
        std::vector<std::string> argv = {curl, "-fsSL", "--max-time", "900", "--retry", "2", "-o", arch};
        if (startsWith(url, "https://")) { argv.push_back("--proto"); argv.push_back("=https"); }
        argv.push_back(url);
        pid_t pid = fork();
        if (pid == 0) {
            int devnull = open("/dev/null", O_RDWR);
            if (devnull >= 0) { dup2(devnull, 0); dup2(devnull, 1); }
            for (int fd = 3; fd < 256; fd++) close(fd);
            std::vector<char*> c;
            for (auto& a : argv) c.push_back(const_cast<char*>(a.c_str()));
            c.push_back(nullptr);
            static char path[] = "PATH=/usr/sbin:/usr/bin:/sbin:/bin";
            char* env[] = {path, nullptr};
            execve(c[0], c.data(), env);
            _exit(127);
        }
        int wst = 0;
        for (;;) {
            pid_t r = waitpid(pid, &wst, WNOHANG);
            if (r == pid) break;
            if (r < 0 && errno != EINTR) break;
            st["bytes"] = std::max(0LL, fileSize(arch));
            status(statusFile, st);
            sleep(1);
        }
        int code = WIFEXITED(wst) ? WEXITSTATUS(wst) : -1;
        if (code != 0) {
            // curl 22: the server answered an HTTP error (Dell's server refuses scripts at times)
            st["canUpload"] = contains(pkg->fetch, "upload");
            fail("download_failed", "curl exit " + std::to_string(code));
            return;
        }
        st["bytes"] = fileSize(arch);
    }
    st["state"] = "verifying";
    status(statusFile, st);
    std::string got = sha256File(arch);
    if (got != sha) {
        fail("checksum_mismatch", "sha256 " + got + ", expected " + sha);
        logLine("install", "REFUSED: archive digest " + got + " does not match the pinned " + sha);
        return;
    }
    st["state"] = "extracting";
    status(statusFile, st);
    std::string bin, lic, err;
    bool ok = extractPackage(arch, *pkg, bin, lic, err);
    unlink(arch.c_str());
    if (!ok) { fail("extract_failed", err); return; }
    std::string dir = toolDir(pkg->tool);
    for (size_t p = 1; p != std::string::npos; p = dir.find('/', p + 1)) mkdir(dir.substr(0, p).c_str(), 0755);
    mkdir(dir.c_str(), 0755);
    std::string target = dir + "/" + tool->bin;
    if (!writeFileAtomic(target, bin, 0755)) { fail("write_failed", target + ": " + strerror(errno)); return; }
    std::string licFile = lic.empty() ? "" : baseName(pkg->licence);
    if (!licFile.empty()) writeFileAtomic(dir + "/" + licFile, lic, 0644);
    Json marker = Json::object();
    marker["by"] = "Storage Adapter for DSM";
    marker["tool"] = pkg->tool;
    marker["package"] = key;
    marker["version"] = pkg->version;
    marker["url"] = source == "upload" ? std::string(pkg->file) : url;
    marker["source"] = source;
    marker["archiveSha256"] = sha;
    marker["binarySha256"] = sha256Hex(bin);
    marker["licenceFile"] = licFile;
    marker["acceptedBy"] = user;
    marker["installed"] = isoLocal(time(nullptr));
    writeFileAtomic(dir + "/.installed-by-storageadapter.json", marker.dump(2) + "\n", 0644);
    int ec = 0;
    std::string out;
    auto check = firstRun(pkg->tool, target);
    if (!check.empty()) out = capture(check, 60, &ec, dir, 1 << 20, true);
    st["state"] = "done";
    st["path"] = target;
    st["check"] = check.empty() ? "skipped" : ec == 0 ? "ok" : "exit " + std::to_string(ec);
    status(statusFile, st);
    logLine("install", std::string(pkg->tool) + " " + pkg->version + " installed at " + target + " (sha256 " + sha256Hex(bin) + "), first run: " + st.get("check").str());
    debugLine("install", std::string(pkg->tool) + " first run: " + out.substr(0, 4000));
}

bool removeTool(const std::string& toolId, std::string& err) {
    const VendorTool* tool = findTool(toolId);
    if (!tool) { err = "unknown_tool"; return false; }
    std::string dir = toolDir(toolId);
    Json marker = readJsonFile(dir + "/.installed-by-storageadapter.json");
    if (!marker.isObject()) { err = "not_installed_by_app"; return false; }
    std::string bin = dir + "/" + tool->bin;
    if (exists(bin) && sha256File(bin) != marker.get("binarySha256").str()) { err = "binary_changed"; return false; }
    unlink(bin.c_str());
    std::string lic = marker.get("licenceFile").str();
    if (lic.empty() && toolId == "storcli") lic = "ThirdPartyLicenseNotice.pdf";   // marker of version 0.1.0-1/2
    if (!lic.empty() && lic.find('/') == std::string::npos) unlink((dir + "/" + lic).c_str());
    unlink((dir + "/.installed-by-storageadapter.json").c_str());
    // the folders it created, only if empty, up to /opt
    const std::string prefix = dir.substr(0, dir.size() - strlen(tool->dir));   // "" on the NAS
    for (std::string d = dir; d.size() > prefix.size() + 4 && d != prefix + "/opt" && d != prefix + "/usr"; d = d.substr(0, d.rfind('/')))
        if (rmdir(d.c_str()) != 0) break;
    logLine("install", toolId + " removed from " + dir);
    return true;
}

}  // namespace sta
