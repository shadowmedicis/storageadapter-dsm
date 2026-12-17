#!/usr/bin/env python3
"""Fake ssacli (HPE), arcconf (Microchip/Adaptec) and cli64 (Areca) for development and tests.
The program answers as the tool it is named after, for the cards of fake_hw.py's "vendors"
scenario, in the text layouts of ssacli 6.x, arcconf 4.x and cli64 1.x as published in their
manuals and in monitoring plugins. It reads ../fake.json next to its folder (the helper
clears the environment): temperatures and the states a test sets."""
import json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ST = json.load(open(os.path.join(HERE, "..", "fake.json")))
TOOL = os.path.basename(sys.argv[0])
A = sys.argv[1:]
T = ST.get("temps", {})


def ssacli():
    if "modify" in A and any(a.startswith("led=") for a in A):   # locate LED of a drive
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "actions.log"), "a") as f:
            f.write("ssacli " + " ".join(A) + "\n")
        print("")
        return 0
    ctl = """
Smart Array P420i in Slot 0 (Embedded)
   Bus Interface: PCI
   Slot: 0
   Serial Number: 001438031A8B2F0
   Cache Serial Number: PBKUC0BRH6V822
   RAID 6 (ADG) Status: Enabled
   Controller Status: OK
   Hardware Revision: B
   Firmware Version: 8.32
   Rebuild Priority: Medium
   Expand Priority: Medium
   Controller Temperature (C): {ct}
   Cache Module Temperature (C): 41
   Capacitor Temperature  (C): 29
   Number of Ports: 2 Internal only
   Driver Name: hpsa
   Driver Version: 3.4.20
   PCI Address (Domain:Bus:Device.Function): 0000:04:00.0
   Host Serial Number: CZJ3340ABC
   Cache Status: OK
   Cache Ratio: 10% Read / 90% Write
   Drive Write Cache: Disabled
   Total Cache Size: 1.0
   Total Cache Memory Available: 0.8
   No-Battery Write Cache: Disabled
   Cache Backup Power Source: Capacitors
   Battery/Capacitor Count: 1
   Battery/Capacitor Status: {cap}
   SATA NCQ Supported: True
   Controller Mode: RAID
""".format(ct=T.get("hpe", 72), cap=ST.get("hpeCap", "OK"))
    if A[:4] == ["ctrl", "all", "show", "detail"]:
        print(ctl); return 0
    if A[:2] == ["ctrl", "slot=0"] and A[2:] == ["show", "config", "detail"]:
        pd = []
        for i, (bay, st) in enumerate([(1, "OK"), (2, ST.get("hpePd2", "OK")), (3, "OK"), (4, "OK")]):
            pd.append(f"""
      physicaldrive 1I:1:{bay}
         Port: 1I
         Box: 1
         Bay: {bay}
         Status: {st}
         Drive Type: Data Drive
         Interface Type: SAS
         Size: 900 GB
         Drive exposed to OS: False
         Logical/Physical Block Size: 512/512
         Rotational Speed: 10000
         Firmware Revision: HPD4
         Serial Number: KXG0{bay}ABCD
         WWID: 5000C50088A0{bay}F11
         Model: HP      EG0900FBVFQ
         Current Temperature (C): {33 + i}
         Maximum Temperature (C): 45
         PHY Count: 2
         PHY Transfer Rate: 6.0Gbps, Unknown""")
        print(ctl + f"""
   Internal Drive Cage at Port 1I, Box 1, OK

   Array: A
      Interface Type: SAS
      Unused Space: 0  MB (0.0%)
      Used Space: 3.3 TB (100.0%)
      Status: OK
      Array Type: Data

      Logical Drive: 1
         Size: 1.6 TB
         Fault Tolerance: 1+0
         Heads: 255
         Strip Size: 256 KB
         Full Stripe Size: 512 KB
         Status: {ST.get("hpeLd", "OK")}
         Caching:  Enabled
         Unique Identifier: 600508B1001C3A9E3F6C1D2B0E4A2F11
         Disk Name: /dev/sdh
         Mount Points: None
         Logical Drive Label: A0B1C2D3PDNLH0BRH8X1AB1C
         Mirror Group 1:
            physicaldrive 1I:1:1 (port 1I:box 1:bay 1, SAS HDD, 900 GB, OK)
         Drive Type: Data
         LD Acceleration Method: Controller Cache
""" + "".join(pd) + """

   SEP (Vendor ID PMCSIERA, Model SRCv8x6G) 380
      Device Number: 380
      Firmware Version: RevB
      WWID: 5001438031A8B2FF
      Vendor ID: PMCSIERA
      Model: SRCv8x6G
""")
        return 0
    if A == ["version"]:
        print("   SSACLI Version: 6.60.8.0 2025-11-10\n   SOULAPI Version: 6.60.8.0 2025-11-10"); return 0
    print("Error: syntax error at '" + " ".join(A) + "'"); return 1


def arcconf():
    if A == ["LIST"]:
        print("""Controllers found: 1
----------------------------------------------------------------------
Controller information
----------------------------------------------------------------------
   Controller ID             : Status, Slot, Mode, Name, SerialNumber, WWN
----------------------------------------------------------------------
   Controller 1:             : Optimal, Slot 6, Mixed, Adaptec SmartRAID 3154-8i, 7A4613A4E3C, 50000D1E00E8F2A0

Command completed successfully.""")
        return 0
    if A[:2] != ["GETCONFIG", "1"]:
        print("Invalid controller number."); return 1
    what = A[2] if len(A) > 2 else "AL"
    if what == "AD":
        print(f"""Controllers found: 1
----------------------------------------------------------------------
Controller information
----------------------------------------------------------------------
   Controller Status                          : Optimal
   Controller Mode                            : Mixed
   Channel description                        : SCSI
   Controller Model                           : Adaptec SmartRAID 3154-8i
   Vendor ID                                  : 0x9005
   Device ID                                  : 0x028F
   Subsystem Vendor ID                        : 0x9005
   Subsystem Device ID                        : 0x1300
   Controller Serial Number                   : 7A4613A4E3C
   Controller World Wide Name                 : 50000D1E00E8F2A0
   Physical Slot                              : 6
   Temperature                                : {T.get("adaptec", 52)} C/ 125 F (Normal)
   Host bus type                              : PCIe 3.0
   Host bus speed                             : 7880 MBps
   Host bus link width                        : 8 bit(s)/link(s)
   PCI Address (Domain:Bus:Device:Function)   : 0:6:0:0
   Number of Ports                            : 2
   Internal Port Count                        : 2
   External Port Count                        : 0
   Installed memory                           : 4096 MB
   --------------------------------------------------------
   Controller Version Information
   --------------------------------------------------------
   Firmware                                   : 4.72-0
   Driver                                     : Linux 2.1.18-045
   Hardware Revision                          : B
   --------------------------------------------------------
   Battery/Capacitor Information
   --------------------------------------------------------
   Status                                     : {ST.get("adaptecCap", "Optimal")}
   Over Temperature                           : No
   Capacity remaining                         : 100 percent
   Current Temperature                        : 30 deg C

Command completed successfully.""")
        return 0
    if what == "LD":
        print(f"""Controllers found: 1
----------------------------------------------------------------------
Logical device information
----------------------------------------------------------------------
Logical Device number 0
   Logical Device name                        : data
   Disk Name                                  : /dev/sdi (Disk0) (Bus: 1, Target: 0, Lun: 0)
   Block Size of member drives                : 512 Bytes
   Array                                      : 0
   RAID level                                 : 5
   Status of Logical Device                   : {ST.get("adaptecLd", "Optimal")}
   Size                                       : 11444192 MB
   Stripe-unit size                           : 256 KB
   --------------------------------------------------------
   Array Physical Device Information
   --------------------------------------------------------
   Device 0                                   : Present (3815447MB, SATA, HDD, Enclosure:0, Slot:0) ZC1AB2CD
   Device 1                                   : Present (3815447MB, SATA, HDD, Enclosure:0, Slot:1) ZC1AB2CE
   Device 2                                   : {"Missing" if ST.get("adaptecPd2") == "Failed" else "Present (3815447MB, SATA, HDD, Enclosure:0, Slot:2) ZC1AB2CF"}
   Device 3                                   : Present (3815447MB, SATA, HDD, Enclosure:0, Slot:3) ZC1AB2D0

Command completed successfully.""")
        return 0
    if what == "PD":
        devs = []
        for i in range(4):
            state = ST.get("adaptecPd2", "Online") if i == 2 else "Online"
            devs.append(f"""      Device #{i}
         Device is a Hard drive
         State                                 : {state}
         Drive has stale RIS data              : False
         Block Size                            : 512 Bytes
         Physical Block Size                   : 4K Bytes
         Transfer Speed                        : SATA 6.0 Gb/s
         Reported Channel,Device(T:L)          : 0,{i}(0:0)
         Reported Location                     : Enclosure 0, Slot {i}(Connector 0:CN0)
         Array                                 : 0
         Vendor                                : ATA
         Model                                 : ST4000NM0035-1V4
         Firmware                              : TN04
         Serial number                         : ZC1AB2C{i}
         World-wide name                       : 5000C500A1B2C3D{i}
         Total Size                            : 3815447 MB
         Write Cache                           : Disabled (write-through)
         S.M.A.R.T.                            : No
         S.M.A.R.T. warnings                   : 0
         SSD                                   : No
         Temperature                           : {31 + i} C/ 89 F
""")
        devs.append("""      Device #4
         Device is an Enclosure Services Device
         Reported Channel,Device(T:L)          : 2,0(0:0)
         Enclosure ID                          : 0
         Type                                  : SES2
         Vendor                                : ADAPTEC
         Model                                 : Virtual SGPIO
""")
        print("Controllers found: 1\n----------------------------------------------------------------------\n"
              "Physical Device information\n----------------------------------------------------------------------\n"
              "   Channel #0:\n" + "".join(devs) + "\nCommand completed successfully.")
        return 0
    if A == ["GETVERSION"]:
        print("Controllers found: 1\nController #1\n==============\nFirmware                               : 4.72-0"); return 0
    print("Invalid command."); return 1


def cli64():
    if not A or not A[0].startswith("curctrl="):
        print("GuiErrMsg<0x03>: Invalid Parameter."); return 1
    if A[0] != "curctrl=1":
        print("GuiErrMsg<0x10>: Controller Not Found."); return 1
    q = A[1:]
    if q == ["sys", "info"]:
        print("""The System Information
===========================================
Main Processor     : 1200MHz PPC440
CPU ICache Size    : 32KB
System Memory      : 2048MB/1866MHz/ECC
Firmware Version   : V1.56 2020-06-22
BOOT ROM Version   : V1.56 2020-06-22
PL Firmware Ver    : 9.6.0.0
Serial Number      : 1100-2116-6633
Controller Name    : ARC-1883
Current IP Address : 192.168.0.70
===========================================
GuiErrMsg<0x00>: Success.""")
    elif q == ["hw", "info"]:
        print(f"""  The Hardware Monitor Information
===========================================
Fan#1 Speed (RPM)   : 2280
Battery Status      : 100%
CPU Temperature     : 61 (Celsius)
Controller Temp.    : {T.get("areca", 47)} (Celsius)
12V                 : 12.160 V
5V                  : 5.080 V
3.3V                : 3.360 V
HDD #1  Temp.       : 30 (Celsius)
HDD #2  Temp.       : 31 (Celsius)
HDD #3  Temp.       : 32 (Celsius)
HDD #4  Temp.       : 33 (Celsius)
HDD #5  Temp.       : 29 (Celsius)
===========================================
GuiErrMsg<0x00>: Success.""")
    elif q == ["vsf", "info"]:
        print(f"""  # Name             Raid Name       Level   Capacity Ch/Id/Lun  State
===============================================================================
  1 ARC-1883-VOL#000 Raid Set # 000  Raid6   8000.0GB 00/00/00   {ST.get("arecaVs", "Normal")}
===============================================================================
GuiErrMsg<0x00>: Success.""")
    elif q == ["disk", "info"]:
        rows = []
        for i in range(1, 6):
            usage = "Free" if i == 5 else "Raid Set # 000"
            rows.append(f"  {i + 4}  01  SLOT 0{i} WDC WD40EFRX-68WT0N0              4000.8GB  {usage}")
        print("""  # Enc# Slot#   ModelName                        Capacity  Usage
===============================================================================
  1  01  Slot#1  N.A.                                0.0GB  N.A.
""" + "\n".join(rows) + """
===============================================================================
GuiErrMsg<0x00>: Success.""")
    else:
        print("GuiErrMsg<0x03>: Invalid Parameter."); return 1
    return 0


sys.exit({"ssacli": ssacli, "arcconf": arcconf, "cli64": cli64}[TOOL]())
