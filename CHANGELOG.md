# Changelog

## 1.0.0 — first stable release

Health of SAS HBA and hardware RAID cards inside Synology DSM 7, for x64 boxes with a PCIe slot (XPEnology, DIY). LSI / Broadcom HBA and MegaRAID, Dell PERC, HPE Smart Array, Microchip / Adaptec SmartRAID and HBA, Areca. English and French.

- **Cards**: chip, mode (IT / IR / RAID), firmware and BIOS compared with each vendor's latest (bundled index, refreshed weekly from this project), chip temperature with 24-hour curve, controller resets and event log. Two-chip boards such as the 9300-16i show as one tile.
- **Ports and links**: every SAS/SATA lane with its rate and error counters (invalid dwords, disparity, loss of sync, reset problems) and the likely cause, the cable between the card and the disks (Mini-SAS HD, Mini-SAS, fan-out, backplane), chosen by you when the card cannot tell.
- **PCIe**: the negotiated link against what the card, the motherboard port and the physical slot allow, AER errors, and what all the disks can ask at once.
- **Bandwidth in use, live**: read and write of each card's disks every 2 seconds against the PCIe link, with the 24-hour and 7-day peaks.
- **RAID cards**: arrays, disks, hot spares, foreign configurations, cache protection (CacheVault / BBU), maintenance tasks, disk health and temperature through SMART, backplane fans, power supplies and bays, locate LED and alarm silencing on request.
- **Alerts** with DSM notifications (desktop, e-mail, mobile), thresholds per card, 30-day history with CSV export.
- **Vendor tools** (storcli, perccli, ssacli, arcconf, cli64): the right one is chosen for each card and installed if you accept the vendor's licence; downloads are checked against a SHA-256 built into the program.
- **Read-only**: it never changes a card's configuration. Root access goes through a one-time DSM Task Scheduler task (user root, event Boot-up), the same line as UPS Insight: it runs the program only if it matches the fingerprint DSM installed with the package.

Stable packages have no diagnostic file and no detailed debug log; beta packages (`make spk CHANNEL=beta`) keep both for problem reports.

Install: download `storageadapter_x64-7.1_1.0.0-1.spk` below, then DSM › Package Center › Manual Install. Upgrading from a 0.1.0 beta keeps the settings and history.

## 0.1.0 beta 1, revision 16 — 2026-12-17
- After an upgrade the browser could keep the previous interface in its cache (the version, 0.1.0, stays the same from one build to the next), so new screens such as the bandwidth in use did not appear. The page now carries its build number and compares it with the package installed (m=state returns it from the package INFO file); when they differ, a banner asks to reload, and its button fetches the files again past the cache first.
- Diagnostic file: the browser section gives the build of the interface that is running.

## 0.1.0 beta 1, revision 15 — 2026-12-17
- Bandwidth in use, live, under the disk demand on each card tile: what the card's disks read and write right now (total, read and write), refreshed every 2 seconds while the overview or Ports & links is open, as a share of the PCIe link, with a mark at the estimated disk demand and a 2-minute curve. Measured from DSM's disk counters (/sys/block/*/stat) through a new m=io call that only returns the raw counters; the page computes the rates. Polling stops when the page is hidden or on other views.
- Peaks of the last 24 hours and 7 days, kept by the service from 30 s averages also when the page is closed (the 7-day peaks survive restarts).
- Ports & links: a live "In use" column per disk.
- Clearer status badges. Disk demand: "No risk of saturation", "May saturate", "Likely to saturate" (French: "Aucun risque de saturation", "Saturation possible", "Saturation probable"). Bandwidth in use, from the measured load: "Normal load" up to 70 % of the link, "High load" up to 95 %, "Link saturated" above, with the percentage.
- Behind a RAID card, DSM sees the arrays, not each disk, and the card's own rebuild traffic does not appear: said in the tooltip.
- Development: the simulated disks generate a varying load; ?wait=<ms> on the dev page keeps it loading in real time so screenshots show live values.

## 0.1.0 beta 1, revision 14 — 2026-12-17
- Fix: the bottom of long pages could not be reached, e.g. the diagnostic download at the end of Settings › Sources and licences. The app measured the DSM window only at start and on browser resizes, so after the DSM window was resized or maximised it kept its old height and its end was cut off. It now follows the window (ResizeObserver, plus a once-per-second height check as a fallback), keeps the scroll position when it re-measures, and starts each page and settings tab at the top.

## 0.1.0 beta 1, revision 13 — 2026-12-16
- Ports & links: under each connector, a list to say what its cable is plugged into, since no card reports its cables and a passive backplane (no SES chip) reports nothing either: a backplane with a Mini-SAS SFF-8087, Mini-SAS HD SFF-8643, SlimSAS SFF-8654 or OCuLink SFF-8611 connector, a breakout cable to 4 SATA/SAS disks, or an external enclosure. "Automatic" keeps the detection. The backplane is then drawn with that connector at the end of the cable (e.g. SFF-8643 on the card to SFF-8087 on the backplane) and marked "Set by you". The choice is saved per card and connector in the settings (checked by the engine: known kinds only). When nothing is reported and nothing is chosen, the breakout cable is shown in orange as a guess.

## 0.1.0 beta 1, revision 12 — 2026-12-16
- Ports & links, PCIe link: a drawing on each step, from the physical to the logical link: the card and its gold contacts (what the card can do), two chips joined by lanes in green or orange (the negotiated link), the motherboard (what its port can do), the slot on the motherboard (physical size and wired lanes).
- Ports & links, connectors: each connector card draws the cable from the card to the disks. On the card side, the plug drawn from its SFF number (SFF-8087, SFF-8643, SFF-8654 SlimSAS, or SFF-8088/8644 external with its pull tab) with its type. On the disk side: a backplane when the card or the kernel reports an enclosure (with its model when known), an external enclosure for external connectors, otherwise a breakout cable to 4 SATA/SAS plugs (SFF-8482), marked as likely since nothing reports it. The lane count moves to the card header.

## 0.1.0 beta 1, revision 11 — 2026-12-16
- Manufacturer logos instead of the text label before each card's name: Broadcom, Dell, HPE, Microchip (with Adaptec), Areca, and the OEM brands Lenovo, IBM and Fujitsu, recognised by the card's PCI subsystem vendor (an IBM M1015 shows IBM). Infortrend and Accusys logos are included for later. The text label remains when no logo matches. Logos are PNG with a transparent background, 64 px high, in ui/images/vendors; they are trademarks of their owners.

## 0.1.0 beta 1, revision 10 — 2026-12-16
- Card tiles: a drawing above each piece of information, in the style of the controller chip: an 8-pin BIOS chip, an open hard disk for the disks and the disk demand, three stacked drives for the RAID arrays, a code window for the driver, a battery whose charge is green when the cache protection is ready and orange otherwise, a PCIe card edge with its gold contacts, a Mini-SAS HD connector for the ports.

## 0.1.0 beta 1, revision 9 — 2026-12-16
- Same content as the last revision 8 build, under a new number so that DSM upgrades over any earlier revision 8 build: the slot drawn lane by lane, the disk demand against the PCIe link by drive type (HDD, SATA SSD, SAS SSD, NVMe), firmware under each chip.

## 0.1.0 beta 1, revision 8 — 2026-12-16
- PCIe link checked from end to end:
  - the motherboard port's own maximum (its link capability), read from sysfs or, on DSM's 4.4 kernels, through the root helper;
  - the physical slot as the BIOS describes it (SMBIOS "System Slots", type 9, read by the helper): name, size (x16), lanes really wired and generation. The SMBIOS 3.4 physical width is used when the BIOS gives it.
- The tile shows the negotiated link with its bandwidth ("3.0 ×8 · ≈ 7.9 GB/s") and says whether it is the card's maximum or limited by the slot. The Ports page shows the whole path: card ↔ link now ↔ motherboard port, and the physical slot.
- The "PCIe link reduced" alert now compares the link with the best both ends allow. A Gen3 ×8 card in a slot wired ×4 is "limited by the slot" (shown, with advice), not a fault. Before, it raised an alert.
- The BIOS slot table is in the diagnostic file.
- Disk demand against the PCIe link: each tile estimates what all its disks can ask for at once (about 280 MB/s per hard disk, 550 MB/s per SATA SSD, 1.1 GB/s per SAS SSD; SSD or hard disk from the kernel's rotational flag on HBAs, from the RAID tool's drive list on RAID cards, where an SSD is also capped by its own link rate; the tile shows the share of each kind, e.g. "2 HDD 0.6 GB/s · 2 SATA SSD 1.1 GB/s ≈ 1.7 GB/s") and compares it with the negotiated link: "No risk" up to 70 %, "Close to the limit" up to 100 %, "Link can saturate" above, with what a slot wired like the card would carry when the slot is the limit.
- Card tiles:
  - each controller chip is drawn as a chip with its model inside (SAS3008, SAS3108…), its outline coloured by its temperature;
  - under each chip: a thermometer, the temperature, a bar with the warning and critical marks, and the last 24 hours as a small line;
  - the brand (Broadcom, Dell, HPE, Microchip, Areca) appears as a text label next to the name.
  - each chip's firmware version is shown under it, in orange when the chips of a board differ; the firmware field of the tile becomes "BIOS" (per chip when they differ), with the update badge;
  - the PCIe link is a drawing of the slot, one cell per lane at the slot's physical size: lanes wired by the motherboard outlined, unwired lanes dashed, negotiated lanes lit (green, orange when limited), the card's own lanes marked by a bracket. Under it: Slot x16 · Wired x16 · Link now 3.0 ×8 ≈ 7.9 GB/s · Card max 3.0 ×8 · PCIe errors, and a label "Full bandwidth", "Limited by the slot" or "Below capacity".
- Root access has its own tab in Settings, with its status (running, enabled at boot), the commands and what depends on it. Its notices left the overview; a badge on Settings shows when it needs attention.
- Fixed: a new interface string replaced the install dialog's "Enable root access first" message.

## 0.1.0 beta 1, revision 7 — 2026-12-16
- Overview, status line: under the alert (or "Everything is normal") line, four figures for all cards together: adapters and controller chips, disks connected (and ports with errors), hottest chip, firmware updates. Each one opens the page behind it.
- Firmware updates are counted once per board in the figure and in the sidebar badge: the two chips of a 9300-16i count as one update, not two.
- Setup notices (tool missing, root helper not enabled at boot) are now compact lines. The boot commands are shown with "How to fix".
- Card tiles:
  - a coloured top edge shows the state;
  - the badge says "Partial data", not "Normal", when the temperature and health can't be read yet (tool or root helper missing);
  - a card without a temperature says why ("Needs storcli", "Needs the root helper"), with a link to set it up;
  - the gauge marks the warning and critical thresholds, and the 24-hour lowest and highest readings are shown under it;
  - a newer firmware or BIOS shows as a badge under the installed version;
  - the number of ports with link errors is shown under the disk count.
- Ports on the tiles:
  - one row per chip, one group of 4 per connector, so the grid matches the board;
  - a tooltip on each port gives the disk, the link rate and the state;
  - ports with errors are hatched, so colour alone doesn't carry the information;
  - the legend appears once in each tile's header.
- A single board fills the whole width, with its details on one line.
- RAID cards: the disk count comes from the drives behind the card.
- The temperature chart explains why it is empty. The event list can be expanded ("Show all") in place.

## 0.1.0 beta 1, revision 6 — 2026-12-16
- Overview: when the chips of one board (9300-16i) run different firmware, the tile lists each chip's version in orange and says each chip must be flashed on its own. When they match, the version is shown once, as before.
- Firmware events: one event per board for a new firmware or BIOS, instead of one per chip.
- An HBA without a backplane (plain cables to the disks) answers storcli's enclosure query with "Enclosure not found" after 5 to 10 s. That is no longer counted as a failure, and the card is asked again only every 6 hours.
- Port errors per hour: a monitor restart (package upgrade) wrote the same hour twice. The two parts are now added together in the port chart and the CSV export.

## 0.1.0 beta 1, revision 5 — 2026-12-16
- Disk health behind RAID cards, which DSM cannot see: SMART data read through the card with DSM's own smartctl (`-d megaraid,N` for MegaRAID and PERC, `-d cciss,N` for HPE Smart Array), matched to each drive by serial number. New "Health" and "Hours" columns on the RAID page. New rules: "Disk wearing out" (reallocated or pending sectors, grown defects, media errors growing; critical when the disk predicts its failure; acknowledging makes the current counts the reference) and "Disk temperature" (55 °C warning, 60 °C critical, adjustable).
- Backplanes and disk shelves: storcli's enclosure data (fans, power supplies, temperature sensors of an SES backplane) and the bays the kernel's ses driver lists (status, fault LED, which disk is in which bay). New rule "Enclosure". Shown on the ports and RAID pages.
- First writes, on request only: a disk's locate LED (storcli/perccli, ssacli, or the kernel's enclosure class for HBAs), switched off again after 30 minutes; silencing a MegaRAID alarm buzzer. Each is logged with the administrator's name. The root helper checks every argument; nothing else can be sent to a card.
- Overview: one tile per physical board (the two chips of a 9300-16i side by side, ports numbered across the board); chips are grouped only when they sit behind the board's PCIe switch.
- Temperature chart over 24 h, 7 or 30 days; history exported as CSV (card temperatures, port errors per hour, disk temperatures).
- RAID maintenance: patrol read and consistency check modes, next runs and number of runs, battery learn cycle; a warning when neither patrol read nor a scheduled consistency check runs.
- A warning banner, with the commands to copy, when the root helper runs but is not enabled at boot (it would be missing after a reboot).
- Package description updated for the supported brands and the new features.

## 0.1.0 beta 1, revision 4 — 2026-12-16
- Fixed: after an upgrade the card temperatures (and RAID data) could stay empty for up to 5 minutes. The new monitor started while the old root helper was still answering; the helper then restarted in the middle of the first reads. The monitor now notices a helper restart (its process id changes) and reads everything again at once, and a read that failed because the helper went away is retried 20 seconds later.
- Root helper unit: restarts after 10 s instead of 30 s; keeps uid 0 (the vendor tools need it, and DSM's systemd 219 has no AmbientCapabilities) but runs with a reduced capability bounding set and NoNewPrivileges. The helper's ping, in the diagnostic, shows its CapBnd, CapEff and NoNewPrivs.
- Fixed: a PCIe error reading that failed (helper not answering) was taken as the baseline, so the next real reading counted errors latched since boot as new corrected errors.
- Diagnostic: no longer reads BRM_status, which made the mpt3sas driver log "BRM attribute is only for warpdrive".

## 0.1.0 beta 1, revision 3 — 2026-12-16
- Other vendors' cards: HPE Smart Array (hpsa, smartpqi with HPE subsystem; ssacli), Microchip / Adaptec (smartpqi, aacraid; arcconf), Dell PERC (megaraid_sas with Dell subsystem; perccli), Areca (arcmsr; cli64). Arrays, disks, cache protection and temperatures read with each vendor's tool, through the root helper.
- Tool installation for each vendor, under the administrator's responsibility after accepting the vendor's licence: ssacli (HPE repository) and perccli (Dell) downloaded; arcconf (Microchip only offers it after a licence page in a browser) uploaded from the computer; perccli upload when Dell refuses the download; cli64 installed by hand in /opt/Areca. Pinned SHA-256 for every archive; zip, tar.gz and RPM (xz or gzip) unpacked in-process.
- The right tool and version for each card, chosen from its model (driver and PCI subsystem vendor): "Tool for each card" table in Settings › Sources, and "Install the tools for my cards…" which opens each missing tool's dialog in turn with the right package selected.
- New checks:
  - PCIe errors (AER): uncorrectable errors raise an alert at once (critical when fatal), frequent corrected ones (10 per hour) a warning. From the kernel's aer_dev_* counters, or on DSM 7.1/7.2 kernels (4.4) from the cards' configuration space through the root helper and from the kernel log. Shown under the PCIe link of each card.
  - Controller event log (storcli/perccli "show events"): warnings and worse listed in the events (10 warnings at most per read); critical and fatal events that no other rule covers raise an alert. Read with the RAID data, every hour.
  - Hot spares: an alert when a card has fewer spares than before (one replaced a failed disk); acknowledging makes the current number the reference.
  - Foreign configuration: drives carrying an array from another controller, not imported.
  - Controller status ("Needs Attention", or not OK with the other vendors' tools) when no other alert explains it.
- Firmware index 2026.12.16: Broadcom HBA 9500-8i/16i (P37) and MegaRAID 9361-8i/4i; the vendors' own lines for Dell PERC H730/H730P/H830, HPE Smart Array P420i, Microchip SmartRAID 3100 / SmartHBA 2100 / HBA 1100, Areca ARC-1883. Cards matched on the model their tool reports. Only the Areca version is confirmed against the vendor's page; the others come from reseller or community pages and are shown "not yet confirmed": such versions are never notified. The firmware page links to the card vendor's site.
- Kernel log read directly by the monitor now keeps the records of all supported drivers and PCIe errors (it kept only LSI's).
- A controller reset, PCIe error or controller event listed twice in the events: fixed.
- Settings › Root access no longer shows "Not enabled" under "Enabled"; texts name all the vendor tools.
- Diagnostic file: host name and disk WWNs (device_name) masked; arcconf serial numbers and SAS addresses in the controller event log masked.

## 0.1.0 beta 1, revision 2 — 2026-12-16 (first test on a real box: XPEnology DS918+, DSM 7.2.2, SAS 9300-16i)
- PCIe link shown on kernels without the sysfs link files (4.4): read by the root helper from the PCI configuration space; the link reported is the slot's (switch upstream port on cards with an on-board switch).
- Two-controller boards (9300-16i): named (1/2) and (2/2), connectors C0–C3, one firmware notification per board; BIOS updates listed but not notified.
- SATA disks behind mpt3sas recognised through the SAS transport (their SCSI vendor is not always "ATA"): the firmware page can say whether the SATA reset defect concerns you.
- storcli installation and its progress go straight to the root helper: no more wait behind slow storcli reads (10–15 s each on this box); interface requests are answered between storcli calls.
- HBAs that do not answer "show temperature" are read through "show all" only.
- Diagnostic file: NAS serial and MAC addresses removed from the kernel command line, card serial (board_tracer), disk WWNs and storcli inquiry data masked.
- Settings: warns when the root helper runs but is not enabled at boot.
- Disk names: WD Gold, WD Purple, WD Blue, HGST / WD Ultrastar.
- systemd 219 (DSM 7.2): start limit written in the form it knows.

## 0.1.0 beta 1 — 2026-12-16
- Overview, Ports and links, RAID arrays, Alerts, Firmware, Settings (English, French), following the mockups.
- Monitor (package account): sysfs ports, counters with software baseline, hourly rates, PCIe link, controller resets, kernel log.
- Root helper (systemd unit, enabled once, fingerprint-checked): read-only storcli queries, kernel log, storcli installation.
- storcli download from Broadcom (P39, P28) after licence acceptance, pinned SHA-256, in-process unpacking.
- Alerts with acknowledge, resolved list, CSV export, DSM notifications (desktop, e-mail, mobile), back-to-normal messages.
- Firmware comparison with a bundled index, weekly refresh from the project's GitHub.
- Diagnostic file (beta builds) with serial numbers masked.
