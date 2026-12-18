# Storage Adapter for DSM

Health of SAS HBA and RAID cards inside Synology DSM 7 — LSI / Broadcom HBA and MegaRAID, Dell PERC,
HPE Smart Array, Microchip / Adaptec, Areca: chip temperature, link errors per port with the likely
cause, PCIe link and PCIe errors (AER), controller resets and event log, RAID arrays, disks, hot
spares, foreign configurations, cache protection, maintenance tasks, health and temperature of the
disks behind RAID cards (SMART, with DSM's smartctl), backplane fans, power supplies and bays,
30-day history with CSV export, firmware versions, alerts and DSM notifications.
It never changes a card's configuration: the only commands it sends are a disk's locate LED and
silencing a RAID alarm, when an administrator asks.

Version **1.0.0**, for x64 DSM 7.1 and later (XPEnology / DIY boxes with a PCIe slot).
Project page: https://github.com/shadowmedicis/storageadapter-dsm

![Overview](docs/screenshots/overview.png)

## Screenshots

Simulated cards, English and French (the language follows DSM).

| | |
|---|---|
| ![Bandwidth in use, live](docs/screenshots/bandwidth-live.png) Bandwidth in use, live, against the PCIe link | ![Ports and links](docs/screenshots/ports-and-links.png) Ports, link errors and their likely cause |
| ![Cables](docs/screenshots/cables.png) Cable between the card and the disks | ![RAID arrays](docs/screenshots/raid-arrays.png) RAID arrays, disks and cache protection |
| ![Alerts](docs/screenshots/alerts.png) Alerts | ![Firmware](docs/screenshots/firmware.png) Firmware compared with each vendor's latest |
| ![Vendor tools](docs/screenshots/vendor-tools.png) Vendor tools, installed if you accept their licence | ![Root access](docs/screenshots/root-access.png) Root access: the one-time Task Scheduler task |
| ![Overview in French](docs/screenshots/overview-french.png) In French | |

## Install

1. Download `storageadapter_x64-7.1_1.0.0-1.spk` from the
   [Releases](https://github.com/shadowmedicis/storageadapter-dsm/releases) page.
2. DSM › Package Center › Manual Install, choose the file.
3. Open Storage Adapter. For temperatures, RAID arrays and the vendor tools, enable root access once:
   Settings › Root access shows the steps and the line to paste in a DSM Task Scheduler task
   (Triggered Task › User-defined script, user root, event Boot-up), then Run.

## What it reads

- Ports, link errors, PCIe link and resets come from the kernel (sysfs): nothing to install.
- Temperatures and RAID arrays come from each vendor's tool — Broadcom **storcli**, Dell **perccli**,
  HPE **ssacli**, Microchip **arcconf**, Areca **cli64** — run by a small root helper the
  administrator enables once with a DSM Task Scheduler boot-up task (Settings › Root access gives the
  line to paste, the same as UPS Insight's: it checks the program's fingerprint, then runs `sta root`).
  The tools are proprietary and not shipped. The application picks the right one for each card and
  installs it if you accept the vendor's licence, under your own responsibility: downloaded from
  Broadcom, Dell and HPE; arcconf is uploaded from your computer (Microchip only offers it after a
  licence page in a browser); cli64 is installed by hand.

Developers: `make test`, `make dev`, `make shots`, `make spk`, `python3 tools/publish_github.py` (release) — see
[docs/DEVELOPMENT_STRATEGY.md](docs/DEVELOPMENT_STRATEGY.md). Test on a NAS:
[docs/NAS_TEST_PLAN.md](docs/NAS_TEST_PLAN.md).

Stable packages have no diagnostic file and no detailed debug log; beta packages
(`make spk CHANNEL=beta`) keep both for problem reports.

## Licence

MIT, see [LICENSE](LICENSE). Third-party code: engine/third_party/xz-embedded (XZ Embedded, 0BSD, see its COPYING).
storcli and the other vendor tools are proprietary: they are not part of the package; the application
downloads them from the vendor at the administrator's request, under the vendor's licence. Storage Adapter is not affiliated with Synology, Broadcom, Dell, HPE,
Microchip or Areca; their names and logos belong to them.

Credits: Unraid-HBAviewer, megaraid-dashboard, smart-ui, sasutils, node-exporter
textfile collectors, check_lsi_raid (thresholds), XZ Embedded (0BSD), SynoCommunity spksrc.
