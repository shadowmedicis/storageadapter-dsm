#!/usr/bin/env python3
"""Fake storcli64 for development and tests: answers the read-only queries Storage Adapter
uses ("... J nolog") for the two simulated cards of tools/fake_hw.py, in the JSON layout of
StorCLI 007.27xx (key names from public storcli outputs and the node-exporter collector).
It reads ../fake.json next to its own folder (the helper clears the environment)."""
import json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ST = json.load(open(os.path.join(HERE, "..", "fake.json")))
if ST.get("delay"):   # a slow controller, so a test can stop the helper in the middle of a read
    import time; time.sleep(ST["delay"])
CLI = "007.2703.0000.0000 Jul 03, 2023"


def out(ctl, data, status="Success", desc="None"):
    cs = {"CLI Version": CLI, "Operating system": "Linux 5.10.55+", "Status Code": 0 if status == "Success" else 255, "Status": status,
          "Description": desc}
    if ctl is not None:
        cs["Controller"] = ctl
    r = {"Controllers": [{"Command Status": cs}]}
    if data is not None:
        r["Controllers"][0]["Response Data"] = data
    print(json.dumps(r, indent=1))
    sys.exit(0 if status == "Success" else 255)


args = [a for a in sys.argv[1:] if a not in ("J", "nolog")]
if args == ["-v"] or not args:
    print("StorCli SAS Customization Utility Ver " + CLI); sys.exit(0)
if args == ["show"]:
    out(None, {"Number of Controllers": 2, "Host Name": "nas", "Operating System ": "Linux 5.10.55+",
               "System Overview": [{"Ctl": 1, "Model": "AVAGOMegaRAIDSAS9361-8i", "Ports": 8, "PDs": 4, "DGs": 1, "DNOpt": 0, "VDs": 1,
                                    "VNOpt": 0, "BBU": "Opt", "sPR": "On", "DS": "1&2", "EHS": "Y", "ASOs": 3, "Hlth": "Opt"}],
               "IT System Overview": [{"Ctl": 0, "Model": "SAS9300-8i", "AdapterType": "SAS3008(C0)", "VendId": "0x1000",
                                       "DevId": "0x97", "SubVendId": "0x1000", "SubDevId": "0x30e0", "PCI Address": "00:01:00:00"}]})

c = args[0]
if not c.startswith("/c"):
    out(None, None, "Failure", "Invalid command")
parts = c[2:].split("/")
ctl = int(parts[0])
sub = parts[1:]
rest = args[1:]
if ctl not in (0, 1):
    out(ctl, None, "Failure", "Controller %d not found" % ctl)
temp = ST["temps"][str(ctl)]


def log_action(text):
    with open(os.path.join(HERE, "..", "actions.log"), "a") as f:
        f.write(text + "\n")


# the only writes: locate LEDs and the alarm
if rest[:1] in (["start"], ["stop"]) and rest[1:] == ["locate"]:
    log_action(f"storcli {c} {rest[0]} locate")
    out(ctl, {"Status": "Success"} if ctl else None)
if rest == ["set", "alarm=silence"] and not sub:
    if ctl == 0:
        out(0, None, "Failure", "Un-supported command")
    log_action(f"storcli {c} set alarm=silence")
    out(1, {"Ctrl_Prop": "Alarm", "Value": "Silence"})
# enclosures: the HBA sits behind an expander backplane with an SES processor (fans, power
# supplies, a temperature sensor); the MegaRAID only has its virtual SGPIO enclosure
if sub == ["eall"] and rest == ["show", "all"]:
    with open(os.path.join(HERE, "..", "calls.log"), "a") as f:
        f.write(f"/c{ctl} eall\n")
    if ctl == 0:
        if not ST.get("backplane", True):   # plain cables to the disks: what a real 9300-16i answers
            print(json.dumps({"Controllers": [{"Command Status": {"CLI Version": CLI, "Operating system": "Linux 4.4.302+", "Controller": ctl,
                  "Status": "Failure", "Description": "None", "Detailed Status": [{"Ctrl": ctl, "EID": 0, "Status": "Failed", "ErrCd": 255,
                  "ErrMsg": "Enclosure not found"}]}}]}, indent=1))
            sys.exit(255)
        fans = [ST.get("fan%d" % i, "OK") for i in range(3)]
        out(0, {"Enclosure /c0/e2  :": {
            "Information": {"Device ID": 2, "Position": 1, "Connector Name": "C0 & C1", "Enclosure Type": "SES", "Status": "OK",
                            "Number of Slots": 8, "Number of Physical Drives": 6, "Connector Width": 4},
            "Properties": [{"EID": 2, "State": "OK", "Slots": 8, "PD": 6, "PS": 2, "Fans": 3, "TSs": 1, "Alms": 0, "SIM": 1,
                            "Port#": "C0 & C1", "ProdID": "BPN-SAS3-826EL1", "VendorSpecific": "x36-254.15.0.0"}],
            "Fan Status": [{"Fans": i, "Status": s, "Speed": "0 RPM" if s != "OK" else f"{5100 + 120 * i} RPM"} for i, s in enumerate(fans)],
            "Power Supply Status": [{"PSs": 0, "Status": ST.get("psu0", "OK")}, {"PSs": 1, "Status": "OK"}],
            "Temperature Sensor Status": [{"TSs": 0, "Status": "OK", "Temp": ST.get("bpTemp", 31)}]}})
    out(1, {"Enclosure /c1/e252  :": {
        "Properties": [{"EID": 252, "State": "OK", "Slots": 8, "PD": 4, "PS": 0, "Fans": 0, "TSs": 0, "Alms": 0, "SIM": 1,
                        "Port#": "-", "ProdID": "SGPIO", "VendorSpecific": " "}]}})

if ctl == 0:   # HBA in IT mode
    if rest == ["show", "all"] and not sub:
        out(0, {"Basics": {"Controller": 0, "Adapter Type": "SAS3008(C0)", "Model": "SAS9300-8i", "Serial Number": "SP52814467",
                           "Current System Date/time": "", "Concurrent commands supported": 9856, "SAS Address": "500605b00a1b2c00",
                           "PCI Address": "00:01:00:00"},
                "Version": {"Firmware Version": "16.00.10.00", "Bios Version": "08.37.00.00_18.00.00.00", "NVDATA Version": "14.01.00.07",
                            "Driver Name": "mpt3sas", "Driver Version": "35.00.00.00"},
                "PCI Version": {"Vendor Id": 4096, "Device Id": 151, "SubVendor Id": 4096, "SubDevice Id": 12512, "Host Interface": "PCIE",
                                "Device Interface": "SAS-12G", "Bus Number": 1, "Device Number": 0, "Function Number": 0, "Domain ID": 0},
                "Bus": {"Vendor Id": 4096, "Device Id": 151, "SubVendor Id": 4096, "SubDevice Id": 12512, "Host Interface": "PCIE",
                        "Device Interface": "SAS-12G", "Bus Number": 1, "Device Number": 0, "Function Number": 0, "Domain ID": 0},
                "Pending Images in Flash": {"Image name": "No pending images"},
                "Status": {"Controller Status": "OK", "Memory Correctable Errors": 0, "Memory Uncorrectable Errors": 0},
                "Supported Adapter Operations": {"Alarm Control": "No", "Cluster Support": "No"},
                "HwCfg": {"ChipRevision": " C0", "BatteryFRU": "N/A", "Front End Port Count": 0, "Backend Port Count": 8, "Serial Debugger": "Absent",
                          "NVRAM Size": "0KB", "Flash Size": "16MB", "On Board Memory Size": "0MB", "On Board Expander": "Absent",
                          "Temperature Sensor for ROC": "Present", "Temperature Sensor for Controller": "Absent", "Current Size of CacheCade (GB)": 0,
                          "ROC temperature(Degree Celsius)": temp},
                "Physical Device Information": {"Drive /c0/e0/s0": [{"EID:Slt": "0:0", "DID": 9, "State": "-", "DG": "-", "Size": "7.276 TB",
                                                                       "Intf": "SATA", "Med": "HDD", "SED": "N", "PI": "N", "SeSz": "512B",
                                                                       "Model": "WDC WD80EFZZ-68BTXN0", "Sp": "U", "Type": "-"}]}})
    if rest == ["show", "temperature"]:
        out(0, {"Controller Properties": [{"Ctrl_Prop": "ROC temperature(Degree Celsius)", "Value": str(temp)}]})
    out(0, None, "Failure", "Un-supported command")

# ---- MegaRAID 9361-8i
pd_states = ["Onln", "Onln", ST.get("pd2State", "Onln"), "Onln"]
pds = [{"EID:Slt": f"252:{i}", "DID": i, "State": pd_states[i], "DG": 0, "Size": "2.181 TB", "Intf": "SAS", "Med": "HDD", "SED": "N",
        "PI": "N", "SeSz": "512B", "Model": "ST2400MM0129    ", "Sp": "U", "Type": "-"} for i in range(4)]
vd_pds = list(pds)
# extra drives: hot spares ("GHS"/"DHS") and drives of a foreign configuration (DG "F")
for x in ST.get("extraPds", []):
    pds.append({"EID:Slt": f"252:{x['slot']}", "DID": x["slot"], "State": x.get("state", "UGood"), "DG": x.get("dg", "-"), "Size": "2.181 TB",
                "Intf": "SAS", "Med": "HDD", "SED": "N", "PI": "N", "SeSz": "512B", "Model": "ST2400MM0129    ", "Sp": "U", "Type": "-"})
vd = {"DG/VD": "0/0", "TYPE": "RAID5", "State": ST.get("vdState", "Optl"), "Access": "RW", "Consist": "Yes", "Cache": "RWBD", "Cac": "-",
      "sCC": "ON", "Size": "6.544 TB", "Name": "Volume0"}
if not sub and rest == ["show", "all"]:
    out(1, {"Basics": {"Controller": 1, "Model": "AVAGO MegaRAID SAS 9361-8i", "Serial Number": "SK84203617", "Current Controller Date/Time": "",
                       "SAS Address": "500605b00e4c9f20", "PCI Address": "00:02:00:00", "Mfg Date": "02/14/19", "Revision No": "03002"},
            "Version": {"Firmware Package Build": "24.21.0-0159", "Firmware Version": "4.680.00-8527", "Bios Version": "6.36.00.3_4.19.08.00_0x06180203",
                        "Ctrl-R Version": "5.19-0603", "NVDATA Version": "3.1705.00-0020", "Driver Name": "megaraid_sas", "Driver Version": "07.719.03.00"},
            "Bus": {"Vendor Id": 4096, "Device Id": 93, "SubVendor Id": 4096, "SubDevice Id": 37729, "Host Interface": "PCI-E",
                    "Device Interface": "SAS-12G", "Bus Number": 2, "Device Number": 0, "Function Number": 0, "Domain ID": 0},
            "Status": {"Controller Status": ST.get("ctlStatus") or ("Optimal" if ST.get("vdState", "Optl") == "Optl" and not any(x.get("dg") == "F" for x in ST.get("extraPds", [])) else "Needs Attention"), "Memory Correctable Errors": 0,
                       "Memory Uncorrectable Errors": 0, "ECC Bucket Count": 0, "Any Offline VD Cache Preserved": "No", "BBU Status": 0},
            "HwCfg": {"ChipRevision": " C0", "BatteryFRU": "N/A", "Front End Port Count": 0, "Backend Port Count": 8, "BBU": "Present",
                      "Alarm": "Absent", "NVRAM Size": "32KB", "Flash Size": "16MB", "On Board Memory Size": "1024MB", "CacheVault Flash Size": "4.0 GB",
                      "On Board Expander": "Absent", "Temperature Sensor for ROC": "Present", "Temperature Sensor for Controller": "Absent",
                      "ROC temperature(Degree Celsius)": temp},
            "Virtual Drives": 1, "VD LIST": [vd], "Physical Drives": 4, "PD LIST": pds,
            "Cachevault_Info": [{"Model": "CVPM02", "State": ST.get("cvState", "Optimal"), "Temp": "31C", "Mode": "-", "MfgDate": "2019/02/11"}]})
if not sub and rest == ["show", "temperature"]:
    out(1, {"Controller Properties": [{"Ctrl_Prop": "ROC temperature(Degree Celsius)", "Value": str(temp)}]})
if sub == ["vall"] and rest == ["show", "all"]:
    out(1, {"/c1/v0": [vd], "PDs for VD 0": vd_pds,
            "VD0 Properties": {"Strip Size": "256 KB", "Number of Blocks": 15622633472, "VD has Emulated PD": "No", "Span Depth": 1,
                               "Number of Drives Per Span": 4, "Write Cache(initial setting)": "WriteBack", "Disk Cache Policy": "Disk's Default",
                               "Encryption": "None", "Data Protection": "Disabled", "Active Operations": "None", "Exposed to OS": "Yes",
                               "OS Drive Name": "/dev/sdg", "Creation Date": "11-02-2024", "Creation Time": "09:12:44 AM",
                               "Emulation type": "default", "Cachebypass size": "Cachebypass-64k", "Is LD Ready for OS Requests": "Yes",
                               "SCSI NAA Id": "600605b00e4c9f202d2b6b1a0c8e5f31"}})
if sub == ["eall", "sall"] and rest == ["show", "all"]:
    d = {}
    temps = ST.get("pdTemps", [39, 41, 42, 40, 38, 38, 38, 38])
    other = [0, 0, 1, 0, 0, 0, 0, 0]
    for i, p in enumerate(pds):
        k = f"Drive /c1/e252/s{i}"
        d[k] = [p]
        d[k + " - Detailed Information"] = {
            k + " State": {"Shield Counter": 0, "Media Error Count": ST.get("media", {}).get(str(i), 0), "Other Error Count": other[i], "Drive Temperature": f" {temps[i]}C ({temps[i] * 1.8 + 32:.2f} F)",
                           "Predictive Failure Count": 0, "S.M.A.R.T alert flagged by drive": "No"},
            k + " Device attributes": {"SN": f"WFK0{i}A7Q", "Manufacturer Id": "SEAGATE ", "Model Number": "ST2400MM0129    ",
                                       "NAND Vendor": "NA", "WWN": f"5000C500A1B2C3D{i}", "Firmware Revision": "C003", "Raw size": "2.182 TB",
                                       "Coerced size": "2.181 TB", "Device Speed": "12.0Gb/s", "Link Speed": "12.0Gb/s", "Write Cache": "Disabled",
                                       "Logical Sector Size": "512B", "Physical Sector Size": "4 KB", "Connector Name": "C0.0 x1"},
            k + " Policies/Settings": {"Drive position": f"DriveGroup:0, Span:0, Row:{i}", "Enclosure position": "1", "Connected Port Number": f"{i}(path0) "}}
        if p["EID:Slt"] != f"252:{i}":   # extra drives: their own slot number
            n = p["EID:Slt"].split(":")[1]
            d[f"Drive /c1/e252/s{n}"] = d.pop(k)
            d[f"Drive /c1/e252/s{n} - Detailed Information"] = {kk.replace(k, f"Drive /c1/e252/s{n}"): vv for kk, vv in d.pop(k + " - Detailed Information").items()}
    out(1, d)
if sub == ["cv"] and rest == ["show", "all"]:
    out(1, {"Cachevault_Info": [{"Property": "Type", "Value": "CVPM02"}, {"Property": "Temperature", "Value": "31 C"},
                                {"Property": "State", "Value": ST.get("cvState", "Optimal")}],
            "Firmware_Status": [{"Property": "NVCache State", "Value": "OK"}, {"Property": "Replacement required", "Value": "No"},
                                {"Property": "No space to cache offload", "Value": "No"}, {"Property": "Module microcode update required", "Value": "No"}],
            "GasGaugeStatus": [{"Property": "Pack Energy", "Value": "294 J"}, {"Property": "Capacitance", "Value": "96 %"},
                               {"Property": "Remaining Reserve Space", "Value": "0"}],
            "Design_Info": [{"Property": "Date of Manufacture", "Value": "11/02/2019"}, {"Property": "Serial Number", "Value": "21497"},
                            {"Property": "Manufacture Name", "Value": "LSI"}, {"Property": "Design Capacity", "Value": "288 J"}],
            "Properties": [{"Property": "Auto Learn Period", "Value": "27d (2412000 seconds)"},
                           {"Property": "Next Learn time", "Value": "2027/01/02  02:00:00 (820548000 seconds)"},
                           {"Property": "Learn Delay Interval", "Value": "0 hour(s)"}, {"Property": "Auto-Learn Mode", "Value": "Transparent"}]})
if not sub and rest[:2] == ["show", "events"]:
    # text, as storcli prints it (no JSON for events)
    print(f"CLI Version = {CLI}\nOperating system = Linux 5.10.55+\nController = 1\nStatus = Success\nDescription = None\n\n")
    for ev in ST.get("events", [{"seq": 0x4a50, "cls": 0, "desc": "Patrol Read started", "time": "Mon Dec 14 03:00:02 2026"},
                                {"seq": 0x4a51, "cls": 1, "desc": "Command timeout on PD 02(e0xfc/s2) Path 5000c500a1b2c3d2, CDB: 2a 00 1b 4c 33 80 00 01 00 00",
                                 "time": "Mon Dec 14 03:00:05 2026"}]):
        print(f"\nseqNum: 0x{ev['seq']:08x}\nTime: {ev.get('time', 'Mon Dec 14 10:00:00 2026')}\n\nCode: 0x00000071\nClass: {ev['cls']}\nLocale: 0x02\n"
              f"Event Description: {ev['desc']}\nEvent Data:\n===========\nNone\n")
    sys.exit(0)
if sub == ["bbu"]:
    out(1, None, "Failure", "use /cx/cv")
if not sub and rest == ["show", "patrolread"]:
    pr = ST.get("patrol", 0)
    out(1, {"Controller Properties": [{"Ctrl_Prop": "PR Mode", "Value": "Auto"}, {"Ctrl_Prop": "PR Execution Delay", "Value": "168 hours"},
                                      {"Ctrl_Prop": "PR iterations completed", "Value": "52"},
                                      {"Ctrl_Prop": "PR Next Start time", "Value": "12/21/2026, 03:00:00"},
                                      {"Ctrl_Prop": "PR on SSD", "Value": "Disabled"},
                                      {"Ctrl_Prop": "PR Current State", "Value": f"Active {pr}" if pr else "Stopped"},
                                      {"Ctrl_Prop": "PR Rate", "Value": "30"}]})
if not sub and rest == ["show", "cc"]:
    out(1, {"Controller Properties": [{"Ctrl_Prop": "CC Operation Mode", "Value": "Sequential"},
                                      {"Ctrl_Prop": "CC Execution Delay", "Value": "168 hours"},
                                      {"Ctrl_Prop": "CC Next Starttime", "Value": "12/19/2026, 04:00:00"},
                                      {"Ctrl_Prop": "CC Current State", "Value": "Stopped"},
                                      {"Ctrl_Prop": "CC Number of iterations", "Value": "58"},
                                      {"Ctrl_Prop": "CC Number of VD completed", "Value": "1"},
                                      {"Ctrl_Prop": "CC Excluded VDs", "Value": "None"}]})
out(1, None, "Failure", "Un-supported command")
