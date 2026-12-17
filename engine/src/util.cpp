// File, log, process and string helpers (same as UPS Insight and CrystalDiskInfo for DSM).
#include "app.h"

#include <algorithm>
#include <cerrno>
#include <climits>
#include <csignal>
#include <cstdarg>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <poll.h>
#include <sstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace sta {

const char* const kPkg = "storageadapter";
const char* const kPkgVar = "/var/packages/storageadapter/var";
const char* const kPkgTarget = "/var/packages/storageadapter/target";
const char* const kHelperDir = "/run/storageadapter-helper";
const char* const kRootDir = "/run/storageadapter-root";
const char* const kUnitName = "pkg-storageadapter-root.service";

std::string envStr(const char* k) { const char* v = getenv(k); return v ? v : ""; }

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) a++;
    while (b > a && isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
bool startsWith(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }
bool contains(const std::string& s, const std::string& p) { return s.find(p) != std::string::npos; }

double toNum(const std::string& s, double def) {
    std::string t = trim(s);
    if (t.empty()) return def;
    char* end = nullptr;
    double v = strtod(t.c_str(), &end);
    return end == t.c_str() ? def : v;
}

std::string isoLocal(time_t t) {
    struct tm tm;
    localtime_r(&t, &tm);
    char b[32];
    strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &tm);
    return b;
}

std::string fmt(const char* f, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, f);
    int n = vsnprintf(buf, sizeof buf, f, ap);
    va_end(ap);
    if (n < 0) return "";
    if ((size_t)n < sizeof buf) return std::string(buf, (size_t)n);
    std::string big((size_t)n + 1, '\0');
    va_start(ap, f);
    vsnprintf(&big[0], big.size(), f, ap);
    va_end(ap);
    big.resize((size_t)n);
    return big;
}

std::string readTextFile(const std::string& file, bool* ok) {
    std::ifstream f(file, std::ios::binary);
    if (ok) *ok = (bool)f;
    if (!f) return "";
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::string readSmall(const std::string& file) {
    int fd = ::open(file.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) return "";
    std::string out;
    char buf[4096];
    ssize_t n;
    while (out.size() < 65536 && (n = ::read(fd, buf, sizeof buf)) > 0) out.append(buf, (size_t)n);
    ::close(fd);
    return trim(out);
}

Json readJsonFile(const std::string& file) {
    bool ok = false;
    std::string text = readTextFile(file, &ok);
    if (!ok || text.size() > 32 * 1024 * 1024) return Json();
    bool parsed = false;
    Json j = Json::parse(text, &parsed);
    return parsed ? j : Json();
}

bool writeFileAtomic(const std::string& file, const std::string& content, int mode) {
    std::string tmp = file + ".tmp." + std::to_string((long)getpid());
    int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, mode);
    if (fd < 0) return false;
    size_t off = 0;
    while (off < content.size()) {
        ssize_t n = ::write(fd, content.data() + off, content.size() - off);
        if (n < 0) { if (errno == EINTR) continue; ::close(fd); ::unlink(tmp.c_str()); return false; }
        off += (size_t)n;
    }
    ::fchmod(fd, (mode_t)mode);
    ::close(fd);
    if (::rename(tmp.c_str(), file.c_str()) != 0) { ::unlink(tmp.c_str()); return false; }
    return true;
}

static std::string g_logFile, g_debugFile;

void setLogFile(const std::string& file) { g_logFile = file; }

static void appendLine(const std::string& file, const std::string& line) {
    int fd = open(file.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0644);
    if (fd < 0) return;
    if (write(fd, line.data(), line.size()) < 0) {}
    close(fd);
}

static std::string clean(const std::string& m, size_t max) {
    std::string out;
    for (char c : m) out += ((unsigned char)c < 0x20 || c == 0x7f) ? ' ' : c;
    if (out.size() > max) out.resize(max);
    return out;
}

void logLine(const char* who, const std::string& message) {
    if (g_logFile.empty()) return;
    if (fileSize(g_logFile) > 512 * 1024) rename(g_logFile.c_str(), (g_logFile + ".1").c_str());
    appendLine(g_logFile, isoLocal(time(nullptr)) + " [" + who + " " + std::to_string((long)getpid()) + " uid=" +
                              std::to_string((long)geteuid()) + "] " + clean(message, 4000) + "\n");
    debugLine(who, message);
}

void setDebugFile(const std::string& file) { g_debugFile = STA_BETA ? file : std::string(); }
bool debugOn() { return !g_debugFile.empty(); }

void debugLine(const char* who, const std::string& message) {
    if (g_debugFile.empty()) return;
    if (fileSize(g_debugFile) > 2 * 1024 * 1024) {
        for (int i = 2; i >= 1; i--) rename((g_debugFile + "." + std::to_string(i)).c_str(), (g_debugFile + "." + std::to_string(i + 1)).c_str());
        rename(g_debugFile.c_str(), (g_debugFile + ".1").c_str());
    }
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    char ms[24];
    snprintf(ms, sizeof ms, ".%03ld", ts.tv_nsec / 1000000);
    appendLine(g_debugFile, isoLocal(ts.tv_sec) + ms + " [" + who + "] " + clean(message, 16000) + "\n");
}

std::vector<std::string> listDir(const std::string& dir) {
    std::vector<std::string> out;
    DIR* d = opendir(dir.c_str());
    if (!d) return out;
    while (dirent* e = readdir(d)) if (e->d_name[0] != '.') out.push_back(e->d_name);
    closedir(d);
    std::sort(out.begin(), out.end());
    return out;
}

long long fileSize(const std::string& file) {
    struct stat st;
    return stat(file.c_str(), &st) == 0 ? (long long)st.st_size : -1;
}

bool isDir(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
bool exists(const std::string& p) { struct stat st; return lstat(p.c_str(), &st) == 0; }

std::string realPath(const std::string& p) {
    char buf[PATH_MAX];
    return realpath(p.c_str(), buf) ? std::string(buf) : std::string();
}

bool pidAlive(long pid) { return pid > 1 && (kill((pid_t)pid, 0) == 0 || errno == EPERM); }

long packageUid() {
    std::ifstream f("/etc/passwd");
    for (std::string l; std::getline(f, l);) {
        if (!startsWith(l, std::string("sc-") + kPkg + ":")) continue;
        std::stringstream ss(l);
        std::string name, x, uid;
        std::getline(ss, name, ':');
        std::getline(ss, x, ':');
        std::getline(ss, uid, ':');
        return atol(uid.c_str());
    }
    return -1;
}

std::string capture(const std::vector<std::string>& argv, int timeoutS, int* exitCode, const std::string& cwd, size_t maxBytes, bool clearEnv) {
    if (exitCode) *exitCode = 127;
    if (argv.empty() || access(argv[0].c_str(), X_OK) != 0) return "(" + (argv.empty() ? std::string("?") : argv[0]) + " not found)\n";
    int fds[2];
    if (pipe(fds) != 0) return "(pipe failed)\n";
    pid_t pid = fork();
    if (pid < 0) { close(fds[0]); close(fds[1]); return "(fork failed)\n"; }
    if (pid == 0) {
        close(fds[0]);
        dup2(fds[1], 1);
        dup2(fds[1], 2);
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) dup2(devnull, 0);
        for (int fd = 3; fd < 256; fd++) if (fd != fds[1]) close(fd);
        if (!cwd.empty() && chdir(cwd.c_str()) != 0) _exit(126);
        setpgid(0, 0);
        std::vector<char*> c;
        for (auto& a : argv) c.push_back(const_cast<char*>(a.c_str()));
        c.push_back(nullptr);
        if (clearEnv) {
            static char path[] = "PATH=/usr/sbin:/usr/bin:/sbin:/bin";
            static char lang[] = "LANG=C";
            char* env[] = {path, lang, nullptr};
            execve(c[0], c.data(), env);
        } else {
            execv(c[0], c.data());
        }
        _exit(127);
    }
    close(fds[1]);
    std::string out;
    char buf[8192];
    time_t deadline = time(nullptr) + timeoutS;
    bool killed = false;
    for (;;) {
        struct pollfd p = {fds[0], POLLIN, 0};
        int left = (int)(deadline - time(nullptr));
        if (left <= 0) { kill(-pid, SIGKILL); kill(pid, SIGKILL); killed = true; break; }
        int r = poll(&p, 1, left * 1000);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) continue;
        ssize_t n = read(fds[0], buf, sizeof buf);
        if (n <= 0) break;
        if (out.size() < maxBytes) out.append(buf, (size_t)std::min<ssize_t>(n, (ssize_t)(maxBytes - out.size())));
    }
    close(fds[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    if (exitCode) *exitCode = killed ? -2 : WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    if (killed) out += "\n(timeout after " + std::to_string(timeoutS) + " s)\n";
    return out;
}

// kernel log records worth reading: storage drivers, SAS transport, PCIe errors (AER)
bool kmsgInteresting(const std::string& m) {
    std::string l = lower(m);
    for (const char* k : {"mpt2sas", "mpt3sas", "megaraid", "mpi3mr", "mptsas", "mptbase", "sas: ", "scsi host", "end_device", "aacraid", "hpsa",
                          "smartpqi", "arcmsr", "pcie bus error", "aer:"})
        if (contains(l, k)) return true;
    return false;
}

}  // namespace sta
