// `sta root`: the one root entry point, run by a DSM Task Scheduler task (user root, event Boot-up)
// that the administrator creates once, with the same command line as UPS Insight:
//   B=/var/packages/storageadapter/target/bin/sta; C=/run/storageadapter-task.sta; cp $B $C && chmod 700 $C &&
//   if grep -qx "# sta-sha256: $(sha256sum $C | cut -c1-64)" <the package's root-owned unit>; then $C root; ...
// The line copies the program to a root-only file before checking its fingerprint, so the package
// account cannot swap it between the check and the run.
//
// It starts the root helper's systemd unit (pkg-storageadapter-root.service, installed by DSM with
// the package, owned by root) and enables it at boot. The unit itself checks the fingerprint again
// before it runs the helper, from its own root-only copy, and restarts it after package upgrades.
// So the task is needed once; at each boot it only starts the unit again, which does no harm.
// It prints one OK or ERR line, shown by Task Scheduler › Action › View result, and logs to sta.log.
#include "app.h"

#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

namespace sta {

namespace {

int sh(const std::string& cmd) {   // fixed commands only: no input from outside reaches the shell
    int r = system(cmd.c_str());
    return r == -1 ? -1 : WEXITSTATUS(r);
}

}  // namespace

int runRootCmd() {
    const std::string var = kPkgVar, unit = kUnitName;
    setLogFile(var + "/sta.log");
    if (geteuid() != 0) {
        printf("ERR run it as root: DSM Task Scheduler, task user root\n");
        return 1;
    }
    struct stat st;
    if (stat(var.c_str(), &st) == 0) {   // in case this run created the log: it stays the package's
        std::string log = var + "/sta.log";
        if (lchown(log.c_str(), st.st_uid, st.st_gid) != 0) {}
    }
    logLine("root", "run by DSM Task Scheduler");
    if (!exists("/usr/local/lib/systemd/system/" + unit)) {
        logLine("root", "not started: " + unit + " is not installed (package missing or stopped?)");
        printf("ERR %s is not installed: is Storage Adapter installed?\n", unit.c_str());
        return 1;
    }
    sh("systemctl daemon-reload >/dev/null 2>&1");
    bool enabled = sh("systemctl enable " + unit + " >/dev/null 2>&1") == 0;
    sh("systemctl start " + unit + " >/dev/null 2>&1");
    bool up = false;
    for (int i = 0; i < 40 && !up; i++) {   // the unit copies and checks the program first
        up = sh("systemctl is-active --quiet " + unit) == 0 && exists(helperSocket());
        if (!up) usleep(250 * 1000);
    }
    if (!up) {
        logLine("root", "the root helper did not start: see systemctl status " + unit);
        printf("ERR the root helper did not start: systemctl status %s\n", unit.c_str());
        return 1;
    }
    logLine("root", std::string("root helper running") + (enabled ? ", enabled at boot" : ", NOT enabled at boot (the boot-up task starts it)"));
    printf("OK Storage Adapter root helper running%s; details in sta.log\n", enabled ? ", enabled at boot" : "");
    return 0;
}

}  // namespace sta
