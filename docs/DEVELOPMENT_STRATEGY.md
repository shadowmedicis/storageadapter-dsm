# Storage Adapter for DSM — development strategy

Storage Adapter shows the health of LSI / Broadcom host bus adapters (HBA, IT mode) and MegaRAID
cards inside DSM 7. It follows the 8 screens of `docs/Storage Adapter DSM - Maquettes.pdf` and is
built like its siblings UPS Insight and CrystalDiskInfo for DSM: a C++ engine, a Vue 2 desktop
application, an SPK made with SynoCommunity spksrc, and everything in Docker.

## 1. What it does (from the mockups)

| Screen | Content | Beta 1 |
|---|---|---|
| Overview | status banner, one card per adapter (temperature gauge, firmware, PCIe link, disks or arrays, cache protection, ports), 24 h temperature chart with the critical threshold, latest events | yes |
| Ports and links | connector tiles (C0, C1…), per-port table (disk, rate, invalid words, disparity, loss of sync, resets, state), diagnosis (cable, connector or card), "watch this port for 24 h", 7-day chart | yes |
| RAID arrays | virtual disks, physical disks, CacheVault / BBU, patrol read, consistency check, rebuild | read-only: *blink*, *check consistency* and the automatic Write Through are shown disabled |
| Alerts | active alerts with acknowledge, resolved alerts, CSV export | yes |
| Firmware | installed vs latest known version, why it matters, reliability of the detection, weekly search | detection only, never flashes |
| Settings › Alert rules | thresholds per card, notification channels, watched problems | the clean NAS shutdown on overheat is disabled |
| Settings › Sources and licences | where each measurement comes from, open-source credits, storcli, root helper, diagnostic file | yes |
| Notifications | DSM desktop, e-mail and mobile through `synodsmnotify` | yes |

## 2. Sources of data

| Data | Source | Needs root | Cards |
|---|---|---|---|
| Adapter, driver, firmware, BIOS, reset count | `/sys/class/scsi_host/hostN/{proc_name,board_name,version_fw,version_bios,ioc_reset_count}` | no | all |
| PCIe link (current / maximum) | `/sys/bus/pci/devices/*/{current,max}_link_{speed,width}` | no | all |
| Per-port link state and error counters | `/sys/class/sas_phy/phy-H:I/{negotiated_linkrate,invalid_dword_count,running_disparity_error_count,loss_of_dword_sync_count,phy_reset_problem_count}` | no | HBA (mpt2sas, mpt3sas, mpi3mr) |
| Disk behind each port | `/sys/block/sdX` → `…/port-H:I/…` | no | HBA |
| Chip temperature | `storcli /cN show temperature J` (or `show all J`) | yes | SAS3, SAS3.5 HBA; MegaRAID |
| Arrays, disks, CacheVault, patrol read, CC | `storcli /cN show all J`, `/vall`, `/eall/sall`, `/cv`, `/bbu`, `show patrolread`, `show cc` | yes | MegaRAID |
| Resets, faults | `/dev/kmsg` (storage driver lines) | yes (DSM restricts dmesg) | all |
| PCIe errors (AER) | `/sys/bus/pci/devices/*/aer_dev_{correctable,nonfatal,fatal}` (kernels 4.19+); else AER status registers of the 4 KB configuration space (helper) and `PCIe Bus Error` kernel lines | sysfs: no; config space: yes | all |
| Controller event log | `storcli /cN show events type=latest=200` (text) | yes | MegaRAID, PERC |
| Hot spares, foreign drives, controller status | PD list (`DHS`/`GHS`, DG `F`), `Controller Status`; ssacli/arcconf/cli64 equivalents | yes | RAID |
| Disk health behind RAID cards | DSM's `smartctl -i -H -A -d megaraid,N /dev/bus/H` (MegaRAID, PERC) or `-d cciss,N /dev/sgX` (HPE hpsa), matched by serial number | yes | MegaRAID, PERC, HPE Smart Array |
| Enclosures (SES) | `storcli /cN/eall show all` (fans, power supplies, temperature sensors); `/sys/class/enclosure/*/<bay>/{status,fault,locate}` and the disk in each bay | storcli: yes; sysfs: no | all with an SES backplane |
| RAID maintenance | `show patrolread` (PR Mode), `show cc` (CC Operation Mode), CacheVault/BBU learn cycle | yes | MegaRAID, PERC |
| Other vendors | ssacli `ctrl all show detail`, `ctrl slot=N show config detail`; arcconf `LIST`, `GETCONFIG N AD/LD/PD`; cli64 `sys/hw/vsf/disk info` | yes | HPE, Microchip, Areca |

The SAS2 HBAs (SAS2008, SAS2308) expose no temperature through storcli; `lsiutil` would, but it is
not redistributable and not part of this beta.

Thresholds: HBA 80 / 90 °C, RAID 85 / 95 °C, alert end 5 °C below. Links: warning at 50 invalid
words per hour, critical at 500; loss of sync or reset problems: warning from 1 per hour, critical
at 10. Polling: links every 30 s, temperatures every 5 min (1 min while a temperature alert is
active), RAID every hour and at each kernel event. PCIe errors: an uncorrectable one raises an
alert at once (critical when fatal; Unsupported Request and Advisory Non-Fatal bits are ignored,
enumeration leaves them on many boards), corrected ones from 10 per hour. Event log: warnings and
worse listed (10 warnings at most per read); critical and fatal events not covered by another rule
(disks, arrays, cache protection, foreign drives) raise an alert. Hot spares: alert when fewer than
the highest number seen; acknowledging makes the current number the reference. Disks behind RAID
cards: "wearing out" when sectors are pending or uncorrectable, or when reallocated sectors / grown
defects / media errors exceed the acknowledged reference (critical when SMART predicts a failure);
disk temperature 55 °C warning, 60 °C critical (3 °C margin to clear). Enclosure: any fan, power
supply or sensor not OK, any bay critical or with its fault LED on.

Writes (revision 5): only a disk's locate LED (storcli/perccli `start|stop locate`, ssacli
`modify led=on|off`, or writing the bay's `locate` attribute of the kernel's enclosure class) and
silencing a MegaRAID alarm (`set alarm=silence`), at an administrator's request, logged with their
name; a locate LED goes off by itself after 30 minutes. The helper builds each command from checked
numbers and fixed patterns. check_lsi_raid warns that polling storcli too
often hurts some controllers; one read per minute at most is used.

## 3. Open-source references

Ideas and data reused, with credits in Settings › Sources and licences:

- Unraid-HBAviewer (MIT): known firmware versions, health rules, counter baseline.
- megaraid-dashboard (MIT): storcli JSON fields, alert end margin, event log.
- smart-ui (MIT): notification model, "back to normal" messages.
- sasutils (Apache 2.0, Stanford): reading SAS counters in sysfs.
- node-exporter textfile `storcli.py` (Apache 2.0): which MegaRAID values matter.
- check_lsi_raid (GPL 3.0): temperature thresholds only, no code reused.
- XZ Embedded (0BSD): vendored, unmodified, to unpack Broadcom's storcli RPM.

## 4. Decisions (asked to the user, 2026-12-15)

1. **Test hardware**: a DIY / XPEnology box on x64 with DSM 7.1+ (Synology's x64 models with a PCIe
   slot are rare). The SPK is built for `x64-7.1`.
2. **Beta 1 is read-only.** Nothing is written to a card. "Reset counters" is a software baseline
   kept by the monitor.
3. **Firmware index bundled** (`share/firmware-index.json`). The weekly check downloads the
   project's own index from GitHub; Broadcom's site is never scraped. Each entry says whether the
   version is confirmed for the model, and whether it fixes the SATA reset defect of P16 before
   16.00.12.00.
4. **Root**: a systemd unit `pkg-storageadapter-root.service`, enabled once by the administrator.
   See §5.
5. **storcli** is Broadcom's proprietary tool: not shipped. The application can download it from
   Broadcom when the administrator accepts Broadcom's licence in the interface, under their own
   responsibility (§6).
6. **Diagnostic file** in beta builds, as in UPS Insight.

## 5. Privilege model

What DSM 7 allows, learnt on UPS Insight and CrystalDiskInfo:
- packages that ask for capabilities in `conf/privilege` are refused;
- `start-stop-status` runs under the package account;
- DSM copies `conf/systemd` units to `/usr/local/lib/systemd/system` but never starts or enables
  them;
- a unit `PartOf` the package unit is stopped at every upgrade and not started again.

Hence:

```
 DSM desktop ──► ui/api.cgi (sta cgi)          DSM login + administrators group
                     │ request / response files in var/run
                     ▼
 start-stop-status ─► sta monitor               package account, unprivileged
                     │ reads sysfs itself
                     │ unix socket /run/storageadapter-helper/helper.sock (SO_PEERCRED: root or the package uid)
                     ▼
 systemd ──────────► sta helper (root)          pkg-storageadapter-root.service, enabled once
                     ├─ storcli: fixed list of read queries, always `J nolog`, clean environment
                     ├─ kernel log: storage-driver lines only
                     └─ storcli installer (licence accepted, pinned SHA-256)
```

The unit is not `PartOf` the package. Its `ExecStartPre` copies the package's program into
`/run/storageadapter-root` (root only) and runs the copy only if its SHA-256 equals the
fingerprint written into the unit at build time. The unit file belongs to root, so the package
account cannot get root by replacing its own program. On upgrade the helper notices the new
program, exits, and systemd restarts it 30 s later against the new unit's fingerprint (the shell
re-reads the file, no `daemon-reload` needed). When the package is removed, the helper exits and
`ConditionPathExists` keeps it from starting again.

storcli itself is trusted only if it and every folder above it belong to root and are not
writable by group or others.

Enable once with a DSM Task Scheduler task (Control Panel › Task Scheduler › Create › Triggered
Task › User-defined script, user root, event Boot-up, then Run), the same line as UPS Insight's:

```
B=/var/packages/storageadapter/target/bin/sta; C=/run/storageadapter-task.sta; cp $B $C && chmod 700 $C && if grep -qx "# sta-sha256: $(sha256sum $C | cut -c1-64)" /var/packages/storageadapter/conf/systemd/pkg-storageadapter-root.service; then $C root; else echo "Storage Adapter: the program does not match the package fingerprint"; fi
```

It checks a root-only copy of the program (so the package account cannot swap it between the check
and the run) against the fingerprint in the root-owned unit, then runs `sta root`
(engine/src/rootcmd.cpp): `systemctl enable` and `start` of the unit, then one OK/ERR line for
Task Scheduler's *View result*. The unit checks the fingerprint again before running the helper.

Without the helper the application still shows ports, link errors, PCIe and resets from sysfs, and
says what is missing.

## 6. Vendor tool installer

Card → tool, from the driver and the PCI subsystem vendor (`tools.cpp`): megaraid_sas with Dell
subsystem (0x1028) → perccli, else storcli; mpt2sas / mpt3sas / mpi3mr → storcli; hpsa → ssacli;
smartpqi with HPE subsystem (0x103c, 0x1590) → ssacli, else arcconf; aacraid → arcconf; arcmsr →
cli64. Each card carries `tool` and `toolPackage` (the package for its driver; storcli P28 becomes
P39 for SAS3.5/SAS4 cards). Settings › Sources shows the table and "Install the tools for my cards…",
which opens each missing tool's dialog in turn with that package selected; the administrator
accepts each vendor's licence.

| Key | Tool | Version | Fetch | Archive SHA-256 |
|---|---|---|---|---|
| p39 | storcli | 007.3811.0000 | download | `8487c1d0…94a40d` |
| p28 | storcli | 007.2703.0000.0000 | download | `c15ef2d5…86681cc85` |
| perc7.2313 | perccli | 007.2313.0000.0000 | download, upload | `db518857…4232e0a75` |
| ssacli6.60 | ssacli | 6.60-8.0 | download (HPE SDR) | `f0e5d189…3442a76c` |
| arcconf5.09 | arcconf | 5.09 (smartpqi) | upload | `58897538…9c22f032` |
| arcconf3.07 | arcconf | 3.07 (aacraid) | upload | `7041ff8d…868b873` |

Areca has no pinned archive: cli64 is placed by hand in `/opt/Areca/cli64`. Microchip only serves
arcconf after a licence page in a browser and Dell may refuse scripted downloads: the archive is
then uploaded (`m=upload`, chunks of at most 8 MB) and checked against the same pinned SHA-256.
The product never works around a vendor's licence page.

### storcli

| Key | Release | storcli | Archive SHA-256 | Size |
|---|---|---|---|---|
| p39 | SAS3.5 P39 | 007.3811.0000 | `8487c1d0…f51c94a40d` | 55 296 707 |
| p28 | SAS3.5 P28 | 007.2703.0000.0000 | `c15ef2d5…0acc86681cc85` | 35 305 088 |

P28 is offered because later releases dropped SAS3 HBAs such as the 9300 / 9305; the interface
recommends it when such a card is present.

Flow: the administrator ticks Broadcom's licence → `m=install` records who accepted and when →
the helper downloads with `curl --proto =https`, checks the SHA-256, then extracts in-process:
zip → `Unified_storcli_all_os/Linux/storcli-*.noarch.rpm` → RPM header skip → xz → cpio newc →
`opt/MegaRAID/storcli/storcli64`, which must be an ELF. It writes `/opt/MegaRAID/storcli/storcli64`
(0755), Broadcom's `ThirdPartyLicenseNotice.pdf`, and a marker with the digests. Uninstall only
removes a storcli the application installed, and only if it is unchanged.

### Firmware index

`share/firmware-index.json` (refreshed weekly from the project's repository). An entry matches a
card by board name, LSI chip (`chipMatch`) or substrings of the model the tool reports (`match`,
`exclude`), restricted to `drivers`. Cards of Dell, HPE, Lenovo built on a Broadcom chip are only
compared with an entry whose `vendor` is theirs. `confirmed` is set only when the version was read on
the vendor's own page or notes; unconfirmed versions are shown but never notified. To confirm or add
an entry: vendor download page for the model, then bump `revision`.

## 7. Code layout

```
engine/src/     sta: monitor, helper, cgi, dump, extract (one static-libstdc++ program)
engine/tests/   run_tests.py: 33 tests against simulated adapters
engine/third_party/xz-embedded/
ui/src/         storageadapter.js (Vue 2, EN/FR), style.css
ui/dev/         harness standing in for the DSM desktop
ui/texts/       DSM strings for notifications
share/          firmware-index.json
tools/          fake_hw.py, fake_storcli.py, fake_vendor.py (ssacli, arcconf, cli64), mkdemo.py, dev_server.py, screenshots.sh, build_spk.sh
packaging/      spksrc cross/ and spk/ trees, systemd unit, start-stop-status
```

## 8. Development

```
make test             # dev image, beta and stable DEV builds, 33 tests
make dev              # http://localhost:8766/ with simulated cards (ARGS="--scenario overheat|degraded|nas918|vendors --missing ssacli,arcconf")
make shots            # screenshots in build/screenshots, French and English
make spk              # build/spk/storageadapter_x64-7.1_<version>-<rev>.spk (CHANNEL=beta by default)
make spk CHANNEL=stable
```

`STA_REAL_ZIP=/path/STORCLI_SAS3.5_P39.zip` makes the tests also unpack a real Broadcom archive.

## 9. Open points, to confirm on the NAS

- DSM bay numbers for disks behind an HBA (`/run/synostorage/disks` is dumped in the diagnostic).
- storcli JSON keys across releases: parsing is tolerant; the raw outputs are in the diagnostic.
- The unit route on XPEnology (the unit is installed by DSM; enabling it must be checked on 7.1 and 7.2).
- Whether `/opt/MegaRAID` survives DSM updates; if not, the interface shows storcli as missing and
  offers to install it again.
- SAS2 HBAs: no temperature without lsiutil (not in this beta).
- ssacli, arcconf and cli64 outputs: parsers written from public samples and tested on simulated
  outputs only; the raw outputs are in the diagnostic.
- storcli `show events`: text layout and the class of common events (Unexpected sense, Command
  timeout) on the NAS's controller; AER on the 4.4 kernel (whether the kernel's AER service clears
  the status bits first, in which case the kernel lines carry the information).
- Enclosures: storcli's JSON keys for fans, power supplies and temperature sensors were written
  from public text outputs; to confirm with a real expander backplane. The kernel's `ses` module
  must be loaded for `/sys/class/enclosure` (check on DSM).
- smartctl behind the card: DSM's smartctl must accept `-d megaraid,N` and `-d cciss,N`; the
  outputs are in the diagnostic (serial numbers masked).
- Locate: arcconf (IDENTIFY) and cli64 are not wired, their behaviour without a terminal being
  unconfirmed; MegaRAID alarm presence read from `HwCfg › Alarm`.
- Not monitored yet: NVMe drives on tri-mode cards, the event logs of arcconf and cli64, SMART of
  disks behind Microchip and Areca cards (their own tools report the SMART warning flag only).
