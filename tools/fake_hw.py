#!/usr/bin/env python3
"""Simulated adapters for development and tests: the cards of the mock-ups.

  card 0: LSI SAS 9300-8i (SAS3008, IT mode, mpt3sas), PCI 0000:01:00.0, 6 WD Red Plus 8 TB
          SATA disks on ports 0-5, port 3 with link errors (bad cable on connector C0)
  card 1: MegaRAID 9361-8i (SAS3108, megaraid_sas), PCI 0000:02:00.0, RAID 5 of 4 Seagate
          Exos 10E2400 SAS disks, CacheVault, patrol read running; seen by DSM as /dev/sdg

Builds a sysfs tree as the kernel lays it out (relative symlinks, so it works under any
root), a state file (fake.json) that the fake storcli and tick() read, and an empty kernel
log in /dev/kmsg's record format.

Scenario "nas918": the first real test box (XPEnology DS918+, kernel 4.4): a SAS 9300-16i, i.e. two
SAS3008 behind a PCIe switch on the card, no PCIe link files in sysfs (read by the helper from the
configuration space), SATA disks whose SCSI vendor is "WDC"/"HGST", no storcli.

usage: fake_hw.py ROOT [--scenario mockup|overheat|degraded|nas918|vendors]
"""
import json, os, sys, time
from pathlib import Path

HBA_PCI, RAID_PCI = "0000:01:00.0", "0000:02:00.0"
HBA_DEV = f"devices/pci0000:00/0000:00:01.0/{HBA_PCI}"
RAID_DEV = f"devices/pci0000:00/0000:00:02.0/{RAID_PCI}"


def w(p, v):
    p = Path(p)
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(f"{v}\n")


def link(src, target):
    """symlink src -> target, both absolute; stored relative."""
    src, target = Path(src), Path(target)
    src.parent.mkdir(parents=True, exist_ok=True)
    if src.is_symlink() or src.exists():
        src.unlink()
    os.symlink(os.path.relpath(target, src.parent), src)


def pci(sys_, dev, vendor, device, svid, sdid, cls, gen_speed="8.0 GT/s PCIe", width=8):
    d = sys_ / dev
    for k, v in {"vendor": vendor, "device": device, "subsystem_vendor": svid, "subsystem_device": sdid, "class": cls,
                 "current_link_speed": gen_speed, "current_link_width": width, "max_link_speed": "8.0 GT/s PCIe",
                 "max_link_width": 8, "numa_node": -1}.items():
        w(d / k, v)
    link(sys_ / "bus/pci/devices" / dev.split("/")[-1], d)
    return d


AER_COR_NAMES = ["RxErr", "BadTLP", "BadDLLP", "Rollover", "Timeout", "NonFatalErr", "CorrIntErr", "HeaderOF"]


def set_aer(root, addr, cor=0, nonfatal=0, fatal=0):
    """aer_dev_* counters of a device (kernels 4.19+): totals since boot, in the kernel's layout."""
    d = Path(root) / "sys/bus/pci/devices" / addr
    (d / "aer_dev_correctable").write_text("".join(f"{n} {cor if n == 'RxErr' else 0}\n" for n in AER_COR_NAMES) + f"TOTAL_ERR_COR {cor}\n")
    (d / "aer_dev_nonfatal").write_text(f"Undefined 0\nDLP 0\nCmpltTO {nonfatal}\nTOTAL_ERR_NONFATAL {nonfatal}\n")
    (d / "aer_dev_fatal").write_text(f"Undefined 0\nDLP {fatal}\nTOTAL_ERR_FATAL {fatal}\n")


def set_aer_bits(path, cor=0, unc=0):
    """AER status registers in a 4 KB configuration space (DSM 4.4 kernels: read by the helper)."""
    c = bytearray(Path(path).read_bytes())
    if len(c) < 4096:
        c += bytes(4096 - len(c))
    c[0x100:0x104] = (0x0001 | (1 << 16)).to_bytes(4, "little")     # AER, version 1, last capability
    c[0x104:0x108] = unc.to_bytes(4, "little")                      # uncorrectable status
    c[0x108:0x10c] = (0).to_bytes(4, "little")                      # mask
    c[0x10c:0x110] = (0x00062030).to_bytes(4, "little")             # severity (reset default: DLP, SDES, FCP, MTLP fatal)
    c[0x110:0x114] = cor.to_bytes(4, "little")                      # correctable status
    c[0x114:0x118] = (0x00002000).to_bytes(4, "little")             # correctable mask (advisory non-fatal)
    Path(path).write_bytes(bytes(c))


def pcie_config(path, gen, width, max_gen, max_width):
    """256-byte configuration space with a PCI Express capability at 0x40."""
    c = bytearray(256)
    c[0:2] = (0x1000).to_bytes(2, "little")
    c[6:8] = (0x0010).to_bytes(2, "little")     # status: capabilities list
    c[0x34] = 0x40
    c[0x40], c[0x41] = 0x10, 0x00               # PCI Express, end of list
    c[0x4c:0x50] = (max_gen | (max_width << 4)).to_bytes(4, "little")    # link capabilities
    c[0x52:0x54] = (gen | (width << 4)).to_bytes(2, "little")            # link status
    Path(path).write_bytes(bytes(c))


def dmi_slots(root, slots):
    """SMBIOS table with System Slots (type 9) entries, as /sys/firmware/dmi/tables/DMI holds it.
    slots: (designation, slot type, data bus width, "seg:bus:dev.fn", physical width or None).
    With a physical width the entry has the SMBIOS 3.4 layout, without it the 2.6 one."""
    out = bytearray()
    out += bytes([0, 0x18, 0, 0]) + bytes(0x14) + b"Fake BIOS\0\0"      # type 0, so the parser skips something
    for h, (name, typ, width, addr, phys) in enumerate(slots, 1):
        seg, bus, rest = addr.split(":")
        dev, fn = rest.split(".")
        e = bytearray([9, 0, h, 0, 1, typ, width, 0x04, 0x04, h, 0, 0x04, 0x01])
        e += int(seg, 16).to_bytes(2, "little") + bytes([int(bus, 16), (int(dev, 16) << 3) | int(fn)])
        if phys is not None:
            e += bytes([width, 0, 0, phys]) + (0).to_bytes(2, "little")   # base width, no peers, slot info, physical width, pitch
        e[1] = len(e)
        out += e + name.encode() + b"\0\0"
    out += bytes([127, 4, 0xff, 0xff, 0, 0])
    p = Path(root) / "sys/firmware/dmi/tables/DMI"
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_bytes(bytes(out))


def build_nas918(root):
    sys_ = root / "sys"
    sw_up = "devices/pci0000:00/0000:00:01.0/0000:01:00.0"
    chips = [("0000:03:00.0", sw_up + "/0000:02:00.0/0000:03:00.0", 6, 8), ("0000:05:00.0", sw_up + "/0000:02:09.0/0000:05:00.0", 7, 0)]
    for dev in ("devices/pci0000:00/0000:00:01.0", sw_up, sw_up + "/0000:02:00.0", sw_up + "/0000:02:09.0"):
        w(sys_ / dev / "class", "0x060400")
        link(sys_ / "bus/pci/devices" / dev.split("/")[-1], sys_ / dev)
    pcie_config(sys_ / sw_up / "config", 3, 8, 3, 8)
    pcie_config(sys_ / "devices/pci0000:00/0000:00:01.0/config", 3, 8, 3, 16)     # root port: Gen3 x16
    dmi_slots(root, [("PCIEX16_1", 0xB6, 0x0D, "0000:01:00.0", 0x0D)])
    models = ["WD6002FRYZ-01WD5B1", "WD6002FRYZ-01WD5B0", "WD6002FRYZ-01WD5B0", "HUH721010ALE604",
              "WD6002FRYZ-01WD5B1", "WD6002FRYZ-01WD5B0", "HUH721010ALE604", "WD6002FRYZ-01WD5B1"]
    letters = iter("ghijklmn")
    for addr, dev, h, ndisks in chips:
        d = sys_ / dev
        for k, v in {"vendor": "0x1000", "device": "0x0097", "subsystem_vendor": "0x1000", "subsystem_device": "0x3130",
                     "class": "0x010700", "numa_node": 0}.items():
            w(d / k, v)
        pcie_config(d / "config", 3, 8, 3, 8)
        set_aer_bits(d / "config", cor=0, unc=1 << 20)
        link(sys_ / "bus/pci/devices" / addr, d)
        host = d / f"host{h}"
        sh = host / f"scsi_host/host{h}"
        for k, v in {"proc_name": "mpt3sas", "board_name": "SAS9300-16i", "board_tracer": "SP00004321", "version_fw": "07.00.01.00",
                     "version_bios": "08.15.00.00", "ioc_reset_count": 0}.items():
            w(sh / k, v)
        link(sh / "device", host)
        link(sys_ / f"class/scsi_host/host{h}", sh)
        for i in range(8):
            ph = host / f"phy-{h}:{i}" / f"sas_phy/phy-{h}:{i}"
            on = i < ndisks
            for k, v in {"negotiated_linkrate": "6.0 Gbit" if on else "Unknown", "maximum_linkrate": "12.0 Gbit",
                         "invalid_dword_count": 0, "running_disparity_error_count": 0, "loss_of_dword_sync_count": 0,
                         "phy_reset_problem_count": 0}.items():
                w(ph / k, v)
            link(sys_ / f"class/sas_phy/phy-{h}:{i}", ph)
            if not on:
                continue
            port = host / f"port-{h}:{i}"
            link(port / f"phy-{h}:{i}", host / f"phy-{h}:{i}")
            ed = port / f"end_device-{h}:{i}"
            w(ed / f"sas_device/end_device-{h}:{i}/target_port_protocols", "sata")
            link(sys_ / f"class/sas_device/end_device-{h}:{i}", ed / f"sas_device/end_device-{h}:{i}")
            sdev = ed / f"target{h}:0:{i}/{h}:0:{i}:0"
            m = models[i]
            w(sdev / "vendor", "HGST    " if m.startswith("HUH") else "WDC     ")
            w(sdev / "model", m)
            w(sdev / "rev", "1M02")
            name = "sd" + next(letters)
            blk = sdev / "block" / name
            w(blk / "size", 19532873728 if m.startswith("HUH") else 11721045168)
            w(blk / "queue/rotational", 1)
            link(blk / "device", sdev)
            link(sys_ / "block" / name, blk)
    state = {"scenario": "nas918", "temps": {"0": 51, "1": 48}, "port3PerHour": 0, "t": time.time()}
    (root / "fake.json").write_text(json.dumps(state))
    (root / "kmsg").write_text("")
    return state


def build_vendors(root):
    """Cards of the other vendors: HPE P420i (hpsa), Microchip SmartRAID 3154-8i (smartpqi),
    Areca ARC-1883 (arcmsr) and a Dell PERC H730 (megaraid_sas, Dell subsystem), each with one
    logical volume seen by the OS; fake ssacli, arcconf and cli64 in bin/."""
    sys_ = root / "sys"
    cards = [
        # dev path, PCI ids, host, driver, scsi_host attributes, volume (vendor, model)
        ("devices/pci0000:00/0000:00:03.0/0000:04:00.0", ("0x103c", "0x323b", "0x103c", "0x3354", "0x010400"), 3, "hpsa",
         {"firmware_revision": "8.32", "transport_mode": "performant", "lockup_detected": 0}, ("HP", "LOGICAL VOLUME"), "sdh"),
        ("devices/pci0000:00/0000:00:1c.0/0000:06:00.0", ("0x9005", "0x028f", "0x9005", "0x1300", "0x010700"), 4, "smartpqi",
         {"vendor": "Adaptec", "model": "3154-8i", "firmware_version": "4.72-0", "serial_number": "7A4613A4E3C"}, ("Adaptec", "data"), "sdi"),
        ("devices/pci0000:00/0000:00:1c.4/0000:07:00.0", ("0x17d3", "0x1880", "0x17d3", "0x1883", "0x010400"), 5, "arcmsr",
         {"host_fw_model": "ARC-1883", "host_fw_version": "V1.56 2020-06-22", "host_driver_version": "v1.50.00.05-20210429",
          "host_driver_reset_counter": 0}, ("Areca", "ARC-1883-VOL#000"), "sdj"),
        ("devices/pci0000:00/0000:00:1d.0/0000:08:00.0", ("0x1000", "0x005d", "0x1028", "0x1f49", "0x010400"), 6, "megaraid_sas",
         {"fw_crash_state": 0, "ldio_outstanding": 0}, ("DELL", "PERC H730 Adp"), "sdk"),
    ]
    for dev, (vid, did, svid, sdid, cls), h, drv, attrs, (vv, vm), blkname in cards:
        d = pci(sys_, dev, vid, did, svid, sdid, cls)
        host = d / f"host{h}"
        sh = host / f"scsi_host/host{h}"
        w(sh / "proc_name", drv)
        for k, v in attrs.items():
            w(sh / k, v)
        link(sh / "device", host)
        link(sys_ / f"class/scsi_host/host{h}", sh)
        sdev = host / f"target{h}:0:0/{h}:0:0:0"
        w(sdev / "vendor", vv)
        w(sdev / "model", vm)
        w(sdev / "rev", "1.0")
        blk = sdev / "block" / blkname
        w(blk / "size", 7814037168)
        link(blk / "device", sdev)
        link(sys_ / "block" / blkname, blk)
        if drv == "hpsa":   # the controller's SCSI generic device: smartctl -d cciss,N /dev/sg0
            w(sdev / "scsi_generic/sg0/dev", "21:0")
            link(sys_ / "class/scsi_generic/sg0", sdev / "scsi_generic/sg0")
    state = {"scenario": "vendors", "temps": {"hpe": 72, "adaptec": 52, "areca": 47}, "t": time.time()}
    (root / "fake.json").write_text(json.dumps(state))
    (root / "kmsg").write_text("")
    b = root / "bin"
    b.mkdir(exist_ok=True)
    src = (Path(__file__).resolve().parent / "fake_vendor.py").read_text()
    for name in ("ssacli", "arcconf", "cli64"):
        (b / name).write_text(src)
        os.chmod(b / name, 0o755)
    install_smartctl(b)
    return state


def install_smartctl(b):
    (b / "smartctl").write_text((Path(__file__).resolve().parent / "fake_smartctl.py").read_text())
    os.chmod(b / "smartctl", 0o755)


def ses_backplane(sys_, host, host_no, disks):
    """An expander backplane's SES processor as the kernel's ses driver shows it: one component
    per bay under /sys/class/enclosure, with status, fault and locate, and the disk in it."""
    sdev = host / f"target{host_no}:0:99/{host_no}:0:99:0"
    w(sdev / "type", 13)
    e = sdev / f"enclosure/{host_no}:0:99:0"
    w(e / "id", "0x500304801f2c7a3f")
    w(e / "components", 8)
    for i in range(8):
        c = e / f"Slot{i:02d}"
        w(c / "type", "array device")
        w(c / "slot", i)
        w(c / "status", "OK" if i in disks else "not installed")
        w(c / "fault", 0)
        w(c / "locate", 0)
        w(c / "active", 1 if i in disks else 0)
        if i in disks:
            link(c / "device", disks[i])
    link(sys_ / f"class/enclosure/{host_no}:0:99:0", e)


def build(root, scenario="mockup"):
    root = Path(root)
    if scenario == "vendors":
        return build_vendors(root)
    if scenario == "nas918":
        return build_nas918(root)
    sys_ = root / "sys"
    # ---- motherboard: two x16 slots, the second wired x4 (chipset lanes), as on many desktop boards
    for rp, width in (("0000:00:01.0", 16), ("0000:00:02.0", 4)):
        w(sys_ / "devices/pci0000:00" / rp / "max_link_speed", "8.0 GT/s PCIe")
        w(sys_ / "devices/pci0000:00" / rp / "max_link_width", width)
        link(sys_ / "bus/pci/devices" / rp, sys_ / "devices/pci0000:00" / rp)
    # PCIE1 says Gen3 x8 in its type but x16 in its SMBIOS 3.4 physical width: the physical width wins
    dmi_slots(root, [("PCIE1", 0xB5, 0x0D, HBA_PCI, 0x0D), ("PCIE3", 0xB6, 0x0A, "0000:00:02.0", None)])
    # ---- HBA
    d = pci(sys_, HBA_DEV, "0x1000", "0x0097", "0x1000", "0x30e0", "0x010700")
    host = d / "host0"
    sh = host / "scsi_host/host0"
    for k, v in {"proc_name": "mpt3sas", "board_name": "SAS9300-8i", "board_assembly": "H3-25573-00J", "version_fw": "16.00.10.00",
                 "version_bios": "08.37.00.00", "version_nvdata_persistent": "0e.01.00.07", "ioc_reset_count": 1,
                 "host_sas_address": "0x500605b00a1b2c00", "unique_id": 0}.items():
        w(sh / k, v)
    link(sh / "device", host)
    link(sys_ / "class/scsi_host/host0", sh)
    for i in range(8):
        ph = host / f"phy-0:{i}" / f"sas_phy/phy-0:{i}"
        attached = i < 6
        for k, v in {"negotiated_linkrate": "6.0 Gbit" if attached else "Unknown", "maximum_linkrate": "12.0 Gbit",
                     "minimum_linkrate": "1.5 Gbit", "sas_address": f"0x500605b00a1b2c0{i}", "enable": 1,
                     "invalid_dword_count": 0, "running_disparity_error_count": 0, "loss_of_dword_sync_count": 0,
                     "phy_reset_problem_count": 0}.items():
            w(ph / k, v)
        link(sys_ / f"class/sas_phy/phy-0:{i}", ph)
        if attached:
            port = host / f"port-0:{i}"
            link(port / f"phy-0:{i}", host / f"phy-0:{i}")
            sdev = port / f"end_device-0:{i}/target0:0:{i}/0:0:{i}:0"
            w(sdev / "vendor", "ATA     ")
            w(sdev / "model", "WDC WD80EFZZ-68B")
            w(sdev / "rev", "0A81")
            name = "sd" + "abcdef"[i]
            blk = sdev / "block" / name
            w(blk / "size", 15628053168)
            w(blk / "queue/rotational", 1)
            link(blk / "device", sdev)
            link(sys_ / "block" / name, blk)
    ses_backplane(sys_, host, 0, {i: host / f"port-0:{i}/end_device-0:{i}/target0:0:{i}/0:0:{i}:0" for i in range(6)})
    # counters as in the mock-up (port 2: a few, port 3: a bad cable)
    counters = {2: (2, 1, 0, 0), 3: (4318, 4102, 17, 3)}
    for i, (a, b, c, e) in counters.items():
        ph = sys_ / f"class/sas_phy/phy-0:{i}"
        w(ph / "invalid_dword_count", a); w(ph / "running_disparity_error_count", b)
        w(ph / "loss_of_dword_sync_count", c); w(ph / "phy_reset_problem_count", e)
    # ---- MegaRAID (no SAS transport class: no sas_phy)
    d = pci(sys_, RAID_DEV, "0x1000", "0x005d", "0x1000", "0x9361", "0x010400", width=4)
    host = d / "host1"
    sh = host / "scsi_host/host1"
    for k, v in {"proc_name": "megaraid_sas", "fw_crash_state": 0, "ldio_outstanding": 0, "unique_id": 1}.items():
        w(sh / k, v)
    link(sh / "device", host)
    link(sys_ / "class/scsi_host/host1", sh)
    sdev = host / "target1:2:0/1:2:0:0"
    w(sdev / "vendor", "AVAGO   ")
    w(sdev / "model", "MR9361-8i       ")
    w(sdev / "rev", "4.68")
    blk = sdev / "block/sdg"
    w(blk / "size", 15622633472)
    link(blk / "device", sdev)
    link(sys_ / "block/sdg", blk)
    set_aer(root, HBA_PCI)
    set_aer(root, RAID_PCI)
    # ---- the system disk of a DIY box, on the chipset (not an adapter)
    ahci = pci(sys_, "devices/pci0000:00/0000:00:17.0", "0x8086", "0xa352", "0x8086", "0x7270", "0x010601")
    w(ahci / "ata1/host2/scsi_host/host2/proc_name", "ahci")
    link(sys_ / "class/scsi_host/host2", ahci / "ata1/host2/scsi_host/host2")
    # ---- state for the fake storcli and the ticker
    state = {"scenario": scenario, "temps": {"0": 58, "1": 97 if scenario == "overheat" else 71},
             "port3PerHour": 212, "vdState": "Dgrd" if scenario == "degraded" else "Optl",
             "pd2State": "Rbld" if scenario == "degraded" else "Onln", "cvState": "Optimal", "patrol": 34, "t": time.time()}
    (root / "fake.json").write_text(json.dumps(state))
    (root / "kmsg").write_text("")
    # the fake storcli, installed where the helper looks for it (development build: no root check)
    b = root / "bin"
    b.mkdir(exist_ok=True)
    src = Path(__file__).resolve().parent / "fake_storcli.py"
    (b / "storcli64").write_text(src.read_text())
    os.chmod(b / "storcli64", 0o755)
    install_smartctl(b)
    return state


def tick(root, seconds, speed=1.0):
    """Advances the simulated hardware: port 3 keeps collecting errors, temperatures drift."""
    root = Path(root)
    st = json.loads((root / "fake.json").read_text())
    ph = root / "sys/class/sas_phy/phy-0:3"
    if not ph.exists():
        return
    add = st.get("port3PerHour", 0) * seconds * speed / 3600.0
    st["acc"] = st.get("acc", 0.0) + add
    whole = int(st["acc"])
    if whole:
        st["acc"] -= whole
        for f, share in (("invalid_dword_count", 0.51), ("running_disparity_error_count", 0.49)):
            v = int((ph / f).read_text()) + max(1, int(whole * share))
            w(ph / f, v)
    (root / "fake.json").write_text(json.dumps(st))


def tick_io(root, seconds):
    """Disk traffic for the bandwidth in use: /sys/block/sd*/stat grows like disks under a varying load
    (hard disks up to ~200 MB/s each, SSDs up to ~500 MB/s), mostly reads, as during a scrub."""
    import math, random
    root = Path(root)
    now = time.time()
    for i, blk in enumerate(sorted((root / "sys/block").glob("sd*"))):
        f = blk / "stat"
        v = [int(x) for x in f.read_text().split()] if f.exists() else [0] * 11
        ssd = (blk / "queue/rotational").exists() and (blk / "queue/rotational").read_text().strip() == "0"
        top = 500e6 if ssd else 200e6
        load = 0.55 + 0.45 * math.sin(now / 17.0 + i * 0.7)
        rd = top * load * random.uniform(0.85, 1.0) * seconds
        wr = rd * 0.15
        v[0] += int(rd / 131072); v[2] += int(rd / 512)
        v[4] += int(wr / 131072); v[6] += int(wr / 512)
        f.write_text(" ".join(str(x) for x in v) + "\n")


def kmsg(root, msg, level=4):
    """Appends a kernel log record (format of /dev/kmsg)."""
    root = Path(root)
    lines = (root / "kmsg").read_text().splitlines()
    seq = len(lines) + 1000
    us = int(float(open("/proc/uptime").read().split()[0]) * 1e6)
    with open(root / "kmsg", "a") as f:
        f.write(f"{level},{seq},{us},-;{msg}\n")


if __name__ == "__main__":
    sc = "mockup"
    if "--scenario" in sys.argv:
        sc = sys.argv[sys.argv.index("--scenario") + 1]
    print(json.dumps(build(sys.argv[1], sc)))
