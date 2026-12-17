# Storage Adapter — test plan on the NAS (beta 1)

Target: XPEnology / DIY box, x64, DSM 7.1 or 7.2, with at least one LSI / Broadcom card.
Package: `build/spk/storageadapter_x64-7.1_0.1.0-1.spk` (beta).
After each step that fails: Settings › Sources and licences › *Download the diagnostic file*.

## A. Install

1. Package Center › Manual install › the SPK. Accept the third-party warning.
2. The application opens from the main menu; the icon is the new Storage Adapter icon.
3. Overview: one card per adapter, the right model, chip, firmware, PCIe link. The banner says
   that root access is not enabled.
4. Over SSH: `ls -l /usr/local/lib/systemd/system/pkg-storageadapter-root.service` exists, owned
   by root, and `grep sta-sha256` shows a 64-character fingerprint.
5. `sha256sum /var/packages/storageadapter/target/bin/sta` gives the same fingerprint.

## B. Without root (sysfs only)

1. Ports and links: each disk on its port, the rate (6 or 12 Gb/s), the counters. Compare with
   `cat /sys/class/sas_phy/phy-*/invalid_dword_count`.
2. Temperatures show *Not measured*, never *Normal*.
3. A MegaRAID card shows its PCIe link and asks for storcli.

## C. Root helper

1. Settings › Root access: create the Task Scheduler task with the line shown (user root, event
   Boot-up), then Run. *View result* shows `OK Storage Adapter root helper running, enabled at boot`.
2. `systemctl status pkg-storageadapter-root.service`: active; `ls -l /run/storageadapter-root/sta`
   is root, mode 0700.
3. In the application, within a minute: Settings shows *Enabled (pid …)*.
4. Reboot the NAS: the helper is running again without any action.
5. Negative test (the package account replacing its program): as root,
   `cp /var/packages/storageadapter/target/bin/sta /tmp/sta.bak && cp /bin/true /var/packages/storageadapter/target/bin/sta`,
   then `systemctl restart pkg-storageadapter-root.service`: it must not start, and
   `journalctl -u pkg-storageadapter-root` says *does not match*. Put the program back
   (`cp /tmp/sta.bak …/bin/sta`) and restart the unit.

## D. storcli installer

1. Settings › Sources and licences › *Install storcli…*: the recommended release matches the card
   (P28 for a 9300 / 9305 / SAS2, P39 otherwise).
2. *Install* stays disabled until the licence box is ticked.
3. Install: progress, then *storcli … installed: /opt/MegaRAID/storcli/storcli64*.
4. `ls -l /opt/MegaRAID/storcli/`: storcli64 (root, 0755), ThirdPartyLicenseNotice.pdf, the marker.
5. `var/sta.log` records who accepted the licence and when.
6. Within 5 minutes: temperatures appear; MegaRAID arrays, disks and CacheVault appear.
7. *Uninstall* removes it; temperatures go back to *Not measured*.
8. Optional: a storcli installed by hand in `/opt/MegaRAID/storcli` is used, and *Uninstall* is not
   offered for it.

## D2. Tools of the other vendors (if such a card is in the box)

1. Settings › Sources › *Tool for each card*: each card shows its tool (perccli for a Dell PERC,
   ssacli for HPE, arcconf for Microchip / Adaptec, cli64 for Areca) and the version proposed.
2. *Install the tools for my cards…*: one dialog per missing tool, the right package selected;
   after *Done*, the next tool's dialog opens.
3. arcconf: download the zip from Microchip in a browser, then choose it in the dialog; a wrong
   file is refused (checksum).
4. Within an hour (or *Refresh*): arrays, disks and cache protection appear on the RAID page.

## D3. New checks

1. Overview: under *PCIe link*, "no PCIe error" (or the corrected rate). The diagnostic's state.json
   shows `pcie.aer.source`: `sysfs` (kernel 4.19+), `config` (DSM 4.4 kernel, through the helper) or
   `kernel`.
2. MegaRAID / PERC: the events page lists the controller's warnings of the last days
   (`run/storcli/cN-events.txt` in the diagnostic, SAS addresses masked).
3. RAID page: a hot spare shows as *Hot spare*; a drive moved from another controller shows
   *Foreign* and raises *Foreign configuration*.
4. Settings › Alert rules lists the six new rules; each can be switched off.

## D4. Revision 5

1. Overview: a 9300-16i shows as one tile with two gauges ("Chip 1", "Chip 2") and ports 0–15.
2. If the helper is not enabled at boot, Settings › Root access shows the Task Scheduler line;
   after running the task it disappears (next refresh).
3. Temperature chart: 7 days and 30 days; "Export history…" downloads the three CSV files.
4. RAID card (if any): "Health" and "Hours" columns filled; `run/storcli/smart-*.txt` in the
   diagnostic, serial numbers masked. "Locate" makes the bay blink; "Stop" turns it off; without
   "Stop" it goes off after 30 minutes (event "locate LED … off (timer)").
5. HBA with an SES backplane: an "Enclosure" card with fans, power supplies and temperature, and the
   bays with their disks; "Locate" on the Ports page blinks the bay. Without a backplane nothing
   is shown (send the diagnostic: `/sys/class/enclosure` and `storcli /c0/eall show all`).
6. Settings › Alert rules: "Disk wearing out", "Disk temperature", "Enclosure"; disk thresholds.

## E. Alerts and notifications

1. Settings › *Send a test*: a DSM notification arrives (desktop; e-mail and mobile if set in DSM).
2. Lower the HBA warning threshold below the current temperature and save: a warning alert and a
   notification within 5 minutes; raise it back: *back to normal* notification.
3. Link errors: the counters of a port with a known bad cable increase; the port turns orange and
   the diagnosis names the cable or the connector.
4. *Watch this port for 24 h*: any new error raises an alert.
5. *Reset the counters*: the table shows 0, sysfs still shows the old values.
6. Acknowledge an alert: no more notifications; it stays listed.
7. Export the resolved alerts as CSV and open it in a spreadsheet (French: `;` separator).

## F. Firmware

1. The firmware page compares the installed version with the index (9300-8i on 16.00.10.00 shows
   16.00.12.00 as newer).
2. *Search* works with Internet access, and says the bundled index is used without it.

## G. Upgrade and removal

1. Install the same SPK with a higher revision: the helper restarts by itself within a minute
   (new pid), the fingerprint matches the new program.
2. Stop the package: the monitor stops; the interface says the service is not running and offers
   the diagnostic file.
3. Uninstall: the unit file is gone; the helper is no longer running; `/opt/MegaRAID/storcli` is left
   as is (it belongs to the administrator).
