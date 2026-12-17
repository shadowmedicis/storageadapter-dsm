#!/usr/bin/env python3
"""Tests of the Storage Adapter engine against simulated adapters (tools/fake_hw.py).

usage: run_tests.py BETA_DEV_BINARY [STABLE_DEV_BINARY]
Both binaries are DEV=1 builds (the simulation hooks only exist there); the second one is built with BETA=0.
Optional: STA_REAL_ZIP=/path/STORCLI_SAS3.5_P39.zip and STA_REAL_SSACLI=/path/ssacli-6.60-8.0.x86_64.rpm also check the
extraction of the real vendor archives.
"""
import gzip, hashlib, io, json, lzma, os, shutil, socket, subprocess, sys, tarfile, tempfile, time, traceback, zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import fake_hw  # noqa: E402

BIN = os.path.abspath(sys.argv[1])
STABLE = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 else None
HBA, RAID = "0000:01:00.0", "0000:02:00.0"
RESULTS = []


class Env:
    """A simulated NAS: fake sysfs and storcli, the root helper and the monitor running against it."""

    def __init__(self, scenario="mockup", binary=BIN, helper=True, extra=None, temps=True):
        self.bin = binary
        self.work = Path(tempfile.mkdtemp(prefix="sta-test-"))
        fake_hw.build(self.work, scenario)
        (self.work / "var").mkdir()
        self.env = dict(os.environ, STA_SYSROOT=str(self.work), STA_HELPER_DIR=str(self.work / "helper"),
                        STA_ROOT_DIR=str(self.work / "root"), STA_STORCLI=str(self.work / "bin/storcli64"),
                        STA_KMSG=str(self.work / "kmsg"), STA_SHARE=str(ROOT / "share"),
                        STA_NOTIFY_LOG=str(self.work / "notify.log"), STA_VAR=str(self.work / "var"), STA_DEV_NOAUTH="1",
                        STA_TOOLS_ROOT=str(self.work), STA_TOOL_SSACLI=str(self.work / "bin/ssacli"),
                        STA_TOOL_ARCCONF=str(self.work / "bin/arcconf"), STA_TOOL_CLI64=str(self.work / "bin/cli64"), STA_TOOL_SMARTCTL=str(self.work / "bin/smartctl"),
                        STA_FW_INDEX_URL="file://" + str(ROOT / "share/firmware-index.json"), **(extra or {}))
        self.procs = []
        if helper:
            self.procs.append(subprocess.Popen([self.bin, "helper"], env=self.env))
            for _ in range(50):
                if (self.work / "helper/helper.sock").exists():
                    break
                time.sleep(0.1)
        self.procs.append(subprocess.Popen([self.bin, "monitor", "--var", str(self.work / "var")], env=self.env))
        self.wait(lambda s: s.get("cards") and (not helper or s.get("helper", {}).get("ok")) and
                  (not temps or all(c.get("temp") is not None for c in s["cards"])) if helper else s.get("cards"), "first state")

    def close(self):
        for p in self.procs:
            p.terminate()
        for p in self.procs:
            try:
                p.wait(5)
            except subprocess.TimeoutExpired:
                p.kill()
        shutil.rmtree(self.work, ignore_errors=True)

    def cgi(self, method, query, body=None, binary=None):
        data = b"" if body is None else json.dumps(body).encode()
        env = dict(self.env, REQUEST_METHOD=method, QUERY_STRING=query, CONTENT_LENGTH=str(len(data)))
        out = subprocess.run([binary or self.bin, "cgi"], input=data, capture_output=True, env=env, timeout=90).stdout
        head, _, payload = out.partition(b"\r\n\r\n")
        status = int(head.split()[1])
        try:
            return status, json.loads(payload)
        except ValueError:
            return status, payload.decode("utf-8", "replace")

    def state(self):
        p = self.work / "var/run/state.json"
        try:
            return json.loads(p.read_text())
        except (OSError, ValueError):
            return {}

    def wait(self, cond, what, timeout=25):
        end = time.time() + timeout
        last = {}
        while time.time() < end:
            last = self.state()
            try:
                if cond(last):
                    return last
            except (KeyError, IndexError, TypeError):
                pass
            time.sleep(0.25)
        raise AssertionError(f"timed out waiting for {what}; state: {json.dumps(last)[:1500]}")

    def refresh(self):
        st, j = self.cgi("POST", "m=refresh", {})
        assert st == 200 and j.get("ok"), j

    def card(self, s, cid):
        return next(c for c in s["cards"] if c["id"] == cid)

    def alert(self, s, rule):
        return next((a for a in s.get("alerts", []) if a["rule"] == rule), None)

    def notes(self):
        p = self.work / "notify.log"
        return p.read_text() if p.exists() else ""

    def helper(self, req):
        s = socket.socket(socket.AF_UNIX)
        s.settimeout(30)
        s.connect(str(self.work / "helper/helper.sock"))
        s.sendall((json.dumps(req) + "\n").encode())
        buf = b""
        while not buf.endswith(b"\n"):
            chunk = s.recv(65536)
            if not chunk:
                break
            buf += chunk
        s.close()
        return json.loads(buf)


def test(fn):
    def run():
        t0 = time.time()
        try:
            fn()
            RESULTS.append((fn.__name__, True, ""))
            print(f"  ok    {fn.__name__} ({time.time() - t0:.1f} s)", flush=True)
        except Exception as e:  # noqa: BLE001
            RESULTS.append((fn.__name__, False, str(e)))
            print(f"  FAIL  {fn.__name__}: {e}", flush=True)
            traceback.print_exc()
    run.__name__ = fn.__name__
    TESTS.append(run)
    return run


TESTS = []


def eq(a, b, what=""):
    assert a == b, f"{what}: {a!r} != {b!r}"


# ---------------------------------------------------------------------------- state
@test
def state_cards_ports_raid_firmware():
    e = Env()
    try:
        s = e.state()
        hba, mr = e.card(s, HBA), e.card(s, RAID)
        eq(hba["name"], "SAS 9300-8i", "HBA name"); eq(hba["chip"], "SAS3008", "HBA chip"); eq(hba["kind"], "hba", "kind")
        eq(hba["temp"], 58, "HBA temp"); eq(hba["fw"], "16.00.10.00", "HBA firmware")
        eq(hba["pcie"]["gen"], 3, "PCIe gen"); eq(hba["pcie"]["width"], 8, "PCIe width"); assert not hba["pcie"]["reduced"]
        eq(len(hba["ports"]), 8, "ports"); eq(hba["disks"], 6, "disks"); eq(hba["sataDisks"], 6, "SATA disks")
        eq(hba["drives"], {"hdd": 6}, "drives by kind (rotational flag)")
        p3 = hba["ports"][3]
        eq(p3["state"], "errors", "port 3 state"); eq(p3["counters"]["invalid"], 4318, "port 3 invalid"); eq(p3["disk"]["dev"], "sdd", "port 3 disk")
        eq(hba["ports"][6]["state"], "free", "port 6")
        eq([c["name"] for c in hba["connectors"]], ["C0", "C1"], "connectors")
        eq(mr["kind"], "raid", "kind"); eq(mr["temp"], 71, "RAID temp"); eq(mr["chip"], "SAS3108", "RAID chip")
        assert mr.get("portsFromPd"), "MegaRAID ports come from the PD list"
        vd = mr["raid"]["vds"][0]
        eq(vd["stateKey"], "optimal", "VD"); eq(vd["type"], "RAID5", "VD type"); eq(vd["osDev"], "/dev/sdg", "VD device")
        eq(len(mr["raid"]["pds"]), 4, "PDs"); eq(mr["raid"]["cv"]["charge"], 96, "CacheVault")
        eq(mr["raid"]["bg"]["patrol"]["pct"], 34, "patrol")
        fw = {(r["card"], r["component"]): r for r in s["firmware"]}
        eq(fw[(HBA, "firmware")]["state"], "newer", "HBA firmware row"); eq(fw[(HBA, "firmware")]["latest"], "16.00.12.00", "latest")
        eq(fw[(HBA, "bios")]["state"], "current", "HBA BIOS row")
        eq((fw[(RAID, "firmware")]["state"], fw[(RAID, "firmware")]["confirmed"]), ("current", False), "9361-8i on the MR 6.14 package, not confirmed")
        assert (RAID, "bios") not in fw, "no BIOS row for MegaRAID"
        eq(s.get("alerts"), [], "no alert on the first pass")
        eq(sorted(s["drivers"]), ["megaraid_sas", "mpt3sas"], "drivers")
        st, j = e.cgi("GET", "m=state")
        eq(st, 200, "m=state"); assert j["beta"] and j["serviceRunning"], j
    finally:
        e.close()


@test
def link_errors_raise_crit_ack_reset_watch():
    e = Env()
    try:
        ph = e.work / "sys/class/sas_phy/phy-0:3"
        for f in ("invalid_dword_count", "running_disparity_error_count"):
            (ph / f).write_text(str(int((ph / f).read_text()) + 300) + "\n")
        e.refresh()
        s = e.wait(lambda s: e.alert(s, "link_errors"), "link alert")
        a = e.alert(s, "link_errors")
        eq(a["sev"], "crit", "600 per hour is critical"); eq(a["params"]["phy"], 3, "phy"); eq(a["params"]["rate"], 600, "rate")
        assert "storageadapter:notify:link_errors" in e.notes(), e.notes()
        # acknowledge: the alert stays, without notifications
        st, j = e.cgi("POST", "m=ack", {"id": a["id"]})
        assert st == 200 and j["ok"], j
        s = e.wait(lambda s: e.alert(s, "link_errors")["ack"], "ack")
        st, j = e.cgi("POST", "m=ack", {"id": "nope"})
        assert not j["ok"], j
        # software counters reset: the card is not touched
        st, j = e.cgi("POST", "m=resetCounters", {"card": HBA})
        assert j["ok"], j
        s = e.wait(lambda s: e.card(s, HBA)["ports"][3]["counters"]["invalid"] == 0, "counters reset")
        assert int((ph / "invalid_dword_count").read_text()) > 4000, "sysfs untouched"
        assert e.card(s, HBA).get("baselineAt"), "baseline time"
        # watch a port for 24 h
        st, j = e.cgi("POST", "m=watch", {"card": HBA, "phy": 2})
        assert j["ok"], j
        s = e.wait(lambda s: e.card(s, HBA)["ports"][2].get("watchUntil", 0) > time.time() + 86000, "watch")
        codes = [x["code"] for x in s["events"]]
        for c in ("link_errors", "ack", "counters_reset", "watch"):
            assert c in codes, (c, codes)
        st, j = e.cgi("GET", "m=phyhours&card=" + HBA + "&phy=3&days=7")
        assert j["ok"] and isinstance(j["rows"], list), j
    finally:
        e.close()


@test
def controller_reset_and_kernel_fault():
    e = Env()
    try:
        f = e.work / "sys/class/scsi_host/host0/ioc_reset_count"
        f.write_text("2\n")
        fake_hw.kmsg(e.work, "mpt3sas_cm0: fault_state(0x2651)!", 3)
        e.refresh()
        s = e.wait(lambda s: e.alert(s, "ctl_reset"), "reset alert")
        a = e.alert(s, "ctl_reset")
        eq(a["card"], HBA, "card"); eq(a["sev"], "warn", "severity")
        assert "notify:ctl_reset" in e.notes()
        e.wait(lambda s: any(x["code"] == "kernel" and x["sev"] == "crit" for x in s["events"]), "kernel fault event")
    finally:
        e.close()


@test
def overheat_is_critical_and_notified():
    e = Env("overheat")
    try:
        s = e.wait(lambda s: e.alert(s, "temperature"), "temperature alert")
        a = e.alert(s, "temperature")
        eq(a["sev"], "crit", "97 °C on a RAID card (crit 95)"); eq(a["card"], RAID, "card"); eq(a["params"]["temp"], 97, "temp")
        eq(e.card(s, RAID)["status"], "crit", "card status")
        assert "storageadapter:notify:tempCrit" in e.notes(), e.notes()
    finally:
        e.close()


@test
def degraded_array_and_rebuilding_disk():
    e = Env("degraded")
    try:
        s = e.wait(lambda s: e.alert(s, "vd_degraded"), "array alert")
        a = e.alert(s, "vd_degraded")
        eq(a["sev"], "crit", "severity"); eq(a["params"]["pd"], "252:2", "disk involved")
        vd = e.card(s, RAID)["raid"]["vds"][0]
        eq(vd["stateKey"], "degraded", "VD state")
        eq(e.card(s, RAID)["raid"]["bg"]["rebuild"], "252:2", "rebuild")
        assert "notify:vd_degraded" in e.notes()
        assert not e.alert(s, "ctl_status"), "'Needs Attention' is explained by the array alert"
    finally:
        e.close()


def set_fake(e, **kw):
    p = e.work / "fake.json"
    st = json.loads(p.read_text())
    st.update(kw)
    p.write_text(json.dumps(st))
    e.refresh()


@test
def hot_spares_foreign_drives_controller_status():
    e = Env("mockup", temps=False)
    try:
        e.wait(lambda s: e.card(s, RAID)["raid"].get("pds"), "RAID read")
        set_fake(e, extraPds=[{"slot": 4, "state": "GHS"}])
        s = e.wait(lambda s: any(p["stateKey"] == "hotspare" for p in e.card(s, RAID)["raid"]["pds"]), "hot spare seen")
        assert not e.alert(s, "ctl_status") and not e.alert(s, "spare_used")
        # the spare takes over a failed disk: one spare less than before
        set_fake(e, extraPds=[])
        s = e.wait(lambda s: e.alert(s, "spare_used"), "spare used alert")
        a = e.alert(s, "spare_used")
        eq((a["params"]["spares"], a["params"]["was"], a["sev"]), (0, 1, "warn"), "spare alert")
        assert "notify:spare_used" in e.notes()
        # acknowledged: no spare is the new normal
        st, j = e.cgi("POST", "m=ack", {"id": a["id"]})
        assert j.get("ok"), j
        e.refresh()
        time.sleep(1.5)
        assert not e.alert(e.state(), "spare_used"), "acknowledged spare alert ends"
        # drives of a foreign configuration
        set_fake(e, extraPds=[{"slot": 5, "state": "UGood", "dg": "F"}])
        s = e.wait(lambda s: e.alert(s, "foreign_config"), "foreign configuration alert")
        eq(e.alert(s, "foreign_config")["params"]["slots"], ["252:5"], "foreign drive")
        assert not e.alert(s, "ctl_status"), "'Needs Attention' explained by the foreign drives"
        set_fake(e, extraPds=[])
        e.wait(lambda s: not e.alert(s, "foreign_config"), "foreign alert resolved")
        # a controller that needs attention for a reason no other rule sees
        set_fake(e, ctlStatus="Needs Attention")
        s = e.wait(lambda s: e.alert(s, "ctl_status"), "controller status alert")
        eq(e.alert(s, "ctl_status")["params"]["status"], "Needs Attention", "status")
        set_fake(e, ctlStatus="Optimal")
        e.wait(lambda s: not e.alert(s, "ctl_status"), "status alert resolved")
    finally:
        e.close()


@test
def controller_event_log():
    e = Env("mockup", temps=False)
    try:
        # first read: the warnings of the last days are listed, nothing is raised
        s = e.wait(lambda s: any(x.get("code") == "ctl_event" for x in s.get("events", [])), "event log read")
        ev = [x for x in s["events"] if x.get("code") == "ctl_event"]
        eq(len(ev), 1, "only the warning (class 1), not the information")
        assert "5000c500a1b2c3d2" not in json.dumps(s) and "…c3d2" in ev[0]["params"]["desc"], ev[0]
        assert not e.alert(s, "ctl_event")
        st, text = e.cgi("GET", "m=diag")
        assert "c1-events.txt" in text and "5000c500a1b2c3d2" not in text, "event log in the diagnostic, addresses masked"
        now = time.strftime("%a %b %d %H:%M:%S %Y")
        old = [{"seq": 0x4a51, "cls": 1, "desc": "Unexpected sense", "time": now}]
        set_fake(e, events=old + [{"seq": 0x4a60, "cls": 2, "desc": "PD 03(e0xfc/s3) is now FAILED", "time": now},
                                  {"seq": 0x4a61, "cls": 3, "desc": "Controller encountered a fatal error and was reset", "time": now}])
        s = e.wait(lambda s: e.alert(s, "ctl_event"), "fatal event alert")
        a = e.alert(s, "ctl_event")
        eq((a["sev"], a["params"]["desc"]), ("crit", "Controller encountered a fatal error and was reset"), "alert from the fatal event only")
        eq(len([x for x in s["events"] if x.get("code") == "ctl_event"]), 3, "two new events listed")
        assert "notify:ctl_event" in e.notes()
        # read again: nothing new
        e.refresh()
        time.sleep(2)
        eq(len([x for x in e.state()["events"] if x.get("code") == "ctl_event"]), 3, "events are not repeated")
    finally:
        e.close()


@test
def pcie_errors_from_sysfs_counters():
    e = Env("mockup", temps=False)
    try:
        e.wait(lambda s: e.card(s, HBA)["pcie"].get("aer", {}).get("source") == "sysfs", "AER counters read")
        fake_hw.set_aer(e.work, HBA, nonfatal=1)
        e.refresh()
        s = e.wait(lambda s: e.alert(s, "pcie_errors"), "uncorrectable error alert")
        a = e.alert(s, "pcie_errors")
        eq((a["sev"], a["card"], a["params"]["nonfatal"]), ("warn", HBA, 1), "non-fatal error")
        assert "notify:pcie_errors" in e.notes()
        fake_hw.set_aer(e.work, HBA, cor=40, nonfatal=1)
        e.refresh()
        s = e.wait(lambda s: e.alert(s, "pcie_corrected"), "frequent corrected errors")
        eq(e.alert(s, "pcie_corrected")["params"]["rate"], 40, "corrected per hour")
        # a kernel line for the same error is not counted twice where sysfs counts
        fake_hw.kmsg(e.work, f"mpt3sas {HBA}: PCIe Bus Error: severity=Uncorrected (Fatal), type=Transaction Layer, (Requester ID)", 3)
        e.refresh()
        time.sleep(1.5)
        eq(e.alert(e.state(), "pcie_errors")["sev"], "warn", "kernel line ignored")
    finally:
        e.close()


@test
def pcie_errors_from_config_space_and_kernel_log():
    e = Env("nas918", temps=False)
    try:
        s = e.wait(lambda s: e.card(s, "0000:03:00.0")["pcie"].get("aer", {}).get("source") == "config", "AER bits through the helper")
        assert not e.card(s, "0000:03:00.0")["pcie"]["aer"]["uncSinceBoot"], "Unsupported Request at boot is not an error"
        fake_hw.set_aer_bits(e.work / "sys/bus/pci/devices/0000:03:00.0/config", unc=(1 << 20) | (1 << 4))
        e.refresh()
        s = e.wait(lambda s: e.alert(s, "pcie_errors"), "data link error")
        a = e.alert(s, "pcie_errors")
        eq((a["sev"], a["card"], a["params"]["fatal"]), ("crit", "0000:03:00.0", 1), "fatal (Data Link Protocol)")
        assert "notify:pcie_fatal" in e.notes()
    finally:
        e.close()
    e = Env("vendors", temps=False)
    try:
        e.wait(lambda s: e.card(s, PQI), "cards")
        fake_hw.kmsg(e.work, f"smartpqi {PQI}: PCIe Bus Error: severity=Corrected, type=Physical Layer, (Receiver ID)")
        fake_hw.kmsg(e.work, f"smartpqi {PQI}: PCIe Bus Error: severity=Uncorrected (Non-Fatal), type=Transaction Layer, (Requester ID)", 3)
        e.refresh()
        s = e.wait(lambda s: e.alert(s, "pcie_errors"), "error from the kernel log")
        eq((e.alert(s, "pcie_errors")["card"], e.alert(s, "pcie_errors")["sev"]), (PQI, "warn"), "kernel AER line")
        aer = e.wait(lambda s: e.card(s, PQI)["pcie"].get("aer", {}).get("kernelCor"), "corrected count")
        eq(e.card(aer, PQI)["pcie"]["aer"]["source"], "kernel", "source")
    finally:
        e.close()


@test
def helper_restart_reads_the_cards_again():
    """Package upgrade: the helper goes away during a read and comes back with another pid. The
    temperatures must return within seconds, not at the next 5-minute cycle (diagnostic 2)."""
    e = Env("mockup")
    try:
        set_fake(e, delay=3)          # refresh: the monitor pings (ok), then starts slow storcli reads
        time.sleep(1)
        old = e.procs.pop(0)
        old.kill(); old.wait(5)       # the old helper goes away in the middle, as during the upgrade
        (e.work / "helper/helper.sock").unlink(missing_ok=True)
        st = json.loads((e.work / "fake.json").read_text()); st["delay"] = 0
        (e.work / "fake.json").write_text(json.dumps(st))
        e.wait(lambda s: "went away" in (e.work / "var/sta.log").read_text(), "glitch noticed", 40)
        e.procs.insert(0, subprocess.Popen([e.bin, "helper"], env=e.env))
        s = e.wait(lambda s: s["helper"].get("ok") and s["helper"].get("pid") != old.pid and
                   all(c.get("temp") is not None for c in s["cards"]), "temperatures back after the restart", 40)
        assert s["helper"].get("proc", {}).get("CapBnd"), "capability set reported"
    finally:
        e.close()


# ---------------------------------------------------------------------------- revision 5
RAID = "0000:02:00.0"
HBA = "0000:01:00.0"


def pd(s, slot, card=RAID):
    return next(p for p in s["cards"][[c["id"] for c in s["cards"]].index(card)]["raid"]["pds"] if p["slot"] == slot)


@test
def disk_health_behind_raid_card():
    e = Env("mockup")
    try:
        s = e.wait(lambda s: pd(s, "252:2").get("health"), "SMART through the card")
        h = pd(s, "252:2")["health"]
        eq((h["ok"], h["sas"], h["hours"], h["realloc"]), (True, True, 28412, 0), "SAS health page")
        assert "serial" not in h, "no serial number kept"
        assert not e.alert(s, "pd_health")
        # grown defects: a warning, acknowledged as the new reference
        set_fake(e, smart={"megaraid,2": {"grown": 3}})
        s = e.wait(lambda s: e.alert(s, "pd_health"), "grown defect list")
        a = e.alert(s, "pd_health")
        eq((a["sev"], a["params"]["slot"], a["params"]["realloc"], a["params"]["reallocWas"]), ("warn", "252:2", 3, 0), "reallocated sectors")
        assert "notify:pd_health" in e.notes()
        st, j = e.cgi("POST", "m=ack", {"id": a["id"]})
        e.wait(lambda s: not e.alert(s, "pd_health"), "acknowledged: new reference")
        e.refresh()
        time.sleep(3)
        assert not e.alert(e.state(), "pd_health"), "3 reallocated sectors are the reference now"
        # media errors grow, then the disk predicts its failure: critical
        set_fake(e, media={"1": 2})
        s = e.wait(lambda s: e.alert(s, "pd_health"), "media errors")
        eq((e.alert(s, "pd_health")["params"]["slot"], e.alert(s, "pd_health")["params"]["media"]), ("252:1", 2), "media errors on 252:1")
        set_fake(e, smart={"megaraid,2": {"grown": 3, "health": "FAILURE PREDICTION THRESHOLD EXCEEDED: ascq=0x5d"}})
        s = e.wait(lambda s: any(a["rule"] == "pd_health" and a["sev"] == "crit" for a in s["alerts"]), "disk predicts its failure")
        # disk temperature
        set_fake(e, pdTemps=[39, 41, 42, 57])
        s = e.wait(lambda s: e.alert(s, "pd_temp"), "hot disk")
        eq((e.alert(s, "pd_temp")["sev"], e.alert(s, "pd_temp")["params"]["slot"]), ("warn", "252:3"), "57 °C: warning")
        set_fake(e, pdTemps=[39, 41, 42, 62])
        e.wait(lambda s: e.alert(s, "pd_temp") and e.alert(s, "pd_temp")["sev"] == "crit", "62 °C: critical")
        set_fake(e, pdTemps=[39, 41, 42, 53])
        time.sleep(3)
        assert e.alert(e.state(), "pd_temp"), "53 °C: within the 3 °C margin, still on"
        set_fake(e, pdTemps=[39, 41, 42, 45])
        e.wait(lambda s: not e.alert(s, "pd_temp"), "cooled down")
        rows = (e.work / "var/history/disks.csv").read_text().splitlines()
        assert any(r.endswith(",252:3,62") for r in rows), rows[-5:]
        # maintenance settings of the card
        bg, cv = e.card(e.state(), RAID)["raid"]["bg"], e.card(e.state(), RAID)["raid"]["cv"]
        eq((bg.get("patrolMode"), bg.get("ccMode"), cv.get("learnMode")), ("Auto", "Sequential", "Transparent"), "maintenance modes")
        # the diagnostic: smartctl output without the serial numbers
        txt = (e.work / "var/run/storcli/smart-0000:02:00.0-megaraid2.txt").read_text()
        assert "WFK02A7Q" not in txt and "Serial number: ***" in txt.replace("  ", " ").replace("  ", " "), txt[:400]
    finally:
        e.close()


@test
def enclosures_and_backplane_bays():
    e = Env("mockup")
    try:
        s = e.wait(lambda s: e.card(s, HBA).get("enclosures") and e.card(s, HBA).get("bays"), "enclosures")
        enc = e.card(s, HBA)["enclosures"][0]
        eq((enc["eid"], enc["prodId"], len(enc["fanList"]), len(enc["psus"]), enc["temps"][0]["temp"]), (2, "BPN-SAS3-826EL1", 3, 2, 31), "SES backplane")
        raid_enc = e.card(s, RAID)["enclosures"][0]
        assert raid_enc["virtual"], raid_enc
        bays = e.card(s, HBA)["bays"][0]["slots"]
        eq([b.get("dev", "") for b in bays], ["sda", "sdb", "sdc", "sdd", "sde", "sdf", "", ""], "disks in bays")
        assert not e.alert(s, "enclosure")
        set_fake(e, fan1="Failed")
        s = e.wait(lambda s: e.alert(s, "enclosure"), "failed fan")
        assert "fan 1 Failed" in e.alert(s, "enclosure")["params"]["what"], e.alert(s, "enclosure")
        set_fake(e, fan1="OK")
        e.wait(lambda s: not e.alert(s, "enclosure"), "fan back")
        fake_hw.w(e.work / "sys/class/enclosure/0:0:99:0/Slot04/fault", 1)
        e.refresh()
        s = e.wait(lambda s: e.alert(s, "enclosure"), "fault LED of a bay")
        eq(e.alert(s, "enclosure")["params"]["dev"], "sde", "bay of sde")
    finally:
        e.close()


@test
def locate_led_and_alarm():
    e = Env("mockup")
    try:
        e.wait(lambda s: e.card(s, RAID).get("storcliCtl") == 1 and e.card(s, HBA).get("bays"), "mapped")
        log = e.work / "actions.log"
        st, j = e.cgi("POST", "m=action", {"card": RAID, "act": "locate_on", "slot": "252:2"})
        assert st == 200 and j.get("ok"), j
        assert "storcli /c1/e252/s2 start locate" in log.read_text()
        s = e.wait(lambda s: s.get("locates", {}).get(RAID + "|252:2"), "locate remembered")
        assert s["locates"][RAID + "|252:2"]["until"] > time.time() + 25 * 60
        st, j = e.cgi("POST", "m=action", {"card": RAID, "act": "locate_off", "slot": "252:2"})
        assert j.get("ok") and "storcli /c1/e252/s2 stop locate" in log.read_text(), j
        e.wait(lambda s: not s.get("locates"), "locate forgotten")
        # a disk on the HBA: the kernel's enclosure class
        st, j = e.cgi("POST", "m=action", {"card": HBA, "act": "locate_on", "dev": "sdd"})
        assert j.get("ok"), j
        eq((e.work / "sys/class/enclosure/0:0:99:0/Slot03/locate").read_text().strip(), "1", "bay 3 blinking")
        st, j = e.cgi("POST", "m=action", {"card": HBA, "act": "locate_off", "dev": "sdd"})
        eq((e.work / "sys/class/enclosure/0:0:99:0/Slot03/locate").read_text().strip(), "0", "bay 3 off")
        st, j = e.cgi("POST", "m=action", {"card": HBA, "act": "locate_on", "dev": "sdz"})
        eq(j.get("error"), "no_bay", "unknown disk")
        st, j = e.cgi("POST", "m=action", {"card": RAID, "act": "silence"})
        assert j.get("ok") and "set alarm=silence" in log.read_text(), j
        st, j = e.cgi("POST", "m=action", {"card": RAID, "act": "delete"})
        eq((st, j.get("error")), (400, "action_not_allowed"), "only locate and silence")
        st, j = e.cgi("GET", "m=action", {"card": RAID, "act": "silence"})
        eq(st, 405, "POST only")
        ev = [x["code"] for x in e.state()["events"]]
        assert "locate_on" in ev and "locate_off" in ev and "silence" in ev, ev
        # the helper checks every argument itself
        for bad, err in [({"act": "locate_on", "tool": "ses", "encl": "..", "comp": "Slot00"}, "bad_bay"),
                         ({"act": "locate_on", "tool": "ses", "encl": "0:0:99:0", "comp": "../../x"}, "bad_bay"),
                         ({"act": "flash", "tool": "storcli", "ctl": 1}, "action_not_allowed"),
                         ({"act": "locate_on", "tool": "storcli", "ctl": 1, "eid": 252, "slot": 999}, "bad_disk"),
                         ({"act": "locate_on", "tool": "ssacli", "ctl": 0, "pd": "1I:1:1;reboot"}, "bad_disk"),
                         ({"act": "silence", "tool": "ses", "encl": "0:0:99:0", "comp": "Slot00"}, "action_not_allowed"),
                         ({"act": "locate_on", "tool": "sh", "ctl": 0}, "tool_not_allowed")]:
            r = e.helper(dict(bad, op="action"))
            eq((r.get("ok"), r.get("error")), (False, err), json.dumps(bad))
        for bad, err in [({"addr": "../../etc", "kind": "megaraid", "n": 0}, "bad_address"), ({"addr": RAID, "kind": "sat", "n": 0}, "bad_kind"),
                         ({"addr": RAID, "kind": "megaraid", "n": 300}, "bad_disk")]:
            r = e.helper(dict(bad, op="smart"))
            eq((r.get("ok"), r.get("error")), (False, err), json.dumps(bad))
    finally:
        e.close()


@test
def hpe_disks_through_cciss_and_locate():
    e = vendors_env()
    try:
        s = e.wait(lambda s: all(p.get("health") for p in e.card(s, HPE)["raid"]["pds"]), "SMART of the P420i's disks")
        for p in e.card(s, HPE)["raid"]["pds"]:
            eq((p["health"]["ok"], p["health"]["hours"], p["health"]["pending"]), (True, 27840, 0), p["slot"])
        # matched by serial number: disk index n is the drive whose serial is KXG0<n+1>ABCD
        st, j = e.cgi("POST", "m=action", {"card": HPE, "act": "locate_on", "slot": "1I:1:2"})
        assert j.get("ok"), j
        assert "ssacli ctrl slot=0 pd 1I:1:2 modify led=on" in (e.work / "actions.log").read_text()
        st, j = e.cgi("POST", "m=action", {"card": ARECA, "act": "locate_on", "slot": "1"})
        eq(j.get("error"), "not_supported", "cli64: no locate")
    finally:
        e.close()


@test
def history_export_csv():
    e = Env("mockup")
    try:
        e.wait(lambda s: pd(s, "252:0").get("health"), "a full read")
        st, csv = e.cgi("GET", "m=export&what=temps&days=30")
        lines = csv.splitlines()
        eq((st, lines[0]), (200, "time,card,temperature_c"), "card temperatures")
        assert any(",0000:02:00.0,71" in l for l in lines[1:]), lines[:4]
        assert lines[1][:4].isdigit() and "-" in lines[1][:10], "local time, not epoch"
        st, csv = e.cgi("GET", "m=export&what=disks")
        assert csv.startswith("time,card,slot,temperature_c") and ",252:2,42" in csv, csv[:300]
        st, csv = e.cgi("GET", "m=export&what=ports")
        assert csv.startswith("time,card,port,"), csv[:100]
        st, j = e.cgi("GET", "m=temps&hours=720")
        assert j["ok"] and j["rows"], j
    finally:
        e.close()


@test
def no_enclosure_and_merged_hours():
    """An HBA with plain cables answers "Enclosure not found": no failure, not asked again for hours."""
    e = Env()
    try:
        calls = e.work / "calls.log"
        e.wait(lambda s: calls.exists() and calls.read_text().count("/c0 eall") == 1 and e.card(s, "0000:01:00.0").get("enclosures"), "backplane read")
        st = json.loads((e.work / "fake.json").read_text()); st["backplane"] = False
        (e.work / "fake.json").write_text(json.dumps(st))
        e.refresh()
        e.wait(lambda s: e.card(s, "0000:01:00.0").get("enclosures") == [], "enclosure gone")
        e.refresh()
        e.wait(lambda s: calls.read_text().count("/c1 eall") >= 3, "a second read")
        eq(calls.read_text().count("/c0 eall"), 2, "not asked again after 'Enclosure not found'")
        # a monitor restart writes an hour twice: the two parts are added together
        now = int(time.time()) // 3600 * 3600 - 3600
        (e.work / "var/history/phy-hours.csv").write_text(f"{now},0000:03:00.0,3,2,0,1,0\n{now},0000:03:00.0,3,5,0,0,0\n{now},0000:03:00.0,4,1,0,0,0\n")
        st, j = e.cgi("GET", "m=phyhours&card=0000:03:00.0&phy=3&days=1")
        eq(j["rows"], [[now, 7, 0, 1, 0]], "hour rows merged")
        st, text = e.cgi("GET", "m=export&what=ports&days=1")
        eq(len([l for l in text.splitlines() if ",0000:03:00.0,3," in l]), 1, "one CSV row for the hour")
        assert ",0000:03:00.0,3,7,0,1,0" in text, text
    finally:
        e.close()


@test
def pcie_slot_and_motherboard_limit():
    """A Gen3 ×8 card in an x16 slot wired ×4 is limited by the slot, not reduced; the BIOS slot table names the slots."""
    e = Env()
    try:
        s = e.wait(lambda s: e.card(s, RAID)["pcie"].get("slotName") and e.card(s, HBA)["pcie"].get("slotName"), "BIOS slots matched")
        hba, mr = e.card(s, HBA)["pcie"], e.card(s, RAID)["pcie"]
        # PCIE1: matched by the card's address; SMBIOS 3.4 physical width x16 wins over the type's x8
        eq((hba["slotName"], hba["slotSize"], hba["slotWidth"], hba["slotGen"]), ("PCIE1", 16, 16, 3), "HBA slot")
        eq((hba["portMaxGen"], hba["portMaxWidth"], hba["bestWidth"]), (3, 16, 8), "HBA: the card is the limit")
        assert not hba["portLimits"] and not hba["reduced"]
        # PCIE3: matched by the root port's address (older 2.6 entry), x16 slot wired x4
        eq((mr["slotName"], mr["slotSize"], mr["slotWidth"]), ("PCIE3", 16, 4), "RAID slot")
        eq((mr["width"], mr["maxWidth"], mr["portMaxWidth"], mr["bestWidth"]), (4, 8, 4, 4), "RAID link")
        assert mr["portLimits"], "the slot holds the card back"
        assert not mr["reduced"], "not a fault: the link is the best both ends allow"
        assert not e.alert(s, "pcie_reduced"), "no reduced-link alert"
        eq([x["name"] for x in s["pciSlots"]], ["PCIE1", "PCIE3"], "slot table in the state")
        # the helper rejects nothing here, but reads only the table: no argument is used
        r = e.helper({"op": "slots", "path": "../../etc/shadow"})
        eq(len(r["slots"]), 2, "slots op ignores arguments")
    finally:
        e.close()


@test
def root_command_refuses_without_unit():
    """sta root (the Task Scheduler line): one ERR line and exit 1 when not root or when the unit is not installed."""
    r = subprocess.run([BIN, "root"], capture_output=True, text=True, timeout=30)
    assert r.returncode == 1, (r.returncode, r.stdout, r.stderr)
    want = "is not installed" if os.geteuid() == 0 else "run it as root"
    assert r.stdout.startswith("ERR ") and want in r.stdout, r.stdout


@test
def bandwidth_in_use_from_disk_counters():
    """m=io returns the raw counters of every disk; the monitor turns them into bytes per second per card, with peaks."""
    e = Env()
    try:
        s = e.state()
        devs = e.card(s, HBA)["blockDevs"]
        assert len(devs) == 6, devs
        def put(sectors):
            for d in devs:
                (e.work / "sys/block" / d / "stat").write_text(f"100 0 {sectors} 0 50 0 {sectors // 4} 0 0 0 0\n")
        put(1000)
        st, j = e.cgi("GET", "m=io")
        assert st == 200 and j["ok"] and j["ms"] > 0, j
        eq(j["devs"][devs[0]], [1000, 250], "read and written sectors")
        e.refresh()
        time.sleep(6)
        put(1000 + 2_000_000)   # ~1 GB read per disk
        t0 = time.time()
        e.refresh()
        s = e.wait(lambda s: e.card(s, HBA).get("io", {}).get("rd", 0) > 0, "bandwidth from the counters")
        io = e.card(s, HBA)["io"]
        per = 2_000_000 * 512 * len(devs)
        assert per / (io["interval"] + 1) <= io["rd"] <= per / max(1, io["interval"] - 1), io
        assert abs(io["wr"] - io["rd"] / 4) < io["rd"] * 0.01, io
        assert abs(io["peak24"] - (io["rd"] + io["wr"])) <= 2, ("the only sample is the 24 h peak", io)
        assert io["peak7"] == io["peak24"] and io["spark"], io
        assert "rd" not in e.card(s, RAID).get("io", {}) or e.card(s, RAID)["io"]["rd"] == 0, "the RAID card's disks did not move"
    finally:
        e.close()


# ---------------------------------------------------------------------------- the first real box
@test
def nas918_pcie_from_config_twin_controllers_sata():
    """XPEnology DS918+ (kernel 4.4, no link files), SAS 9300-16i = 2 x SAS3008 behind a switch."""
    e = Env("nas918", temps=False)
    try:
        s = e.wait(lambda s: all(c["pcie"]["source"] == "config" for c in s["cards"]), "PCIe link through the helper")
        a, b = e.card(s, "0000:03:00.0"), e.card(s, "0000:05:00.0")
        for c in (a, b):
            eq((c["pcie"]["gen"], c["pcie"]["width"], c["pcie"]["maxGen"], c["pcie"]["maxWidth"]), (3, 8, 3, 8), "slot link")
            eq(c["pcie"]["slot"], "0000:01:00.0", "slot = switch upstream port"); assert c["pcie"]["viaSwitch"]
            assert not c["pcie"]["reduced"]
            eq(c["boardGroup"], "0000:03:00.0", "board group")
        # the motherboard end (root port capability, through the helper) and the BIOS slot table
        s = e.wait(lambda s: all(c["pcie"].get("slotName") for c in s["cards"]), "BIOS slot matched")
        for c in s["cards"]:
            l = c["pcie"]
            eq((l["portMaxGen"], l["portMaxWidth"]), (3, 16), "root port capability")
            eq((l["slotName"], l["slotSize"], l["slotWidth"], l["slotGen"]), ("PCIEX16_1", 16, 16, 3), "BIOS slot")
            eq((l["bestGen"], l["bestWidth"]), (3, 8), "best link = the card's ×8"); assert not l["portLimits"] and not l["reduced"]
        eq(a["drives"], {"hdd": 8}, "chip 1 drives"); eq(b.get("drives"), {}, "chip 2: none")
        eq(a["name"], "SAS 9300-16i (1/2)", "name"); eq(b["name"], "SAS 9300-16i (2/2)", "name")
        eq((a["tool"], a["toolPackage"]), ("storcli", "p28"), "SAS3008 -> storcli P28 (P39 dropped SAS3)")
        eq([k["name"] for k in a["connectors"]], ["C0", "C1"], "connectors 1"); eq([k["name"] for k in b["connectors"]], ["C2", "C3"], "connectors 2")
        eq(a["sataDisks"], 8, "SATA disks behind mpt3sas (vendor WDC)"); eq(a["ports"][3]["disk"]["model"], "HUH721010ALE604", "port 3")
        assert "_tracer" not in a, "the board serial stays out of the state"
        assert "SP00004321" not in json.dumps(s)
        fw = [r for r in s["firmware"] if r["state"] == "newer"]
        eq(len(fw), 4, "firmware + BIOS rows of both controllers")
        eq(e.notes().count("notify:firmwareNewer"), 1, "one notification for the board")
        evs = [x for x in s["events"] if x["code"] == "firmware_newer"]
        eq(sorted(x["params"]["component"] for x in evs), ["bios", "firmware"], "one firmware and one BIOS event for the board")
        st, text = e.cgi("GET", "m=diag")
        assert "SP00004321" not in text and "***4321" in text, "board tracer masked"
        r = e.helper({"op": "pcie", "addr": "../../etc"})
        assert not r["ok"], r
        r = e.helper({"op": "pcie", "addr": "0000:09:00.0"})
        assert not r["ok"], r
    finally:
        e.close()


@test
def nas918_without_helper_has_no_link():
    e = Env("nas918", helper=False)
    try:
        s = e.state()
        for c in s["cards"]:
            eq(c["pcie"]["gen"], 0, "no link without the helper"); eq(c["pcie"]["source"], "", "source")
    finally:
        e.close()


@test
def storcli_outputs_are_masked():
    e = Env()
    try:
        sample = '{"SN" : "ZA1B2C3D", "WWN" : "5000CCA2000A1B2C", "Inquiry Data" : "5a 04 31 4b 59 4a", "Host Name" : "MYNASNAME", "Model" : "X"}'
        (e.work / "var/run/storcli/c9-test.json").write_text(sample)
        with open(e.work / "var/debug.log", "a") as f:
            f.write("2026-12-16 00:35:08.364 [kmsg] scsi 6:0:0:0: SATA: handle(0x000a), sas_addr(0x4433221102000000), phy(2), device_name(0x5000cca255e9c197)\n")
        st, text = e.cgi("GET", "m=diag")
        assert "ZA1B2C3D" not in text and "5000CCA2000A1B2C" not in text and "31 4b 59 4a" not in text, "masked"
        assert "MYNASNAME" not in text and "5000cca255e9c197" not in text, "host name and kernel WWN masked"
        assert "device_name(0x***c197)" in text
        assert "***1B2C" in text and "(removed)" in text
    finally:
        e.close()


# ---------------------------------------------------------------------------- API
@test
def settings_are_sanitized():
    e = Env()
    try:
        st, j = e.cgi("GET", "m=state")
        s = j["settings"]
        s["temps"]["hba"]["warn"] = 500
        s["critical"]["shutdown"] = True
        s["link"]["warn"] = -4
        s["storcli"]["accepted"] = "forged"
        s["intervals"]["links"] = 1
        s["unknown"] = {"x": 1}
        s["cables"] = {"0000:01:00.0|C0": "bp8087", "x|C1": "rm -rf", "bad key!": "fanout", "y|C2": "jbod"}
        st, j = e.cgi("POST", "m=settings", s)
        assert st == 200 and j["ok"], j
        c = j["settings"]
        assert c["temps"]["hba"]["warn"] <= 120, c["temps"]
        eq(c["critical"]["shutdown"], False, "shutdown stays off in the read-only beta")
        assert c["link"]["warn"] >= 1, c["link"]
        assert c["intervals"]["links"] >= 10, c["intervals"]
        assert c["storcli"].get("accepted") in (None, "", False), "acceptance only through m=install"
        assert "unknown" not in c
        eq(c["cables"], {"0000:01:00.0|C0": "bp8087", "y|C2": "jbod"}, "cable choices: known kinds and plain keys only")
        assert json.loads((e.work / "var/settings.json").read_text()) == c
        st, j = e.cgi("POST", "m=settings", None)
        st2, j2 = e.cgi("GET", "m=nothing")
        eq(st2, 405, "unknown GET")
        env = dict(e.env, REQUEST_METHOD="POST", QUERY_STRING="m=settings", CONTENT_LENGTH="5")
        out = subprocess.run([e.bin, "cgi"], input=b"{nope", capture_output=True, env=env).stdout
        assert out.split()[1] == b"400", out[:80]
    finally:
        e.close()


@test
def diagnostic_bundle_masks_serials():
    e = Env()
    try:
        st, text = e.cgi("GET", "m=diag")
        eq(st, 200, "m=diag")
        assert isinstance(text, str)
        for sec in ("===== adapters", "===== root helper", "===== state", "===== settings", "sas_phy", "storcli"):
            assert sec in text, sec
        for serial in ("SP52814467", "SK84203617", "WFK00A7Q"):
            assert serial not in text, f"serial {serial} in the diagnostic"
        assert "4467" in text, "last digits kept"
    finally:
        e.close()


@test
def stable_build_has_no_diagnostic():
    if not STABLE:
        print("        (no stable binary given)")
        return
    e = Env(binary=STABLE)
    try:
        st, j = e.cgi("GET", "m=diag")
        assert st != 200, "the stable build must not serve the diagnostic"
        st, j = e.cgi("GET", "m=state")
        eq(j["beta"], False, "beta flag")
    finally:
        e.close()


@test
def firmware_check_and_test_notification():
    e = Env()
    try:
        st, j = e.cgi("POST", "m=firmwareCheck", {})
        assert j["ok"] and j["result"] == "ok", j
        bad = dict(e.env, STA_FW_INDEX_URL="file:///nonexistent/index.json")
        env = dict(bad, REQUEST_METHOD="POST", QUERY_STRING="m=testNotify", CONTENT_LENGTH="2")
        out = subprocess.run([e.bin, "cgi"], input=b"{}", capture_output=True, env=env).stdout
        assert b'"ok":true' in out.replace(b" ", b""), out
        assert "notify:test" in e.notes()
    finally:
        e.close()


@test
def firmware_of_other_vendors():
    e = Env("vendors", temps=False)
    try:
        s = e.wait(lambda s: len([r for r in s.get("firmware", []) if r.get("vendor")]) >= 3, "vendor firmware rows")
        row = {r["card"]: r for r in s["firmware"] if r["component"] == "firmware"}
        eq((row[HPE]["vendor"], row[HPE]["state"], row[HPE]["latest"]), ("HPE", "current", "8.32"), "HPE P420i on 8.32")
        eq((row[PQI]["vendor"], row[PQI]["state"], row[PQI]["confirmed"]), ("Microchip", "newer", False), "Adaptec 3154-8i, unconfirmed")
        eq((row[ARECA]["vendor"], row[ARECA]["state"], row[ARECA]["latest"]), ("Areca", "newer", "1.75"), "Areca V1.56 -> 1.75")
        e.wait(lambda s: "notify:firmwareNewer" in e.notes(), "notification for the confirmed version")
        notes = e.notes()
        assert "1.75" in notes and "7.41" not in notes, "an unconfirmed version is never notified: " + notes
    finally:
        e.close()


# ---------------------------------------------------------------------------- root helper
@test
def helper_refuses_unknown_queries():
    e = Env()
    try:
        r = e.helper({"op": "storcli", "q": "all", "ctl": 0})
        assert r["ok"], r
        for bad in ({"op": "storcli", "q": "delete", "ctl": 0}, {"op": "storcli", "q": "all", "ctl": 99},
                    {"op": "storcli", "q": "all", "ctl": -1}, {"op": "storcli", "q": "all /c0 set", "ctl": 0}, {"op": "shell", "cmd": "id"},
                    {"op": "install", "key": "p39"}, {"op": "install", "key": "evil", "accept": True}):
            r = e.helper(bad)
            assert not r.get("ok"), (bad, r)
        r = e.helper({"op": "ping"})
        assert r["ok"] and [p["key"] for p in r["packages"]] == ["p39", "p28", "perc7.2313", "ssacli6.60", "arcconf5.09", "arcconf3.07"], r
        for bad in ({"op": "tool", "tool": "ssacli", "q": "delete", "ctl": 0}, {"op": "tool", "tool": "bash", "q": "detail", "ctl": 0},
                    {"op": "tool", "tool": "arcconf", "q": "ad", "ctl": 99}, {"op": "tool", "tool": "cli64", "q": "sys", "ctl": "1; id"},
                    {"op": "install", "key": "ssacli6.60", "accept": True, "source": "upload"},
                    {"op": "install", "key": "arcconf5.09", "accept": True, "source": "download"},
                    {"op": "install", "key": "arcconf5.09", "accept": True, "source": "/etc/passwd"},
                    {"op": "remove", "tool": "../../etc"}):
            r = e.helper(bad)
            assert not r.get("ok"), (bad, r)
    finally:
        e.close()


# ---------------------------------------------------------------------------- storcli installer
def synthetic_package(dirpath):
    """A Broadcom-like archive: zip → rpm → xz → cpio newc → ./opt/MegaRAID/storcli/storcli64"""
    binary = b"\x7fELF\x02\x01\x01" + os.urandom(4000)

    def newc(name, data, mode=0o100755):
        nb = name.encode() + b"\0"
        h = "070701" + "".join(f"{v:08x}" for v in (1, mode, 0, 0, 1, 0, len(data), 0, 0, 0, 0, len(nb), 0))
        rec = h.encode() + nb
        rec += b"\0" * (-len(rec) % 4) + data
        return rec + b"\0" * (-len(rec) % 4)
    cpio = newc("./opt/MegaRAID/storcli/storcli64", binary) + newc("TRAILER!!!", b"", 0)
    payload = lzma.compress(cpio, format=lzma.FORMAT_XZ, check=lzma.CHECK_CRC64)
    lead = b"\xed\xab\xee\xdb" + b"\0" * 92
    hdr = b"\x8e\xad\xe8\x01" + b"\0" * 4 + (0).to_bytes(4, "big") + (0).to_bytes(4, "big")
    rpm = lead + hdr + hdr + payload
    zp = Path(dirpath) / "STORCLI_TEST.zip"
    with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("STORCLI_TEST/Unified_storcli_all_os/Linux/storcli-007.0000.0000.0000-1.noarch.rpm", rpm)
        z.writestr("STORCLI_TEST/Unified_storcli_all_os/ThirdPartyLicenseNotice.pdf", b"%PDF-1.4 licence")
    return zp, hashlib.sha256(zp.read_bytes()).hexdigest(), hashlib.sha256(binary).hexdigest()


def install_env(sha=None):
    d = Path(tempfile.mkdtemp(prefix="sta-pkg-"))
    zp, digest, bsha = synthetic_package(d)
    e = Env(extra={"STA_PKG_URL": "file://" + str(zp), "STA_PKG_SHA": sha or digest,
                   "STA_PKG_INNER": "STORCLI_TEST/Unified_storcli_all_os/Linux/storcli-007.0000.0000.0000-1.noarch.rpm"})
    return e, d, bsha


def synthetic_rpm(member, binary, compress="gzip", extra=()):
    """An RPM whose payload is a cpio newc archive, compressed with gzip (HPE) or xz (Broadcom, Microchip)."""
    def newc(name, data, mode=0o100755):
        nb = name.encode() + b"\0"
        h = "070701" + "".join(f"{v:08x}" for v in (1, mode, 0, 0, 1, 0, len(data), 0, 0, 0, 0, len(nb), 0))
        rec = h.encode() + nb
        rec += b"\0" * (-len(rec) % 4) + data
        return rec + b"\0" * (-len(rec) % 4)
    cpio = b"".join(newc("./" + n, d, 0o100644) for n, d in extra) + newc("./" + member, binary) + newc("TRAILER!!!", b"", 0)
    payload = gzip.compress(cpio) if compress == "gzip" else lzma.compress(cpio, format=lzma.FORMAT_XZ, check=lzma.CHECK_CRC64)
    lead = b"\xed\xab\xee\xdb" + b"\0" * 92
    hdr = b"\x8e\xad\xe8\x01" + b"\0" * 4 + (0).to_bytes(4, "big") + (0).to_bytes(4, "big")
    return lead + hdr + hdr + payload


def wait_install(e):
    end = time.time() + 60
    while time.time() < end:
        st, j = e.cgi("GET", "m=installStatus")
        s = (j.get("install") or {}) if isinstance(j, dict) else {}
        if s.get("state") in ("done", "error"):
            return s
        time.sleep(0.5)
    raise AssertionError("installation did not finish")


@test
def install_and_remove_storcli():
    e, d, bsha = install_env()
    try:
        st, j = e.cgi("POST", "m=install", {"key": "p39"})
        eq(st, 400, "without the licence acceptance")
        st, j = e.cgi("POST", "m=install", {"key": "p99", "accept": True})
        eq(st, 400, "unknown package")
        st, j = e.cgi("POST", "m=install", {"key": "p39", "accept": True})
        assert st == 200 and j["ok"], j
        s = wait_install(e)
        eq(s["state"], "done", f"install: {s}")
        target = e.work / "opt/MegaRAID/storcli/storcli64"
        eq(hashlib.sha256(target.read_bytes()).hexdigest(), bsha, "installed program")
        assert os.stat(target).st_mode & 0o777 == 0o755
        assert (target.parent / "ThirdPartyLicenseNotice.pdf").exists()
        marker = json.loads((target.parent / ".installed-by-storageadapter.json").read_text())
        eq(marker["acceptedBy"], "dev", "marker user"); eq(marker["binarySha256"], bsha, "marker sha")
        settings = json.loads((e.work / "var/settings.json").read_text())
        assert settings["storcli"]["accepted"] and settings["storcli"]["acceptedBy"] == "dev", settings["storcli"]
        assert "licence accepted by dev" in (e.work / "var/sta.log").read_text()
        # removal refuses a program changed since
        target.write_bytes(b"\x7fELFchanged")
        st, j = e.cgi("POST", "m=remove", {})
        assert not j["ok"] and j.get("error") == "binary_changed", j
        target.write_bytes(b"")
        target.unlink()
        st, j = e.cgi("POST", "m=remove", {})
        assert j["ok"], j
        assert not (target.parent / ".installed-by-storageadapter.json").exists()
        st, j = e.cgi("POST", "m=remove", {})
        assert not j["ok"] and j.get("error") == "not_installed_by_app", j
    finally:
        e.close()
        shutil.rmtree(d, ignore_errors=True)


@test
def install_refuses_a_wrong_checksum():
    e, d, _ = install_env(sha="0" * 64)
    try:
        st, j = e.cgi("POST", "m=install", {"key": "p28", "accept": True})
        assert j["ok"], j
        s = wait_install(e)
        eq(s["state"], "error", "state"); eq(s["error"], "checksum_mismatch", "error")
        assert not (e.work / "opt/MegaRAID/storcli/storcli64").exists(), "nothing installed"
        assert "REFUSED" in (e.work / "var/sta.log").read_text() + (e.work / "helper/helper.log").read_text()
    finally:
        e.close()
        shutil.rmtree(d, ignore_errors=True)


@test
def extract_real_broadcom_archive():
    z = os.environ.get("STA_REAL_ZIP")
    if not z:
        print("        (STA_REAL_ZIP not set: skipped)")
        return
    out = Path(tempfile.mkdtemp(prefix="sta-x-"))
    try:
        name = zipfile.ZipFile(z).namelist()
        rpm = next(n for n in name if n.endswith(".rpm") and "/Linux/" in n)
        key = "p28" if "P28" in os.path.basename(z) else "p39"
        r = subprocess.run([BIN, "extract", z, key, str(out / "storcli64")], capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
        assert (out / "storcli64").read_bytes()[:4] == b"\x7fELF"
    finally:
        shutil.rmtree(out, ignore_errors=True)


@test
def extract_real_hpe_rpm():
    z = os.environ.get("STA_REAL_SSACLI")
    if not z:
        print("        (STA_REAL_SSACLI not set: skipped)")
        return
    out = Path(tempfile.mkdtemp(prefix="sta-x-"))
    try:
        r = subprocess.run([BIN, "extract", z, "ssacli6.60", str(out / "ssacli")], capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
        assert (out / "ssacli").read_bytes()[:4] == b"\x7fELF" and "licence 19870 bytes" in r.stdout, r.stdout
    finally:
        shutil.rmtree(out, ignore_errors=True)


# ---------------------------------------------------------------------------- other vendors
def vendors_env():
    e = Env("vendors", temps=False)
    e.wait(lambda s: all(c.get("temp") is not None for c in s["cards"] if c["tool"] in ("ssacli", "arcconf", "cli64"))
           and all(c.get("raid", {}).get("vds") for c in s["cards"] if c["tool"] in ("ssacli", "arcconf", "cli64")), "vendor tools read")
    return e


HPE, PQI, ARECA, PERC = "0000:04:00.0", "0000:06:00.0", "0000:07:00.0", "0000:08:00.0"


@test
def vendor_cards_are_read_with_their_tools():
    e = vendors_env()
    try:
        s = e.state()
        h, a, r, p = (e.card(s, x) for x in (HPE, PQI, ARECA, PERC))
        eq([c["tool"] for c in (h, a, r, p)], ["ssacli", "arcconf", "cli64", "perccli"], "tools")
        eq([c["vendor"] for c in (h, a, r, p)], ["HPE", "Microchip", "Areca", "Dell"], "vendors")
        eq([c["toolPackage"] for c in (h, a, r, p)], ["ssacli6.60", "arcconf5.09", "", "perc7.2313"], "package proposed from the card model")
        eq(p["oem"], "1028", "PERC is an OEM card")
        # HPE: controller, RAID 1+0 of 4 drives, capacitor
        eq(h["temp"], 72, "HPE temperature"); eq(h["storcli"]["model"], "Smart Array P420i", "model"); eq(h["fw"], "8.32", "fw")
        vd = h["raid"]["vds"][0]
        eq((vd["type"], vd["stateKey"], vd["osDev"]), ("RAID10", "optimal", "/dev/sdh"), "HPE logical drive")
        eq(len(vd["pds"]), 4, "members"); eq([d["stateKey"] for d in h["raid"]["pds"]], ["online"] * 4, "HPE drives")
        eq(h["raid"]["pds"][1]["temp"], 34, "drive temperature"); eq(h["raid"]["cv"]["state"], "OK", "capacitor")
        eq(len(h["ports"]), 4, "a light per drive")
        # Microchip: RAID 5, enclosure device skipped, supercap
        eq(a["temp"], 52, "Adaptec temperature"); eq(a["storcli"]["model"], "Adaptec SmartRAID 3154-8i", "model")
        eq(a["storcli"]["fw"], "4.72-0", "fw"); eq(a["raid"]["vds"][0]["type"], "RAID5", "level")
        eq(len(a["raid"]["pds"]), 4, "hard drives only"); eq(a["raid"]["cv"]["state"], "Optimal", "backup unit")
        # Areca: RAID 6, a free disk, per-disk temperatures, battery
        eq(r["temp"], 47, "Areca temperature"); eq(r["storcli"]["model"], "ARC-1883", "model"); eq(r["fw"], "V1.56", "fw")
        eq(r["raid"]["vds"][0]["type"], "Raid6", "level"); eq(r["raid"]["vds"][0]["stateKey"], "optimal", "state")
        eq([d["stateKey"] for d in r["raid"]["pds"]], ["online"] * 4 + ["unconfigured"], "Areca disks")
        eq(r["raid"]["pds"][0]["temp"], 30, "disk temperature"); eq(r["raid"]["cv"]["charge"], 100, "battery")
        assert not s.get("alerts"), s.get("alerts")
        # the diagnostic file masks the serial numbers of the text outputs
        st, text = e.cgi("GET", "m=diag")
        for serial in ("001438031A8B2F0", "7A4613A4E3C", "1100-2116-6633", "ZC1AB2C1", "CZJ3340ABC"):
            assert serial not in text, serial
        assert "ssacli-c0-detail.txt" in text and "arcconf-c1-pd.txt" in text and "cli64-c1-disk.txt" in text
    finally:
        e.close()


@test
def vendor_degraded_arrays_raise_alerts():
    e = vendors_env()
    try:
        st = json.loads((e.work / "fake.json").read_text())
        st.update(hpeLd="Interim Recovery Mode", hpePd2="Failed", adaptecLd="Degraded", adaptecPd2="Failed", arecaVs="Degraded")
        (e.work / "fake.json").write_text(json.dumps(st))
        e.refresh()
        s = e.wait(lambda s: len([a for a in s["alerts"] if a["rule"] == "vd_degraded"]) == 3, "three degraded arrays")
        cards = sorted(a["card"] for a in s["alerts"] if a["rule"] == "pd_failed")
        eq(cards, [HPE, PQI], "failed drives")
        eq(e.card(s, HPE)["raid"]["vds"][0]["stateKey"], "degraded", "HPE interim recovery")
    finally:
        e.close()


def run_install(e, key, body_extra=None):
    st, j = e.cgi("POST", "m=install", dict({"key": key, "accept": True}, **(body_extra or {})))
    assert st == 200 and j["ok"], (st, j)
    return wait_install(e)


def upload(e, key, data, chunk=3000):
    for off in range(0, len(data), chunk):
        part = data[off:off + chunk]
        last = off + chunk >= len(data)
        env = dict(e.env, REQUEST_METHOD="POST", QUERY_STRING=f"m=upload&key={key}&offset={off}" + ("&done=1" if last else ""),
                   CONTENT_LENGTH=str(len(part)))
        out = subprocess.run([e.bin, "cgi"], input=part, capture_output=True, env=env, timeout=30).stdout
        j = json.loads(out.partition(b"\r\n\r\n")[2])
        assert j.get("ok"), j


@test
def install_other_vendor_tools():
    d = Path(tempfile.mkdtemp(prefix="sta-pkg-"))
    try:
        binary = b"\x7fELF\x02\x01\x01" + os.urandom(3000)
        # HPE: the RPM itself, gzip payload, downloaded
        rpm = synthetic_rpm("opt/smartstorageadmin/ssacli/bin/ssacli", binary, "gzip",
                            [("opt/smartstorageadmin/ssacli/bin/ssacli.license", b"MICROCHIP SOFTWARE LICENSE")])
        (d / "ssacli.rpm").write_bytes(rpm)
        e = Env("vendors", temps=False, extra={"STA_PKG_URL": "file://" + str(d / "ssacli.rpm"), "STA_PKG_SHA": hashlib.sha256(rpm).hexdigest()})
        try:
            s = run_install(e, "ssacli6.60")
            eq(s["state"], "done", f"ssacli: {s}")
            target = e.work / "opt/smartstorageadmin/ssacli/bin/ssacli"
            eq(target.read_bytes(), binary, "ssacli installed")
            assert (target.parent / "ssacli.license").read_bytes() == b"MICROCHIP SOFTWARE LICENSE"
            st, j = e.cgi("POST", "m=remove", {"tool": "ssacli"})
            assert j["ok"], j
            assert not (e.work / "opt/smartstorageadmin").exists(), "folders removed"
        finally:
            e.close()
        # Microchip: zip → RPM (xz), uploaded by the administrator
        rpm = synthetic_rpm("usr/Arcconf/arcconf", binary, "xz", [("usr/Arcconf/License.txt", b"licence")])
        zb = io.BytesIO()
        with zipfile.ZipFile(zb, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("linux_x64/rpm/Arcconf-5.09-28391.x86_64.rpm", rpm)
        zdata = zb.getvalue()
        e = Env("vendors", temps=False, extra={"STA_PKG_SHA": hashlib.sha256(zdata).hexdigest()})
        try:
            st, j = e.cgi("POST", "m=install", {"key": "arcconf5.09", "accept": True, "source": "upload"})
            eq(st, 400, "nothing uploaded yet")
            upload(e, "arcconf5.09", zdata)
            s = run_install(e, "arcconf5.09", {"source": "upload"})
            eq(s["state"], "done", f"arcconf: {s}")
            eq((e.work / "opt/Arcconf/arcconf").read_bytes(), binary, "arcconf installed")
            assert not (e.work / "var/upload/arcconf5.09.archive").exists(), "upload consumed"
            # a tampered upload is refused
            upload(e, "arcconf5.09", zdata[:-1] + b"x")
            s = run_install(e, "arcconf5.09", {"source": "upload"})
            eq(s.get("error"), "checksum_mismatch", "tampered archive")
        finally:
            e.close()
        # Dell: tar.gz → RPM (xz), uploaded
        rpm = synthetic_rpm("opt/MegaRAID/perccli/perccli64", binary, "xz")
        tb = io.BytesIO()
        with tarfile.open(fileobj=tb, mode="w:gz") as t:
            info = tarfile.TarInfo("PERCCLI_7.2313.0_A14_Linux/perccli-007.2313.0000.0000-1.noarch.rpm")
            info.size = len(rpm)
            t.addfile(info, io.BytesIO(rpm))
        tdata = tb.getvalue()
        e = Env("vendors", temps=False, extra={"STA_PKG_SHA": hashlib.sha256(tdata).hexdigest()})
        try:
            upload(e, "perc7.2313", tdata)
            s = run_install(e, "perc7.2313", {"source": "upload"})
            eq(s["state"], "done", f"perccli: {s}")
            eq((e.work / "opt/MegaRAID/perccli/perccli64").read_bytes(), binary, "perccli installed")
            r = e.helper({"op": "ping"})
            eq(r["tools"]["perccli"]["path"], str(e.work / "opt/MegaRAID/perccli/perccli64"), "perccli found")
        finally:
            e.close()
    finally:
        shutil.rmtree(d, ignore_errors=True)


def main():
    print(f"engine {BIN}" + (f", stable {STABLE}" if STABLE else ""))
    for t in TESTS:
        t()
    bad = [r for r in RESULTS if not r[1]]
    print(f"\n{len(RESULTS) - len(bad)} passed, {len(bad)} failed")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
