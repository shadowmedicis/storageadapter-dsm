#!/bin/sh
# Storage Adapter for DSM: start, stop and status of the monitor.
#
# DSM 7 runs this script under the package account (sc-storageadapter). The monitor runs under that
# account too: it reads sysfs (ports, counters, PCIe link) by itself, and asks the root helper
# (pkg-storageadapter-root.service, enabled once by the administrator) for storcli reads and the
# kernel log. Without the helper it keeps working on sysfs alone; the interface explains how to
# enable it. The monitor takes a lock in its data folder, so two can never run at the same time.
# Nothing here changes a card, a disk or DSM's storage configuration.

PKG="/var/packages/storageadapter"
BIN="${PKG}/target/bin/sta"
VAR="${PKG}/var"
PIDF="${VAR}/run/monitor.pid"
LOG="${VAR}/sta.log"

note() { echo "$(date '+%Y-%m-%d %H:%M:%S') [package $$ uid=$(id -u)] $*" >> "${LOG}" 2>/dev/null; }

running() {
    pid="$(cat "${PIDF}" 2>/dev/null)"
    [ -n "${pid}" ] && kill -0 "${pid}" 2>/dev/null
}

case "$1" in
    start)
        running && exit 0
        mkdir -p "${VAR}"
        note "start: monitor under $(id -un 2>/dev/null || id -u)"
        if command -v setsid >/dev/null 2>&1; then
            setsid "${BIN}" monitor --var "${VAR}" </dev/null >/dev/null 2>&1 &
        else
            nohup "${BIN}" monitor --var "${VAR}" </dev/null >/dev/null 2>&1 &
        fi
        exit 0
        ;;
    stop)
        if running; then
            pid="$(cat "${PIDF}")"
            kill -TERM "${pid}" 2>/dev/null
            for i in 1 2 3 4 5 6 7 8 9 10; do
                kill -0 "${pid}" 2>/dev/null || break
                sleep 1
            done
            kill -KILL "${pid}" 2>/dev/null
            note "stop: monitor ${pid} stopped"
        fi
        exit 0
        ;;
    status)
        # the package counts as running once started: when the monitor is down, the interface says so
        # and offers the diagnostic file (DSM would not open the application of a "stopped" package)
        exit 0
        ;;
    log)
        echo "${LOG}"
        exit 0
        ;;
    *)
        exit 1
        ;;
esac
