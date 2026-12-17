#!/bin/sh
# Renders every screen of the interface with simulated cards and demo data. Runs inside docker/uitest.Dockerfile.
#   docker run --rm -v "$PWD":/src sta-dsm-uitest sh tools/screenshots.sh [outdir]
set -e
OUT=${1:-/src/build/screenshots}
mkdir -p "$OUT"
make -C /src/engine BUILD=/tmp/b DEV=1 -j8 >/dev/null
python3 /src/tools/dev_server.py /tmp/b/sta 8766 ${SCENARIO:+--scenario $SCENARIO} &
SERVER=$!
sleep 6
shot() {
  chromium --headless=new --no-sandbox --disable-gpu --hide-scrollbars --window-size=1352,${3:-874} \
    --virtual-time-budget=8000 --screenshot="$OUT/$1.png" "http://localhost:${PORT:-8766}/?$2" >/dev/null 2>&1
  echo "  $OUT/$1.png"
}
rshot() {
  chromium --headless=new --no-sandbox --disable-gpu --hide-scrollbars --window-size=1352,${3:-874} \
    --screenshot="$OUT/$1.png" "http://localhost:${PORT:-8766}/?$2" >/dev/null 2>&1
  echo "  $OUT/$1.png"
}
for L in fre enu; do
  shot "$L-1-overview" "lang=$L&view=overview"
  shot "$L-2-ports" "lang=$L&view=ports&h=1300" 1370
  shot "$L-3-raid" "lang=$L&view=raid&h=1250" 1320
  shot "$L-4-alerts" "lang=$L&view=alerts&h=960" 1030
  shot "$L-5-firmware" "lang=$L&view=firmware"
  shot "$L-6-rules" "lang=$L&view=settings&tab=rules"
  shot "$L-7-sources" "lang=$L&view=settings&tab=sources&h=1500" 1570
  shot "$L-8-install" "lang=$L&view=settings&tab=sources&install=1"
done
shot fre-9-nohelper "lang=fre&view=overview&nohelper=1"
shot fre-15-root-off "lang=fre&view=settings&tab=root&nohelper=1"
shot fre-19-stale "lang=fre&view=overview&build=0.1.0-1"
kill $SERVER 2>/dev/null || true
# HPE, Microchip, Areca and Dell cards whose tools are not installed yet: one button installs them in turn
python3 /src/tools/dev_server.py /tmp/b/sta 8767 --scenario vendors --missing storcli,ssacli,arcconf &
SERVER=$!
sleep 6
for L in fre enu; do
  PORT=8767 shot "$L-10-vendors-overview" "lang=$L&view=overview"
  PORT=8767 shot "$L-11-vendors-sources" "lang=$L&view=settings&tab=sources&h=1700" 1770
done
kill $SERVER 2>/dev/null || true
# the first real box: a 9300-16i (two chips on one board), helper running but not enabled at boot
# its cables, as chosen by the user: Mini-SAS HD on the card to Mini-SAS SFF-8087 on a passive backplane
python3 /src/tools/dev_server.py /tmp/b/sta 8768 --scenario nas918 --unit-disabled \
  --cables '{"0000:03:00.0|C0": "bp8087", "0000:03:00.0|C1": "bp8087", "0000:05:00.0|C2": "bp8087", "0000:05:00.0|C3": "bp8087"}' &
SERVER=$!
sleep 6
for L in fre enu; do
  PORT=8768 shot "$L-13-board-boot" "lang=$L&view=overview"
  PORT=8768 shot "$L-14-root" "lang=$L&view=settings&tab=root"
  PORT=8768 shot "$L-16-board-ports" "lang=$L&view=ports"
  # live bandwidth: needs two readings 2 s apart in real time, so no virtual time here
  PORT=8768 rshot "$L-17-live-overview" "lang=$L&view=overview&h=1000&wait=7000" 1070
  PORT=8768 rshot "$L-18-live-ports" "lang=$L&view=ports&h=1000&wait=7000" 1070
done
kill $SERVER 2>/dev/null || true
