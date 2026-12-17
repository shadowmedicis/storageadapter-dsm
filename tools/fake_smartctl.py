#!/usr/bin/env python3
"""Fake smartctl for development and tests: "smartctl -i -H -A -d megaraid,N /dev/bus/H" for the
SAS disks of the simulated MegaRAID (serials WFK0<N>A7Q, as the fake storcli reports them), and
"-d cciss,N /dev/sgX" for the SATA disks of the simulated HPE P420i (serials KXG0<N+1>ABCD).
Per-disk overrides in ../fake.json: "smart": {"megaraid,2": {"grown": 3, "pending": 1, "health": "..."}}."""
import json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ST = json.load(open(os.path.join(HERE, "..", "fake.json")))
args = sys.argv[1:]
dev = args[args.index("-d") + 1] if "-d" in args else ""
kind, _, n = dev.partition(",")
n = int(n or 0)
o = ST.get("smart", {}).get(dev, {})
print("smartctl 6.5 (build date Sep 26 2022) [x86_64-linux-4.4.302+] (local build)\nCopyright (C) 2002-16, Bruce Allen, Christian Franke, www.smartmontools.org\n")
if kind == "megaraid":
    if n > 3 and not any(x.get("slot") == n for x in ST.get("extraPds", [])):
        print("Smartctl open device: /dev/bus/1 [megaraid_disk_%02d] failed: INQUIRY failed" % n); sys.exit(2)
    temps = [39, 41, 42, 40, 38, 38, 38, 38]
    print(f"""=== START OF INFORMATION SECTION ===
Vendor:               SEAGATE
Product:              ST2400MM0129
Revision:             C003
User Capacity:        2,400,476,553,216 bytes [2.40 TB]
Logical block size:   512 bytes
Rotation Rate:        10000 rpm
Serial number:        WFK0{n}A7Q
Device type:          disk
Transport protocol:   SAS (SPL-3)
SMART support is:     Available - device has SMART capability.

=== START OF READ SMART DATA SECTION ===
SMART Health Status: {o.get('health', 'OK')}

Current Drive Temperature:     {o.get('temp', temps[n % 8])} C
Drive Trip Temperature:        60 C

Accumulated power on time, hours:minutes 28412:31
Manufactured in week 07 of year 2019
Elements in grown defect list: {o.get('grown', 0)}
Non-medium error count:       12
""")
    sys.exit(0)
if kind == "cciss":
    if n > 3:
        print("Smartctl open device: /dev/sg0 [cciss_disk_%02d] failed: No such device" % n); sys.exit(2)
    print(f"""=== START OF INFORMATION SECTION ===
Device Model:     MB2000GCWDA
Serial Number:    KXG0{n + 1}ABCD
Firmware Version: HPGH
User Capacity:    2,000,398,934,016 bytes [2.00 TB]

=== START OF READ SMART DATA SECTION ===
SMART overall-health self-assessment test result: {o.get('health', 'PASSED')}

SMART Attributes Data Structure revision number: 10
Vendor Specific SMART Attributes with Thresholds:
ID# ATTRIBUTE_NAME          FLAG     VALUE WORST THRESH TYPE      UPDATED  WHEN_FAILED RAW_VALUE
  1 Raw_Read_Error_Rate     0x000f   200   200   051    Pre-fail  Always       -       0
  5 Reallocated_Sector_Ct   0x0033   200   200   140    Pre-fail  Always       -       {o.get('grown', 0)}
  9 Power_On_Hours          0x0032   062   062   000    Old_age   Always       -       27840
194 Temperature_Celsius     0x0022   118   104   000    Old_age   Always       -       {o.get('temp', 34)} (Min/Max 21/46)
197 Current_Pending_Sector  0x0032   200   200   000    Old_age   Always       -       {o.get('pending', 0)}
198 Offline_Uncorrectable   0x0030   200   200   000    Old_age   Offline      -       0
199 UDMA_CRC_Error_Count    0x0032   200   200   000    Old_age   Always       -       0
""")
    sys.exit(0)
print("=======> INVALID ARGUMENT TO -d: " + dev); sys.exit(1)
