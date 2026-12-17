// sta — Storage Adapter for Synology DSM.
//   sta monitor --var DIR [--once]   monitoring, as the package account (start-stop-status)
//   sta helper                       root helper (systemd unit pkg-storageadapter-root.service)
//   sta dump                         everything the kernel and storcli say about the adapters
//   sta cgi                          web API (DSM runs it as api.cgi)
//   sta extract ARCHIVE KEY OUT      development: extract a vendor tool from its archive
//   sta version
#include "app.h"

#include <cstdio>
#include <cstring>

using namespace sta;

static int usage() {
    fprintf(stderr,
            "Storage Adapter for DSM %s\n"
            "usage: sta monitor --var DIR [--once]\n"
            "       sta helper                 (root, from systemd)\n"
            "       sta root                   (root, from the DSM Task Scheduler boot-up task)\n"
            "       sta dump\n"
            "       sta cgi\n"
            "       sta version\n",
            STA_PACKAGE_VERSION);
    return 2;
}

int main(int argc, char** argv) {
    std::string self = argv[0] ? argv[0] : "";
    if (self.size() >= 4 && self.compare(self.size() - 4, 4, ".cgi") == 0) return runCgi();
    if (argc < 2) return usage();
    std::string cmd = argv[1];
    if (cmd == "version") { printf("%s%s\n", STA_PACKAGE_VERSION, STA_BETA ? " (beta)" : ""); return 0; }
    if (cmd == "cgi") return runCgi();
    if (cmd == "helper") return runHelper(argc - 1, argv + 1);
    if (cmd == "dump") return runDump();
    if (cmd == "root") return runRootCmd();
    if (cmd == "extract" && argc == 5) {   // sta extract <archive> <package key> <output>: checks an archive's layout
        std::string bin, lic, err;
        const ToolPackage* p = findPackage(argv[3]);
        if (!p) { fprintf(stderr, "unknown package %s\n", argv[3]); return 1; }
        if (!extractPackage(argv[2], *p, bin, lic, err)) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
        if (!writeFileAtomic(argv[4], bin, 0755)) { perror(argv[4]); return 1; }
        printf("%zu bytes, sha256 %s, licence %zu bytes\n", bin.size(), sha256Hex(bin).c_str(), lic.size());
        return 0;
    }
    if (cmd == "monitor") {
        std::string var;
        bool once = false;
        for (int i = 2; i < argc; i++) {
            std::string a = argv[i];
            if (a == "--var" && i + 1 < argc) var = argv[++i];
            else if (a == "--once") once = true;
            else return usage();
        }
        return var.empty() ? usage() : runMonitor(var, once);
    }
    return usage();
}
