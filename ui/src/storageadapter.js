/* Storage Adapter for DSM — desktop application.
 * Runs inside the DSM desktop with DSM's own Vue and window components (v-app-instance,
 * v-app-window), like UPS Insight. English and French; the language follows the DSM session.
 * Read-only: the only commands sent to a card are a disk's locate LED and silencing an alarm; other actions are shown disabled.
 */
(function () {
  'use strict';

  var APP = 'SYNO.SDS.App.StorageAdapter';
  var BASE = (window.STA_DEV_BASE || '/webman/3rdparty/storageadapter/');
  var UI_BUILD = window.STA_DEV_BUILD || '@UI_BUILD@';   // "0.1.0-16", written by make sync: compared with the package installed, to catch a page the browser kept in cache

  // ---------------------------------------------------------------- i18n
  var T = {
    enu: {
      overview: 'Overview', ports: 'Ports & links', raid: 'RAID arrays', alerts: 'Alerts', firmware: 'Firmware', settings: 'Settings',
      linksEvery: 'Links: {0} s', tempsEvery: 'Temperatures: {0} min', noDriver: 'no adapter driver',
      loading: 'Loading…', sessionExpired: 'Your DSM session has expired or you are not an administrator.',
      staleTitle: 'Storage Adapter was updated: reload the page', staleText: 'This window still runs the interface of build {0}, kept in cache by the browser; the package installed is build {1}. New screens, such as the bandwidth in use, appear after a reload. If the button is not enough: Ctrl+Shift+R (Cmd+Shift+R on a Mac).', staleBtn: 'Reload',
      stoppedTitle: 'The monitoring service is not running', stoppedText: 'Storage Adapter starts it with the package. Stop and run the package again in Package Center; if it still does not start, download the diagnostic file.',
      diag: 'Download diagnostic file', noCards: 'No LSI / Broadcom adapter found', noCardsText: 'Storage Adapter watches cards handled by the mpt2sas, mpt3sas, mpi3mr and megaraid_sas drivers. None is loaded with a card on this NAS.',
      // status
      stOk: 'Normal', stWarn: 'Check', stCrit: 'Critical', stUnknown: 'Unknown', notMeasured: 'Not measured',
      hbaSub: 'HBA · {0} chip · {1} mode', raidSub: 'Hardware RAID · {0} chip · {1} cache', chipUnknown: 'unknown',
      fwLabel: 'Firmware', pcieLabel: 'PCIe link', pcieMax: '{0} ×{1} (maximum)', pcieReduced: '{0} ×{1} (max {2} ×{3})',
      disksLabel: 'Disks', disksOf: '{0} of {1} ports', driverLabel: 'Driver', arraysLabel: 'Arrays', cacheLabel: 'Cache protection',
      arraysNone: 'none', cvReady: 'CacheVault ready', bbuReady: 'Battery ready', cvNot: '{0}: {1}', cvAbsent: 'none',
      portLegend: 'Ports · green: linked, orange: errors, grey: free',
      // banners
      bannerAlerts: '{0} active alert(s) on the {1} card', bannerAlertsMany: '{0} active alerts', allGood: 'Everything is normal',
      allGoodText: 'No active alert on the adapters. Links are read every {0} s, temperatures every {1} min.',
      overheat: 'Overheating: {0} at {1} °C', overheatText: 'Above the critical threshold of {0} °C for {1} min. Check the fan and the airflow around the card.',
      seePort: 'View port {0}', seeAlerts: 'View alerts', editThresholds: 'Edit thresholds', seeFirmware: 'View firmware', seeRaid: 'View RAID arrays',
      noHelper: 'Root access is not enabled', noHelperText: 'Ports, PCIe link and kernel events work. Temperatures and RAID arrays need storcli, which needs root: enable the helper once.',
      noStorcli: 'storcli is not installed', noStorcliText: 'Temperatures and RAID arrays come from Broadcom\'s storcli. You can install it from Settings › Sources and licences, under your own responsibility.',
      setUp: 'Set up',
      // overview
      tempChart: 'Chip temperature, 24 h', tempChartLimit: 'Temperatures, 24 h · dashes: critical threshold', h24: '−24 h', h12: '−12 h', nowW: 'Now',
      lastEvents: 'Latest events', noEvents: 'No event yet.', today: 'Today', yesterday: 'Yesterday',
      // events
      ev_link_errors: 'Port {phy}: first link errors detected', ev_link_errors_n: 'Port {phy}: link errors ({rate} per hour)',
      ev_link_rate: 'Port {phy}: {rate} new invalid words in 1 h', ev_sync_errors: 'Port {phy}: {rate} losses of sync in 1 h',
      ev_firmware_newer: 'Firmware {latest} available for the {card}', ev_bios_newer: 'BIOS {latest} available for the {card}', ev_ctl_reset: 'Controller reset on the {card}',
      ev_cc_done: '{type} consistency check finished', ev_temperature_crit: '{card}: critical threshold exceeded ({crit} °C)',
      ev_temperature_warn: '{card}: high temperature ({warn} °C)', ev_resolved: '{card}: back to normal ({what})', ev_ack: '{card}: alert acknowledged ({what})',
      ev_counters_reset: '{card}: port counters reset', ev_watch: 'Port {phy}: watched for 24 h', ev_kernel: '{card}: {msg}', ev_test_notify: 'Test notification sent',
      ev_vd_degraded: '{card}: {type} array {state}', ev_pd_failed: '{card}: disk {slot} failed', ev_pcie_reduced: '{card}: PCIe link reduced to ×{width}',
      ev_cache_protection: '{card}: cache protection {state}', ev_mem_errors: '{card}: memory errors', ev_card_missing: '{card}: card missing or silent',
      // rules (short names)
      r_temperature: 'temperature', r_link_errors: 'link errors', r_sync_errors: 'losses of sync', r_ctl_reset: 'controller reset', r_card_missing: 'card missing',
      r_vd_degraded: 'array', r_pd_failed: 'disk', r_pcie_reduced: 'PCIe link', r_cache_protection: 'cache protection', r_mem_errors: 'card memory',
      // ports page
      card: 'Card', resetCounters: 'Reset the counters', resetDone: 'Counters reset (the card itself is not changed)',
      resetConfirm: 'Start the counters of this card from zero? Only Storage Adapter\'s view is reset; nothing is written to the card.',
      connector: 'Connector {0}', port: 'Port {0}', noDisk: 'No disk', free: 'Free', errorsW: 'Errors',
      colPort: 'Port', colDisk: 'Disk', colWhere: 'Device', colRate: 'Rate', colInvalid: 'Invalid words', colDisparity: 'Disparity', colSync: 'Loss of sync',
      colResets: 'Resets', colState: 'State', stNormal: 'Normal', stCable: 'Suspect cable', stFree: 'Free', stConnector: 'Check connector', stCard: 'Check card',
      diagCable: 'Port {0}: the cable is the most likely cause', diagCableText: 'The errors affect only one lane of connector {1}. Shut the NAS down, reseat the cable, then swap this disk with the one of a neighbouring port. If the errors stay on port {0}, replace the cable.',
      diagConnector: 'Connector {0}: cable or backplane', diagConnectorText: 'Several ports of connector {0} collect errors. Reseat or replace its cable, and check the backplane or enclosure it feeds.',
      diagCard: 'Errors on several connectors', diagCardText: 'Ports of different connectors collect errors: look at the card itself (heat, seating in its slot, firmware) before the cables.',
      diagNone: 'No link errors', diagNoneText: 'No port of this card collects errors at the moment.',
      watch24: 'Watch this port for 24 h', watching: 'Watched until {0}', watchDone: 'Port watched for 24 h: an alert from the first new error',
      phyChart: 'Invalid words, port {0}, 7 days', alertFrom: 'alert from {0} / h', noPhy: 'This card does not show its ports to the kernel (MegaRAID): see RAID arrays.',
      sinceReset: 'Counters since {0}',
      // raid page
      blink: 'Blink a disk', checkConsistency: 'Check consistency', readOnlyBeta: 'This version only switches locate LEDs and silences alarms: this action will come in a later version',
      vdTitle: 'Virtual disk {0} · {1}', tolerates: '{0} · tolerates the failure of {1} disk(s)', toleratesNone: '{0} · no redundancy',
      usable: 'Usable capacity', disksW: 'Disks', strip: 'Strip size', writeP: 'Write', readP: 'Read', seenAs: 'Seen by DSM as',
      vd_optimal: 'Optimal', vd_degraded: 'Degraded', vd_partially_degraded: 'Partially degraded', vd_offline: 'Offline', vd_recovery: 'Recovering', vd_other: 'Unknown',
      colSlot: 'Slot', colModel: 'Model', colTemp: 'Temp.', colMedia: 'Media err.', colOther: 'Other err.', colSmart: 'SMART alert', yes: 'Yes', no: 'No',
      pd_online: 'Online', pd_rebuild: 'Rebuilding', pd_failed: 'Failed', pd_unconfigured: 'Unconfigured', pd_hotspare: 'Hot spare', pd_jbod: 'JBOD', pd_offline: 'Offline', pd_other: 'Unknown',
      cacheProt: 'Cache protection', ready: 'Ready', cvCharge: 'CacheVault supercapacitor charge', bbuCharge: 'battery charge', nextTest: 'Next test', temperature: 'Temperature',
      bgTasks: 'Background tasks', patrolRead: 'Patrol read', priority: 'priority {0} %', lastCc: 'Last consistency check', noErrors: 'no error',
      rebuild: 'Rebuild', none: 'None', rebuilding: 'Disk {0}', ifCacheFails: 'If cache protection fails', ifCacheText: 'Without CacheVault, a power cut can lose the pending writes.',
      autoAction: 'Automatic action', toWT: 'Switch to Write Through', keepWB: 'Keep Write Back and alert me', noRaid: 'No MegaRAID card on this NAS.',
      noRaidData: 'RAID data comes from storcli: not available yet.', notRunning: 'Not running', nextAt: 'next {0}',
      // alerts page
      activeN: '{0} active', alertSettings: 'Alert settings', ack: 'Acknowledge', acked: 'Acknowledged', since: 'Since {0}', on: 'On {0}', resolvedTitle: 'Resolved alerts',
      exportCsv: 'Export as CSV', colStart: 'Start', colSev: 'Severity', colCard: 'Card', colProblem: 'Problem', colDuration: 'Duration',
      sev_crit: 'Critical', sev_warn: 'Warning', sev_info: 'Information', noActive: 'No active alert.', noResolved: 'No resolved alert yet.',
      alertNote: 'An acknowledged alert stays listed but sends no more notifications unless it gets worse. You are also told when everything is back to normal.',
      a_link_errors: 'Port {phy}: unstable link', a_link_errors_t: '{rate} invalid words per hour on the {card}, for a threshold of {threshold}. The cable of connector {connector} is the most likely cause.',
      a_sync_errors: 'Port {phy}: losses of sync', a_sync_errors_t: '{rate} losses of sync or link resets in one hour on the {card}, for a threshold of {threshold}.',
      a_ctl_reset: 'Controller reset of the {card}', a_ctl_reset_t: 'The controller was reset; its disks could not be reached during the reset.', a_ctl_reset_sata: ' The installed firmware has this known defect with SATA disks.',
      a_temperature_crit: 'Overheating: {card} at {temp} °C', a_temperature_warn: 'High temperature: {card} at {temp} °C',
      a_temperature_t: 'Above the {which} threshold of {limit} °C. Check the fan and the airflow around the card.', critW: 'critical', warnW: 'warning',
      a_card_missing: '{card} missing or silent', a_card_missing_t: 'The card no longer shows in the system for 3 reads in a row.',
      a_vd_degraded: '{type} array {state}', a_vd_degraded_t: 'Virtual disk {vd} of the {card} is {state}.', a_vd_pd: ' Disk {pd} is involved.',
      a_pd_failed: 'Disk {slot} failed', a_pd_failed_t: 'State {state} on the {card}.', a_pd_smart: ' The disk raises a SMART alert.',
      a_pcie_reduced: 'PCIe link reduced', a_pcie_reduced_t: 'The {card} runs at PCIe {gen}.0 ×{width} instead of {maxGen}.0 ×{maxWidth}. Check the slot and reseat the card.',
      a_cache_protection: 'Cache protection not ready', a_cache_protection_t: 'CacheVault or battery: {state}. Without it, a power cut can lose the pending writes.',
      a_mem_errors: 'Card memory errors', a_mem_errors_t: '{correctable} corrected and {uncorrectable} uncorrected errors in the card\'s memory.',
      p_temperature: 'High temperature: {temp} °C', p_cache_learn: 'Cache in Write Through during the CacheVault test', p_pcie_reduced: 'PCIe link reduced to ×{width}',
      p_vd_degraded: '{type} array degraded, disk {pd}', p_pd_failed: 'Disk {slot} failed',
      // firmware
      lastSearch: 'Last search {0}', never: 'never', search: 'Search', searchDone: 'Index checked', searchFail: 'Could not reach the index: the bundled index is used',
      installed: 'Installed', latestKnown: 'Latest known', broadcom: 'Broadcom site', newerFound: 'Newer version found', upToDate: 'Up to date', unknownModel: 'Model not in the index',
      oemCard: 'OEM card', whyMatters: 'Why this version matters', concerned: ' You are concerned: {0} SATA disk(s) are connected to this card', concernedReset: ', and a reset happened on {0}.',
      reliability: 'Detection reliability', confirmed: 'Version confirmed for this model', unconfirmed: 'Version not yet confirmed for this model', frozenBranch: 'Latest of the {0} branch, which no longer changes',
      broadcomCard: 'Broadcom original card', vendorSite: '{0} site', vendorLine: 'Compared with {0}\'s own firmware line', oemText: 'Dell, HPE or Lenovo cards follow their own firmware', oemCardIs: 'OEM card: compare with the vendor\'s own firmware',
      colComponent: 'Component', colInstalled: 'Installed', colLatest: 'Latest known', fwComp: '{0} · firmware', biosComp: '{0} · BIOS',
      searchTitle: 'Searching for new versions', weekly: 'Search every week', notifyDsm: 'Tell me with a DSM notification', detectOnly: 'Detection only',
      detectOnlyText: 'The application compares versions and never writes to the card. To install a firmware, follow the card vendor\'s procedure. Versions not yet confirmed are shown here but never notified.',
      noFwCard: 'Nothing to compare yet.',
      // settings
      tabRules: 'Alert rules', tabSources: 'Sources and licences', chipTemp: 'Chip temperature', warning: 'Warning', critical: 'Critical', endBelow: 'Alert ends below {0} °C',
      tempNote: 'The alert ends {0} °C below the threshold, to avoid bursts of notifications. Without a sensor, the card shows "Not measured", never "Normal".',
      notifyBy: 'Notify me by', nDesktop: 'Notification on the DSM desktop', nEmail: 'E-mail, with the account set in DSM', nMobile: 'Notification on the phone, with DS finder',
      nNote: 'E-mail and phone follow DSM\'s Notification settings (Control Panel › Notification).', critHeat: 'On critical overheating', repeat30: 'Repeat the notification every 30 min',
      shutdown10: 'Shut the NAS down cleanly after 10 min', watched: 'Watched problems', colIssue: 'Problem', colTrigger: 'Trigger',
      i_card_missing: 'Card missing or silent', t_card_missing: '3 failed reads in a row', i_vd_degraded: 'Array degraded or offline', t_vd_degraded: 'As soon as the state changes',
      i_pd_failed: 'Disk failed or SMART alert', t_pd_failed: 'As soon as detected', i_ctl_reset: 'Controller reset', t_ctl_reset: 'Each occurrence',
      i_link_errors: 'Invalid words, disparity', t_link_errors: '{0} per hour · critical at {1}', i_sync_errors: 'Losses of sync, resets', t_sync_errors: 'From {0} · critical at {1} per hour',
      i_pcie_reduced: 'PCIe link reduced', t_pcie_reduced: 'Speed or width below the maximum', i_cache_protection: 'Cache protection missing', t_cache_protection: 'CacheVault or battery not ready',
      i_mem_errors: 'Card memory errors', t_mem_errors: 'From 1 error', i_temperature: 'Chip temperature', t_temperature: 'Thresholds on the left',
      sendTest: 'Send a test', testSent: 'Test notification sent', save: 'Save', saved: 'Settings saved', saveFailed: 'Could not save the settings',
      whereFrom: 'Where the measurements come from', colMeasure: 'Measurement', colSource: 'Source', colCards: 'Cards', colFreq: 'Frequency',
      // new checks: PCIe errors, controller event log, hot spares, foreign drives, controller status
      ev_pcie_errors: '{card}: uncorrectable PCIe error', ev_pcie_corrected: '{card}: {rate} corrected PCIe errors in 1 h', ev_ctl_event: '{card}: {desc}',
      ev_foreign_config: '{card}: {count} drive(s) of a foreign configuration', ev_spare_used: '{card}: hot spare used ({spares} left)', ev_ctl_status: '{card}: controller {status}',
      r_pcie_errors: 'PCIe errors', r_pcie_corrected: 'corrected PCIe errors', r_ctl_event: 'controller event', r_foreign_config: 'foreign drives', r_spare_used: 'hot spare', r_ctl_status: 'controller status',
      a_pcie_errors: 'Uncorrectable PCIe error', a_pcie_errors_t: 'The {card} lost data on its PCIe link ({nonfatal} non-fatal, {fatal} fatal). Reseat the card, check the riser and the slot; the driver may have reset the card.',
      a_pcie_corrected: 'Frequent corrected PCIe errors', a_pcie_corrected_t: '{rate} errors corrected by the {card}\'s PCIe link in one hour (threshold {threshold}). Nothing is lost yet: a marginal slot, riser or seating is the usual cause.',
      a_ctl_event: 'Critical controller event', a_ctl_event_t: 'From the {card}\'s own log: {desc}',
      a_foreign_config: 'Foreign configuration', a_foreign_config_t: '{count} drive(s) of the {card} carry an array made on another controller and not imported. Import or clear it with the vendor tool: Storage Adapter never writes to the card.',
      a_spare_used: 'Hot spare used', a_spare_used_t: 'The {card} has {spares} hot spare(s) left instead of {was}: one replaced a failed disk. Add a new spare; acknowledge if you keep fewer on purpose.',
      a_ctl_status: 'Controller needs attention', a_ctl_status_t: 'The {card} reports "{status}" without a failed disk or array: look at its event log.',
      i_pcie_errors: 'Uncorrectable PCIe error', t_pcie_errors: 'Each occurrence', i_pcie_corrected: 'Corrected PCIe errors', t_pcie_corrected: 'From 10 per hour',
      i_ctl_event: 'Critical event in the controller log', t_ctl_event: 'Critical or fatal, not covered above', i_foreign_config: 'Foreign configuration', t_foreign_config: 'As soon as detected',
      i_spare_used: 'Hot spare used', t_spare_used: 'Fewer spares than before', i_ctl_status: 'Controller needs attention', t_ctl_status: 'Not explained by another alert',
      aerNone: 'no PCIe error', aerCor: '{0} corrected errors / h', aerUnc: 'uncorrectable errors', aerBoot: 'errors latched since boot', foreignW: 'Foreign',
      m_aer: 'PCIe errors (AER)', m_ctlLog: 'Controller event log', m_vendor: 'Other vendors\' cards', c_vendor: 'HPE, Microchip, Areca', aerSrc: 'aer_dev_* · config space · kernel log',
      m_ports: 'Port state and errors', m_pcie: 'PCIe link', m_temp: 'Temperature', m_raid: 'Arrays, disks, cache', m_sas2: 'Temperature and ports', m_events: 'Events and resets',
      c_hba: 'HBA SAS2 to SAS3.5', c_all: 'All', c_sas3: 'SAS3 and SAS3.5', c_mr: 'MegaRAID', c_sas2: 'HBA SAS2', kernelLog: 'kernel log',
      f_temp: '{0} min, {1} min in alert', f_raid: '{0} h and at each event', f_cont: 'Continuous', f_later: 'not in this version',
      openSource: 'Open source projects used', colProject: 'Project', colContrib: 'Contribution', colLicence: 'Licence',
      os_hba: 'Index of known firmware, health rules, counter baseline', os_mrd: 'Reading storcli\'s JSON, alert end margin, event log', os_smart: 'Notification model and return to normal',
      os_sasutils: 'Reading the SAS counters in the kernel', os_node: 'List of useful MegaRAID measurements', os_lsi: 'Reference temperature thresholds, no code reused',
      os_xz: 'Unpacking Broadcom\'s storcli archive', os_spksrc: 'DSM package toolchain',
      storcliFound: 'storcli found', storcliMissing: 'storcli not installed', storcliText: 'Broadcom\'s proprietary tool, to install yourself: the application does not ship it.',
      change: 'Change…', installStorcli: 'Install storcli…', removeStorcli: 'Uninstall', removeConfirm: 'Remove the storcli installed by Storage Adapter?', removed: 'storcli removed',
      installedByApp: 'Installed by Storage Adapter on {0}, licence accepted by {1}.', untrusted: 'not used: {0}',
      helperTitle: 'Root access (helper)', helperOn: 'Enabled: the vendor tools run through the root helper (pid {0}).', helperOff: 'Not enabled. Temperatures, RAID arrays, PCIe errors on DSM 7.1 kernels and installing the vendor tools need it.',
      helperHow: 'One time, as an administrator, create this DSM Task Scheduler task:', taskSteps: ['Control Panel › Task Scheduler › Create › Triggered Task › User-defined script.', 'General: User root, Event Boot-up.', 'Task Settings › Run command: paste the line below (Copy button), then OK.', 'Select the task and click Run. It starts at each boot by itself.'], taskResult: 'Task Scheduler › the task › Action › View result shows OK, or what went wrong. The line runs the program only if it matches the fingerprint DSM installed with the package.',
      helperWhat: 'The helper is a small root service that only runs read-only queries of the vendor tools, reads the kernel log and the PCIe configuration space of the cards, and installs a tool when you ask. systemd runs it only if its program matches the fingerprint installed with the package. To undo: delete the Task Scheduler task, then, as root, systemctl disable --now {0}.',
      copy: 'Copy', copied: 'Copied', diagTitle: 'Diagnostic (beta)', diagText: 'The file holds the logs, the raw kernel and storcli data, the settings and the alerts. Serial numbers are masked. Attach it to any problem report.',
      debugLog: 'Detailed debug log', chooseStorcli: 'storcli to use', automatic: 'automatic',
      // install dialog
      instTitle: 'Install storcli (Broadcom)', instText1: 'storcli is a proprietary tool of Broadcom. Storage Adapter does not ship it: it downloads it for you from Broadcom\'s site, checks the SHA-256 fingerprint of the archive against the one known to the application, and installs storcli64 in /opt/MegaRAID/storcli with Broadcom\'s licence notice.',
      instText2: 'You install it under your own responsibility, under the terms of Broadcom\'s licence. Storage Adapter only runs it to read (show … J); it never changes a card.',
      recommended: 'recommended for your cards', instAccept: 'I accept Broadcom\'s licence terms and install storcli under my own responsibility.', licenceLink: 'Broadcom\'s download page and licence',
      install: 'Install', cancel: 'Cancel', close: 'Close', inst_starting: 'Starting…', inst_downloading: 'Downloading from {1}… {0}', inst_verifying: 'Checking the SHA-256 fingerprint…',
      inst_extracting: 'Unpacking…', inst_done: '{2} {0} installed: {1}', inst_error: 'Installation failed: {0}', needHelper: 'Enable root access first (Settings › Root access).',
      err_download_failed: 'download failed ({0}); check the NAS\'s Internet access', err_checksum_mismatch: 'the archive does not match the expected fingerprint: nothing was installed',
      err_extract_failed: 'cannot unpack the archive ({0})', err_no_curl: 'curl not found on the NAS', err_write_failed: 'cannot write the program ({0})', err_unknown_package: 'unknown package',
      pkg_p39: 'StorCLI P39 · {0} · {1} MB', pkg_p28: 'StorCLI P28 · {0} · {1} MB',
      pkgn_p39: 'Current release: MegaRAID 93xx to 96xx, HBA 94xx to 96xx.', pkgn_p28: 'Older release, still supporting SAS3 HBAs such as the 9300 and 9305 (dropped from later releases).',
      'pkgn_perc7.2313': 'Dell PERC H330, H730, H740, H830, H840 and later (A14).', 'pkgn_ssacli6.60': 'HPE Smart Array P and E series, SR Gen10 and Gen11 controllers.',
      'pkgn_arcconf5.09': 'SmartRAID and SmartHBA 3100/3200, HBA 1100/1200 (smartpqi driver).', 'pkgn_arcconf3.07': 'Older release for Adaptec Series 6, 7, 8 and HBA 1000 (aacraid driver).',
      // other vendors
      toolsForCards: 'Tool for each card', toolInstalled: 'installed', toolToInstall: 'to install', installForCards: 'Install the tools for my cards…',
      installForCardsText: 'Chosen from the models detected: {0}. Each vendor\'s licence is shown before its tool is installed.', nextTool: 'Next: {0}',
      toolFound: '{0} found', toolMissing: '{0} not installed', toolText: '{0}\'s proprietary tool, for {1}. The application does not ship it.', toolFor: 'your {0}',
      installTool: 'Install {0}…', removeToolConfirm: 'Remove the {0} installed by Storage Adapter?', toolRemoved: '{0} removed', noArchive: 'No archive known yet for this tool: install it yourself in {0} (root-owned), then it is used automatically.',
      percByStorcli: 'storcli also reads Dell PERC cards: installing it is enough.',
      noTool: '{0} is not installed', noToolText: 'Temperatures and RAID arrays of your {1} come from {0}. You can install it from Settings › Sources and licences, under your own responsibility.',
      noRaidDataTool: 'RAID data comes from {0}: not available yet.',
      instTitleX: 'Install {0} ({1})', instDownload: '{0} is a proprietary tool of {1}. Storage Adapter does not ship it: it downloads it for you from {1}\'s site, checks the SHA-256 fingerprint of the archive against the one known to the application, and installs it in {2} with its licence.',
      instUpload: '{0} is a proprietary tool of {1}, which hands it out only once you accept its licence on its site. Download {3} from {1}\'s page below, then choose the file here: the NAS checks its SHA-256 fingerprint against the one known to the application before installing it in {2}.',
      instText2X: 'You install it under your own responsibility, under the terms of {0}\'s licence. Storage Adapter only runs it to read; it never changes a card.',
      instAcceptX: 'I accept {0}\'s licence terms and install {1} under my own responsibility.', licenceLinkX: '{0}\'s download page and licence',
      chooseFile: 'Archive downloaded from {0} ({1}):', wrongName: 'This is not {0}: its fingerprint will not match.', useUpload: 'Download it in my browser instead',
      inst_uploading: 'Sending the archive to the NAS… {0}', err_no_upload: 'no archive received', err_wrong_size: 'the file does not have the expected size: is it the right archive?',
      err_bad_source: 'this archive cannot be installed that way', err_source_not_allowed: 'this archive cannot be installed that way', err_upload_failed: 'sending the archive failed ({0})',
      // revision 5: boot banner, history, disks behind RAID cards, enclosures, locate, maintenance
      bootTitle: 'The root helper will not come back after a reboot', bootText: 'It runs now but is not enabled at boot: after the next restart, temperatures, RAID arrays and disk health go blank. Create the Task Scheduler task below once: it enables the helper at boot and starts it again at each boot.',
      tempChartR: 'Chip temperature, {0}', tempChartLimitR: 'Temperatures, {0} · dashes: critical threshold', r24: '24 h', r7: '7 days', r30: '30 days', dAgo: '−{0} d',
      exportHistory: 'Export history…', expTemps: 'Card temperatures (CSV)', expPorts: 'Port errors per hour (CSV)', expDisks: 'Disk temperatures (CSV)',
      boardSub: '{0} controllers on one board · {1}', fwMismatch: 'Not the same on both chips', fwMismatchTip: 'The chips of this board run different firmware. Each chip is flashed on its own: bring them to the same version.', chipN: 'Chip {0}',
      // revision 7: overview
      kAdapters: 'Adapters', kChips: '{0} controller chips', kHba: '{0} HBA', kRaid: '{0} RAID', kDisks: 'Disks connected', kOnPorts: 'on {0} ports', kHottest: 'Hottest chip',
      kFirmware: 'Firmware', kFwNew: 'update(s) available', kFwUnknown: 'index not checked yet',
      stPartial: 'Partial data', partialTip: 'Temperature and health are not read yet: {0}.',
      tempNeedsHelper: 'Needs the root helper', needTool: 'Needs {0}', notReported: 'Not reported by the card',
      warnAt: 'Warning from {0} °C', critAt: 'Critical from {0} °C', range24: '24 h: {0}–{1} °C', range24None: '24 h: —', range24Tip: 'Lowest and highest reading over the last 24 hours',
      portsLabel: 'Ports', lgLinked: 'linked', lgErrors: 'errors', lgFree: 'free', portsErr: '{0} port(s) with errors', portsNoErr: 'no link error',
      fwAvail: '{0} available', biosAvail: 'BIOS {0} available',
      pcieBwT: '≈ {0} GB/s', pcieAtMax: 'maximum of the card', pcieAtMaxBoth: 'maximum of the card and the slot',
      pcieSlotLimit: 'limited by the slot: the card can do {0} ×{1}', pcieBelow: 'below what card and slot allow ({0} ×{1})',
      pcieSlotAdvice: 'The motherboard port gives fewer lanes or an older generation than the card supports. To get the full bandwidth, move the card to a slot wired with more lanes (often the first x16 slot, next to the processor).',
      pcieBelowAdvice: 'Both ends could do more: reseat the card, check any riser or extension cable, and leave the PCIe link speed on Auto in the BIOS.',
      wCard: 'On the card', wFar: 'Disk side', wLanes: '{0} lanes', wBackplane: 'Backplane {0}', wBackplaneAny: 'Backplane with enclosure management', wBackplaneSub: 'Reported by the card (SES)',
      wFanout: 'Breakout cable to 4 disks', wFanoutSub: 'A guess: no backplane reported. Choose the right one below',
      wBackplaneType: 'Backplane · {0}', wByYou: 'Set by you', wAuto: 'Automatic', wChooseTip: 'No card reports its cables: choose what this connector is plugged into',
      cableNames: { bp8087: 'Mini-SAS SFF-8087', bp8643: 'Mini-SAS HD SFF-8643', bp8654: 'SlimSAS SFF-8654', bp8611: 'OCuLink SFF-8611', fanout: 'Breakout to 4 SATA/SAS disks', jbod: 'External enclosure (JBOD)' }, wJbod: 'External enclosure (JBOD)', wJbodSub: 'External cable',
      pcieCardCap: 'Card can do', pcieNegotiated: 'Link now', pciePort: 'Motherboard port can do', pcieSlot: 'Physical slot', pcieUnknown: 'unknown',
      pcieNoBios: 'not described by the BIOS', pcieSlotSize: 'x{0} slot, x{1} wired',
      slotLine: 'Slot {0}x{1}, wired x{2}', portLine: 'Slot port: {0} ×{1} · {2}', biosLabel: 'BIOS',
            dmLabel: 'Disk demand', dmHdd: '{0} HDD', dmSataSsd: '{0} SATA SSD', dmSasSsd: '{0} SAS SSD', dmNvme: '{0} NVMe', dmCap: 'link {0}',
      ioLabel: 'In use now', ioSplit: 'read {0} · write {1}', ioPct: '{0} · {1} % of the link', ioVOk: 'Normal load', ioVNear: 'High load', ioVOver: 'Link saturated', unitMBs: 'MB/s', unitGBs: 'GB/s', colIo: 'In use',
      ioPeak24: 'Peak 24 h: {0} ({1})', ioPeak7: 'peak 7 days: {0} ({1})', ioLiveOnly: 'Peaks appear after a few minutes', ioAvg30: 'Average of the last 30 s',
      ioEstMark: 'Disk demand estimated above', ioTip: 'Measured from DSM\'s disk counters every 2 seconds while this page is open: everything the disks of this card read and write. Peaks are 30 s averages kept by the service, also when the page is closed. Behind a RAID card, DSM sees the arrays, not each disk, and the card\'s own rebuild traffic does not appear.',
      dmVOk: 'No risk of saturation', dmVNear: 'May saturate', dmVOver: 'Likely to saturate',
      dmOk: 'All disks working at once need about {0}, {2} % of the {1} the PCIe link carries.',
      dmNear: 'All disks working at once can need about {0}, {2} % of the {1} the PCIe link carries: scrubs and rebuilds may slow down a little.',
      dmOver: 'All disks working at once can need about {0}, more than the {1} the PCIe link carries ({2} %): scrubs, rebuilds and parity checks will be held back by the PCIe link.',
      dmSlotHint: 'In a slot wired like the card, the link would carry {0}.',
      dmTip: 'Estimate of the sequential throughput of all disks read at the same time (scrub, rebuild), by kind: about 280 MB/s per hard disk (limited by its platters), 550 MB/s per SATA SSD, 1.1 GB/s per SAS SSD, 3.5 GB/s per NVMe drive (limited by their interface, and by the drive\'s own link when the card reports it), compared with the negotiated PCIe link after encoding.',
      kSlot: 'Slot', kWired: 'Wired', kLink: 'Link now', kCard: 'Card max', kErrors: 'PCIe errors', cardLanes: 'card ×{0}', vMax: 'Full bandwidth', vSlot: 'Limited by the slot', vLow: 'Below capacity',
      tabRoot: 'Root access', rootOk: 'Running, enabled at boot', rootNoBoot: 'Running, not enabled at boot', rootOff: 'Not running',
      rootNeedsTitle: 'What needs it', rootNeeds: ['Card temperatures', 'RAID arrays, cache protection and maintenance tasks', 'Disk health behind RAID cards (SMART)', 'PCIe errors on DSM 7.1 kernels', 'Locate LEDs and alarm silencing', 'Installing the vendor tools'],
      rootWithout: 'Without it, ports, link errors, the PCIe link and kernel events still work.', rootWhatTitle: 'What it does',
      noTempData: 'No temperature reading over this period', noTempWait: 'Readings come every few minutes.', allEvents: 'Show all ({0})', fewerEvents: 'Show fewer',
      locate: 'Locate', locateStop: 'Stop', locating: 'Blinking until {0}', locateOn: 'Locate LED of {0} on for {1} min', locateOff: 'Locate LED of {0} off',
      actionFailed: 'The card refused the command ({0})', colLocate: 'LED',
      silence: 'Silence the alarm', silenceConfirm: 'Silence the alarm buzzer of the {0}? The problem that set it off stays.', silenced: 'Alarm silenced',
      colHealth: 'Health', colHours: 'Hours', hDefects: '{0} reallocated', hPending: '{0} pending', hOk: 'OK', hFail: 'Failing',
      smartNote: 'Health and hours: SMART data read through the card with DSM\'s smartctl, every hour with the arrays.',
      enclTitle: 'Enclosure {0}', enclSub: '{0} · {1} of {2} bays used', fansW: 'Fans', psusW: 'Power supplies', sensorsW: 'Temperature', baysW: 'Backplane bays',
      bayEmpty: 'empty', noSensors: 'No fan, power supply or temperature sensor: SGPIO backplane, or none.', sesBays: 'Bays reported by the kernel (ses driver)',
      maint: 'Maintenance', modeOff: 'disabled', nextShort: 'next {0}', runsN: '{0} runs', learnCycle: 'Battery learn cycle', ccShort: 'Consistency check',
      maintOff: 'Neither patrol read nor a scheduled consistency check runs: a bad sector on rarely read data is only found during a rebuild, when it is too late. Turn one on with the vendor tool.',
      diskTemps: 'Disks behind RAID cards',
      a_pd_health: 'Disk {slot} is wearing out', a_pd_health_t: '{model} in bay {slot} of the {card}: {realloc} reallocated sectors (reference {reallocWas}), {pending} waiting for reallocation, {media} media errors (reference {mediaWas}). Plan its replacement; acknowledging makes the current counts the reference.',
      a_pd_health_crit: ' The disk itself predicts its failure: replace it now.',
      a_pd_temp: 'Disk {slot} too hot', a_pd_temp_t: '{model} in bay {slot} of the {card} is at {temp} °C (warning {warn} °C, critical {crit} °C). Check the enclosure\'s fans and airflow.',
      a_enclosure: 'Enclosure problem', a_enclosure_t: 'On the {card}: {what}.',
      i_pd_health: 'Disk wearing out (SMART)', t_pd_health: 'Reallocated or pending sectors, media errors', i_pd_temp: 'Disk temperature', t_pd_temp: 'From {0} °C, critical {1} °C',
      i_enclosure: 'Enclosure: fan, power supply, bay', t_enclosure: 'As soon as reported',
      ev_locate_on: '{card}: locate LED of {slot} on ({user})', ev_locate_off: '{card}: locate LED of {slot} off ({user})', ev_silence: '{card}: alarm silenced ({user})',
      ev_pd_health: '{card}: disk {slot} wearing out', ev_pd_temp: '{card}: disk {slot} at {temp} °C', ev_enclosure: '{card}: {what}',
      r_pd_health: 'disk wear', r_pd_temp: 'disk temperature', r_enclosure: 'enclosure',
      m_smart: 'Disk health behind RAID cards', c_smart: 'MegaRAID, PERC, HPE Smart Array', m_encl: 'Backplanes and disk shelves', c_encl: 'All (with SES)',
      writesNote: 'Storage Adapter writes nothing to a card, except a locate LED or silencing an alarm when you ask for it.',
    },
    fre: {
      overview: 'Vue d\'ensemble', ports: 'Ports et liaisons', raid: 'Grappes RAID', alerts: 'Alertes', firmware: 'Firmware', settings: 'Réglages',
      linksEvery: 'Liaisons : {0} s', tempsEvery: 'Températures : {0} min', noDriver: 'aucun pilote de carte',
      loading: 'Chargement…', sessionExpired: 'Votre session DSM a expiré ou vous n\'êtes pas administrateur.',
      staleTitle: 'Storage Adapter a été mis à jour : rechargez la page', staleText: 'Cette fenêtre exécute encore l\'interface de la version {0}, gardée en cache par le navigateur ; le paquet installé est la version {1}. Les nouveaux écrans, comme la bande passante utilisée, apparaissent après rechargement. Si le bouton ne suffit pas : Ctrl+Maj+R (Cmd+Maj+R sur Mac).', staleBtn: 'Recharger',
      stoppedTitle: 'Le service de surveillance ne tourne pas', stoppedText: 'Storage Adapter le démarre avec le paquet. Arrêtez puis relancez le paquet dans le Centre de paquets ; s\'il ne démarre toujours pas, téléchargez le fichier de diagnostic.',
      diag: 'Télécharger le fichier de diagnostic', noCards: 'Aucune carte LSI / Broadcom trouvée', noCardsText: 'Storage Adapter surveille les cartes gérées par les pilotes mpt2sas, mpt3sas, mpi3mr et megaraid_sas. Aucun n\'est chargé avec une carte sur ce NAS.',
      stOk: 'Normal', stWarn: 'À vérifier', stCrit: 'Critique', stUnknown: 'Inconnu', notMeasured: 'Non mesurée',
      hbaSub: 'HBA · puce {0} · mode {1}', raidSub: 'RAID matériel · puce {0} · cache {1}', chipUnknown: 'inconnue',
      fwLabel: 'Firmware', pcieLabel: 'Lien PCIe', pcieMax: '{0} ×{1} (maximum)', pcieReduced: '{0} ×{1} (max {2} ×{3})',
      disksLabel: 'Disques', disksOf: '{0} sur {1} ports', driverLabel: 'Pilote', arraysLabel: 'Grappes', cacheLabel: 'Protection du cache',
      arraysNone: 'aucune', cvReady: 'CacheVault prêt', bbuReady: 'Batterie prête', cvNot: '{0} : {1}', cvAbsent: 'aucune',
      portLegend: 'Ports · vert : lié, orange : erreurs, gris : libre',
      bannerAlerts: '{0} alerte(s) active(s) sur la carte {1}', bannerAlertsMany: '{0} alertes actives', allGood: 'Tout est normal',
      allGoodText: 'Aucune alerte active sur les cartes. Les liaisons sont lues toutes les {0} s, les températures toutes les {1} min.',
      overheat: 'Surchauffe : {0} à {1} °C', overheatText: 'Au-dessus du seuil critique de {0} °C depuis {1} min. Vérifiez le ventilateur et le passage d\'air autour de la carte.',
      seePort: 'Voir le port {0}', seeAlerts: 'Voir les alertes', editThresholds: 'Modifier les seuils', seeFirmware: 'Voir le firmware', seeRaid: 'Voir les grappes',
      noHelper: 'Accès root non activé', noHelperText: 'Les ports, le lien PCIe et les événements du noyau fonctionnent. Les températures et les grappes RAID passent par storcli, qui demande root : activez l\'assistant une fois.',
      noStorcli: 'storcli n\'est pas installé', noStorcliText: 'Les températures et les grappes RAID viennent de storcli, l\'outil de Broadcom. Vous pouvez l\'installer depuis Réglages › Sources et licences, sous votre responsabilité.',
      setUp: 'Configurer',
      tempChart: 'Température des puces, 24 h', tempChartLimit: 'Températures, 24 h · tirets : seuil critique', h24: '−24 h', h12: '−12 h', nowW: 'Maintenant',
      lastEvents: 'Derniers événements', noEvents: 'Aucun événement pour l\'instant.', today: 'Auj.', yesterday: 'Hier',
      ev_link_errors: 'Port {phy} : premières erreurs de liaison détectées', ev_link_errors_n: 'Port {phy} : erreurs de liaison ({rate} par heure)',
      ev_link_rate: 'Port {phy} : {rate} nouveaux mots invalides en 1 h', ev_sync_errors: 'Port {phy} : {rate} pertes de synchro en 1 h',
      ev_firmware_newer: 'Firmware {latest} disponible pour la {card}', ev_bios_newer: 'BIOS {latest} disponible pour la {card}', ev_ctl_reset: 'Réinitialisation du contrôleur {card}',
      ev_cc_done: 'Vérification de cohérence {type} terminée', ev_temperature_crit: '{card} : seuil critique dépassé ({crit} °C)',
      ev_temperature_warn: '{card} : température élevée ({warn} °C)', ev_resolved: '{card} : retour à la normale ({what})', ev_ack: '{card} : alerte acquittée ({what})',
      ev_counters_reset: '{card} : compteurs des ports remis à zéro', ev_watch: 'Port {phy} : surveillé pendant 24 h', ev_kernel: '{card} : {msg}', ev_test_notify: 'Notification de test envoyée',
      ev_vd_degraded: '{card} : grappe {type} {state}', ev_pd_failed: '{card} : disque {slot} en échec', ev_pcie_reduced: '{card} : lien PCIe réduit à ×{width}',
      ev_cache_protection: '{card} : protection du cache {state}', ev_mem_errors: '{card} : erreurs de mémoire', ev_card_missing: '{card} : carte absente ou muette',
      r_temperature: 'température', r_link_errors: 'erreurs de liaison', r_sync_errors: 'pertes de synchro', r_ctl_reset: 'réinitialisation', r_card_missing: 'carte absente',
      r_vd_degraded: 'grappe', r_pd_failed: 'disque', r_pcie_reduced: 'lien PCIe', r_cache_protection: 'protection du cache', r_mem_errors: 'mémoire de la carte',
      card: 'Carte', resetCounters: 'Remettre les compteurs à zéro', resetDone: 'Compteurs remis à zéro (la carte elle-même n\'est pas modifiée)',
      resetConfirm: 'Repartir de zéro pour les compteurs de cette carte ? Seul l\'affichage de Storage Adapter repart de zéro ; rien n\'est écrit dans la carte.',
      connector: 'Connecteur {0}', port: 'Port {0}', noDisk: 'Aucun disque', free: 'Libre', errorsW: 'Erreurs',
      colPort: 'Port', colDisk: 'Disque', colWhere: 'Périphérique', colRate: 'Débit', colInvalid: 'Mots invalides', colDisparity: 'Disparité', colSync: 'Perte synchro',
      colResets: 'Resets', colState: 'État', stNormal: 'Normal', stCable: 'Câble suspect', stFree: 'Libre', stConnector: 'Connecteur à vérifier', stCard: 'Carte à vérifier',
      diagCable: 'Port {0} : le câble est la cause la plus probable', diagCableText: 'Les erreurs ne touchent qu\'un brin du connecteur {1}. Éteignez le NAS, rebranchez le câble, puis échangez ce disque avec celui d\'un port voisin. Si les erreurs restent sur le port {0}, remplacez le câble.',
      diagConnector: 'Connecteur {0} : câble ou fond de panier', diagConnectorText: 'Plusieurs ports du connecteur {0} accumulent des erreurs. Rebranchez ou remplacez son câble, et vérifiez le fond de panier ou le boîtier qu\'il alimente.',
      diagCard: 'Erreurs sur plusieurs connecteurs', diagCardText: 'Des ports de connecteurs différents accumulent des erreurs : regardez la carte elle-même (chaleur, insertion dans le slot, firmware) avant les câbles.',
      diagNone: 'Aucune erreur de liaison', diagNoneText: 'Aucun port de cette carte n\'accumule d\'erreurs en ce moment.',
      watch24: 'Surveiller ce port pendant 24 h', watching: 'Surveillé jusqu\'à {0}', watchDone: 'Port surveillé pendant 24 h : alerte dès la première nouvelle erreur',
      phyChart: 'Mots invalides, port {0}, 7 jours', alertFrom: 'alerte dès {0} / h', noPhy: 'Cette carte ne montre pas ses ports au noyau (MegaRAID) : voir Grappes RAID.',
      sinceReset: 'Compteurs depuis le {0}',
      blink: 'Faire clignoter un disque', checkConsistency: 'Vérifier la cohérence', readOnlyBeta: 'Cette version ne fait que des voyants de localisation et la coupure d\'alarme : cette action viendra dans une version suivante',
      vdTitle: 'Disque virtuel {0} · {1}', tolerates: '{0} · tolère la panne de {1} disque(s)', toleratesNone: '{0} · sans redondance',
      usable: 'Capacité utile', disksW: 'Disques', strip: 'Taille de bande', writeP: 'Écriture', readP: 'Lecture', seenAs: 'Vu par DSM comme',
      vd_optimal: 'Optimal', vd_degraded: 'Dégradé', vd_partially_degraded: 'Partiellement dégradé', vd_offline: 'Hors ligne', vd_recovery: 'En reprise', vd_other: 'Inconnu',
      colSlot: 'Emplacement', colModel: 'Modèle', colTemp: 'Temp.', colMedia: 'Err. support', colOther: 'Autres err.', colSmart: 'Alerte SMART', yes: 'Oui', no: 'Non',
      pd_online: 'En ligne', pd_rebuild: 'Reconstruction', pd_failed: 'En échec', pd_unconfigured: 'Non configuré', pd_hotspare: 'Secours', pd_jbod: 'JBOD', pd_offline: 'Hors ligne', pd_other: 'Inconnu',
      cacheProt: 'Protection du cache', ready: 'Prêt', cvCharge: 'charge du supercondensateur CacheVault', bbuCharge: 'charge de la batterie', nextTest: 'Prochain test', temperature: 'Température',
      bgTasks: 'Tâches de fond', patrolRead: 'Lecture de contrôle', priority: 'priorité {0} %', lastCc: 'Dernière cohérence', noErrors: 'aucune erreur',
      rebuild: 'Reconstruction', none: 'Aucune', rebuilding: 'Disque {0}', ifCacheFails: 'Si la protection du cache tombe', ifCacheText: 'Sans CacheVault, une coupure de courant peut faire perdre les écritures en attente.',
      autoAction: 'Action automatique', toWT: 'Passer en Write Through', keepWB: 'Garder Write Back et m\'alerter', noRaid: 'Aucune carte MegaRAID sur ce NAS.',
      noRaidData: 'Les données RAID viennent de storcli : pas encore disponibles.', notRunning: 'À l\'arrêt', nextAt: 'prochaine {0}',
      activeN: '{0} actives', alertSettings: 'Régler les alertes', ack: 'Acquitter', acked: 'Acquittée', since: 'Depuis le {0}', on: 'Le {0}', resolvedTitle: 'Alertes résolues',
      exportCsv: 'Exporter en CSV', colStart: 'Début', colSev: 'Gravité', colCard: 'Carte', colProblem: 'Problème', colDuration: 'Durée',
      sev_crit: 'Critique', sev_warn: 'Avertissement', sev_info: 'Information', noActive: 'Aucune alerte active.', noResolved: 'Aucune alerte résolue pour l\'instant.',
      alertNote: 'Une alerte acquittée reste affichée, mais n\'envoie plus de notification tant qu\'elle ne s\'aggrave pas. Vous êtes aussi prévenu quand tout revient à la normale.',
      a_link_errors: 'Port {phy} : liaison instable', a_link_errors_t: '{rate} mots invalides par heure sur la {card}, pour un seuil de {threshold}. Le câble du connecteur {connector} est la cause la plus probable.',
      a_sync_errors: 'Port {phy} : pertes de synchro', a_sync_errors_t: '{rate} pertes de synchro ou resets de liaison en une heure sur la {card}, pour un seuil de {threshold}.',
      a_ctl_reset: 'Réinitialisation du contrôleur {card}', a_ctl_reset_t: 'Le contrôleur s\'est réinitialisé ; ses disques ont été injoignables pendant la réinitialisation.', a_ctl_reset_sata: ' Le firmware installé connaît ce défaut avec les disques SATA.',
      a_temperature_crit: 'Surchauffe : {card} à {temp} °C', a_temperature_warn: 'Température élevée : {card} à {temp} °C',
      a_temperature_t: 'Au-dessus du seuil {which} de {limit} °C. Vérifiez le ventilateur et le passage d\'air autour de la carte.', critW: 'critique', warnW: 'd\'avertissement',
      a_card_missing: '{card} absente ou muette', a_card_missing_t: 'La carte n\'apparaît plus dans le système depuis 3 lectures de suite.',
      a_vd_degraded: 'Grappe {type} {state}', a_vd_degraded_t: 'Le disque virtuel {vd} de la {card} est {state}.', a_vd_pd: ' Le disque {pd} est en cause.',
      a_pd_failed: 'Disque {slot} en échec', a_pd_failed_t: 'État {state} sur la {card}.', a_pd_smart: ' Le disque lève une alerte SMART.',
      a_pcie_reduced: 'Lien PCIe réduit', a_pcie_reduced_t: 'La {card} fonctionne en PCIe {gen}.0 ×{width} au lieu de {maxGen}.0 ×{maxWidth}. Vérifiez le slot et réinsérez la carte.',
      a_cache_protection: 'Protection du cache non prête', a_cache_protection_t: 'CacheVault ou batterie : {state}. Sans elle, une coupure de courant peut faire perdre les écritures en attente.',
      a_mem_errors: 'Erreurs de mémoire de la carte', a_mem_errors_t: '{correctable} erreurs corrigées et {uncorrectable} non corrigées dans la mémoire de la carte.',
      p_temperature: 'Température élevée : {temp} °C', p_cache_learn: 'Cache en Write Through pendant le test du CacheVault', p_pcie_reduced: 'Lien PCIe réduit à ×{width}',
      p_vd_degraded: 'Grappe {type} dégradée, disque {pd}', p_pd_failed: 'Disque {slot} en échec',
      lastSearch: 'Dernière recherche {0}', never: 'jamais', search: 'Rechercher', searchDone: 'Index vérifié', searchFail: 'Index injoignable : l\'index fourni avec le paquet est utilisé',
      installed: 'Installée', latestKnown: 'Dernière connue', broadcom: 'Site de Broadcom', newerFound: 'Version plus récente détectée', upToDate: 'À jour', unknownModel: 'Modèle absent de l\'index',
      oemCard: 'Carte OEM', whyMatters: 'Pourquoi cette version compte', concerned: ' Vous êtes concerné : {0} disque(s) SATA sont reliés à cette carte', concernedReset: ', et une réinitialisation a eu lieu le {0}.',
      reliability: 'Fiabilité de la détection', confirmed: 'Version confirmée pour ce modèle', unconfirmed: 'Version pas encore confirmée pour ce modèle', frozenBranch: 'Dernière de la branche {0}, qui n\'évolue plus',
      broadcomCard: 'Carte d\'origine Broadcom', vendorSite: 'Site de {0}', vendorLine: 'Comparée à la gamme de firmware de {0}', oemText: 'Les cartes Dell, HPE ou Lenovo suivent leur propre firmware', oemCardIs: 'Carte OEM : comparez avec le firmware de son fabricant',
      colComponent: 'Composant', colInstalled: 'Installée', colLatest: 'Dernière connue', fwComp: '{0} · firmware', biosComp: '{0} · BIOS',
      searchTitle: 'Recherche de nouvelles versions', weekly: 'Rechercher chaque semaine', notifyDsm: 'M\'avertir par une notification DSM', detectOnly: 'Détection seule',
      detectOnlyText: 'L\'application compare les versions et n\'écrit jamais dans la carte. Pour installer un firmware, suivez la procédure du fabricant de la carte. Les versions pas encore confirmées sont affichées ici mais jamais notifiées.',
      noFwCard: 'Rien à comparer pour l\'instant.',
      tabRules: 'Règles d\'alerte', tabSources: 'Sources et licences', chipTemp: 'Température de la puce', warning: 'Avertissement', critical: 'Critique', endBelow: 'Fin d\'alerte sous {0} °C',
      tempNote: 'La fin d\'alerte est fixée {0} °C sous le seuil, pour éviter les notifications en rafale. Sans capteur, la carte affiche « Non mesurée », jamais « Normal ».',
      notifyBy: 'M\'avertir par', nDesktop: 'Notification sur le bureau DSM', nEmail: 'E-mail, avec le compte réglé dans DSM', nMobile: 'Notification sur le téléphone, avec DS finder',
      nNote: 'L\'e-mail et le téléphone suivent les réglages de notification de DSM (Panneau de configuration › Notification).', critHeat: 'En surchauffe critique', repeat30: 'Répéter la notification toutes les 30 min',
      shutdown10: 'Éteindre proprement le NAS après 10 min', watched: 'Problèmes surveillés', colIssue: 'Problème', colTrigger: 'Déclenchement',
      i_card_missing: 'Carte absente ou muette', t_card_missing: '3 lectures ratées de suite', i_vd_degraded: 'Grappe dégradée ou hors ligne', t_vd_degraded: 'Dès le changement d\'état',
      i_pd_failed: 'Disque en échec ou alerte SMART', t_pd_failed: 'Dès la détection', i_ctl_reset: 'Réinitialisation du contrôleur', t_ctl_reset: 'Chaque occurrence',
      i_link_errors: 'Mots invalides, disparité', t_link_errors: '{0} par heure · critique à {1}', i_sync_errors: 'Pertes de synchro, resets', t_sync_errors: 'Dès {0} · critique à {1} par heure',
      i_pcie_reduced: 'Lien PCIe réduit', t_pcie_reduced: 'Vitesse ou largeur sous le maximum', i_cache_protection: 'Protection du cache absente', t_cache_protection: 'CacheVault ou batterie non prêt',
      i_mem_errors: 'Erreurs de mémoire de la carte', t_mem_errors: 'Dès 1 erreur', i_temperature: 'Température de la puce', t_temperature: 'Seuils à gauche',
      sendTest: 'Envoyer un test', testSent: 'Notification de test envoyée', save: 'Enregistrer', saved: 'Réglages enregistrés', saveFailed: 'Impossible d\'enregistrer les réglages',
      whereFrom: 'D\'où viennent les mesures', colMeasure: 'Mesure', colSource: 'Source', colCards: 'Cartes', colFreq: 'Fréquence',
      ev_pcie_errors: '{card} : erreur PCIe non corrigée', ev_pcie_corrected: '{card} : {rate} erreurs PCIe corrigées en 1 h', ev_ctl_event: '{card} : {desc}',
      ev_foreign_config: '{card} : {count} disque(s) d\'une configuration étrangère', ev_spare_used: '{card} : disque de secours utilisé ({spares} restant)', ev_ctl_status: '{card} : contrôleur {status}',
      r_pcie_errors: 'erreurs PCIe', r_pcie_corrected: 'erreurs PCIe corrigées', r_ctl_event: 'événement du contrôleur', r_foreign_config: 'disques étrangers', r_spare_used: 'disque de secours', r_ctl_status: 'état du contrôleur',
      a_pcie_errors: 'Erreur PCIe non corrigée', a_pcie_errors_t: 'La carte {card} a perdu des données sur son lien PCIe ({nonfatal} non fatale(s), {fatal} fatale(s)). Remettez la carte en place, vérifiez la nappe (riser) et le slot ; le pilote a pu réinitialiser la carte.',
      a_pcie_corrected: 'Erreurs PCIe corrigées fréquentes', a_pcie_corrected_t: '{rate} erreurs corrigées par le lien PCIe de la carte {card} en une heure (seuil {threshold}). Rien n\'est encore perdu : un slot, une nappe ou une mise en place limite en est la cause habituelle.',
      a_ctl_event: 'Événement critique du contrôleur', a_ctl_event_t: 'Journal de la carte {card} : {desc}',
      a_foreign_config: 'Configuration étrangère', a_foreign_config_t: '{count} disque(s) de la carte {card} portent une grappe créée sur un autre contrôleur et non importée. Importez-la ou effacez-la avec l\'outil du constructeur : Storage Adapter n\'écrit jamais sur la carte.',
      a_spare_used: 'Disque de secours utilisé', a_spare_used_t: 'La carte {card} n\'a plus que {spares} disque(s) de secours au lieu de {was} : l\'un a remplacé un disque en panne. Ajoutez-en un ; acquittez si vous en gardez moins volontairement.',
      a_ctl_status: 'Le contrôleur demande votre attention', a_ctl_status_t: 'La carte {card} indique « {status} » sans disque ni grappe en échec : consultez son journal d\'événements.',
      i_pcie_errors: 'Erreur PCIe non corrigée', t_pcie_errors: 'Chaque occurrence', i_pcie_corrected: 'Erreurs PCIe corrigées', t_pcie_corrected: 'Dès 10 par heure',
      i_ctl_event: 'Événement critique du journal du contrôleur', t_ctl_event: 'Critique ou fatal, non couvert ci-dessus', i_foreign_config: 'Configuration étrangère', t_foreign_config: 'Dès la détection',
      i_spare_used: 'Disque de secours utilisé', t_spare_used: 'Moins de disques de secours qu\'avant', i_ctl_status: 'Contrôleur à surveiller', t_ctl_status: 'Non expliqué par une autre alerte',
      aerNone: 'aucune erreur PCIe', aerCor: '{0} erreurs corrigées / h', aerUnc: 'erreurs non corrigées', aerBoot: 'erreurs mémorisées depuis le démarrage', foreignW: 'Étranger',
      m_aer: 'Erreurs PCIe (AER)', m_ctlLog: 'Journal du contrôleur', m_vendor: 'Cartes des autres constructeurs', c_vendor: 'HPE, Microchip, Areca', aerSrc: 'aer_dev_* · espace de configuration · journal du noyau',
      m_ports: 'État et erreurs des ports', m_pcie: 'Lien PCIe', m_temp: 'Température', m_raid: 'Grappes, disques, cache', m_sas2: 'Température et ports', m_events: 'Événements et réinitialisations',
      c_hba: 'HBA SAS2 à SAS3.5', c_all: 'Toutes', c_sas3: 'SAS3 et SAS3.5', c_mr: 'MegaRAID', c_sas2: 'HBA SAS2', kernelLog: 'journal du noyau',
      f_temp: '{0} min, {1} min en alerte', f_raid: '{0} h et à chaque événement', f_cont: 'En continu', f_later: 'pas dans cette version',
      openSource: 'Projets open source utilisés', colProject: 'Projet', colContrib: 'Apport', colLicence: 'Licence',
      os_hba: 'Index des firmwares connus, règles de santé, point de départ des compteurs', os_mrd: 'Lecture JSON de storcli, marge de fin d\'alerte, journal d\'événements', os_smart: 'Modèle de notifications et retour à la normale',
      os_sasutils: 'Lecture des compteurs SAS dans le noyau', os_node: 'Liste des mesures MegaRAID utiles', os_lsi: 'Seuils de température de référence, sans reprise de code',
      os_xz: 'Décompression de l\'archive storcli de Broadcom', os_spksrc: 'Chaîne de construction du paquet DSM',
      storcliFound: 'storcli détecté', storcliMissing: 'storcli non installé', storcliText: 'Outil propriétaire de Broadcom, à installer vous-même : l\'application ne le fournit pas.',
      change: 'Changer…', installStorcli: 'Installer storcli…', removeStorcli: 'Désinstaller', removeConfirm: 'Retirer le storcli installé par Storage Adapter ?', removed: 'storcli retiré',
      installedByApp: 'Installé par Storage Adapter le {0}, licence acceptée par {1}.', untrusted: 'non utilisé : {0}',
      helperTitle: 'Accès root (assistant)', helperOn: 'Activé : les outils des constructeurs passent par l\'assistant root (pid {0}).', helperOff: 'Non activé. Les températures, les grappes RAID, les erreurs PCIe sur les noyaux de DSM 7.1 et l\'installation des outils des constructeurs en ont besoin.',
      helperHow: 'Une seule fois, en administrateur, créez cette tâche du Planificateur de tâches de DSM :', taskSteps: ['Panneau de configuration › Planificateur de tâches › Créer › Tâche déclenchée › Script défini par l\'utilisateur.', 'Général : utilisateur root, événement Démarrage.', 'Paramètres de tâche › Exécuter la commande : collez la ligne ci-dessous (bouton Copier), puis OK.', 'Sélectionnez la tâche et cliquez sur Exécuter. Elle se relance ensuite seule à chaque démarrage.'], taskResult: 'Planificateur de tâches › la tâche › Action › Afficher le résultat indique OK, ou ce qui a échoué. La ligne ne lance le programme que s\'il correspond à l\'empreinte installée par DSM avec le paquet.',
      helperWhat: 'L\'assistant est un petit service root qui ne lance que des lectures avec les outils des constructeurs, lit le journal du noyau et l\'espace de configuration PCIe des cartes, et installe un outil quand vous le demandez. systemd ne le lance que si son programme correspond à l\'empreinte installée avec le paquet. Pour revenir en arrière : supprimez la tâche du Planificateur, puis, en root, systemctl disable --now {0}.',
      copy: 'Copier', copied: 'Copié', diagTitle: 'Diagnostic (bêta)', diagText: 'Le fichier contient les journaux, les données brutes du noyau et de storcli, les réglages et les alertes. Les numéros de série sont masqués. Joignez-le à tout signalement de problème.',
      debugLog: 'Journal de débogage détaillé', chooseStorcli: 'storcli à utiliser', automatic: 'automatique',
      instTitle: 'Installer storcli (Broadcom)', instText1: 'storcli est un outil propriétaire de Broadcom. Storage Adapter ne le fournit pas : il le télécharge pour vous depuis le site de Broadcom, vérifie l\'empreinte SHA-256 de l\'archive avec celle que l\'application connaît, et installe storcli64 dans /opt/MegaRAID/storcli avec la notice de licence de Broadcom.',
      instText2: 'Vous l\'installez sous votre propre responsabilité, aux conditions de la licence de Broadcom. Storage Adapter ne s\'en sert que pour lire (show … J) ; il ne modifie jamais une carte.',
      recommended: 'conseillé pour vos cartes', instAccept: 'J\'accepte les conditions de la licence de Broadcom et j\'installe storcli sous ma propre responsabilité.', licenceLink: 'Page de téléchargement et licence de Broadcom',
      install: 'Installer', cancel: 'Annuler', close: 'Fermer', inst_starting: 'Démarrage…', inst_downloading: 'Téléchargement depuis {1}… {0}', inst_verifying: 'Vérification de l\'empreinte SHA-256…',
      inst_extracting: 'Décompression…', inst_done: '{2} {0} installé : {1}', inst_error: 'Échec de l\'installation : {0}', needHelper: 'Activez d\'abord l\'accès root (Réglages › Accès root).',
      err_download_failed: 'échec du téléchargement ({0}) ; vérifiez l\'accès à Internet du NAS', err_checksum_mismatch: 'l\'archive ne correspond pas à l\'empreinte attendue : rien n\'a été installé',
      err_extract_failed: 'impossible de décompresser l\'archive ({0})', err_no_curl: 'curl introuvable sur le NAS', err_write_failed: 'impossible d\'écrire le programme ({0})', err_unknown_package: 'paquet inconnu',
      pkg_p39: 'StorCLI P39 · {0} · {1} Mo', pkg_p28: 'StorCLI P28 · {0} · {1} Mo',
      pkgn_p39: 'Version actuelle : MegaRAID 93xx à 96xx, HBA 94xx à 96xx.', pkgn_p28: 'Version plus ancienne, qui gère encore les HBA SAS3 comme les 9300 et 9305 (retirés des versions suivantes).',
      'pkgn_perc7.2313': 'Dell PERC H330, H730, H740, H830, H840 et suivantes (A14).', 'pkgn_ssacli6.60': 'Contrôleurs HPE Smart Array séries P et E, SR Gen10 et Gen11.',
      'pkgn_arcconf5.09': 'SmartRAID et SmartHBA 3100/3200, HBA 1100/1200 (pilote smartpqi).', 'pkgn_arcconf3.07': 'Version plus ancienne pour Adaptec séries 6, 7, 8 et HBA 1000 (pilote aacraid).',
      toolsForCards: 'Outil de chaque carte', toolInstalled: 'installé', toolToInstall: 'à installer', installForCards: 'Installer les outils de mes cartes…',
      installForCardsText: 'Choisis d\'après les modèles détectés : {0}. La licence de chaque éditeur s\'affiche avant d\'installer son outil.', nextTool: 'Suivant : {0}',
      toolFound: '{0} détecté', toolMissing: '{0} non installé', toolText: 'Outil propriétaire de {0}, pour {1}. L\'application ne le fournit pas.', toolFor: 'votre {0}',
      installTool: 'Installer {0}…', removeToolConfirm: 'Retirer le {0} installé par Storage Adapter ?', toolRemoved: '{0} retiré', noArchive: 'Aucune archive connue pour cet outil : installez-le vous-même dans {0} (propriété de root) ; il sera utilisé automatiquement.',
      percByStorcli: 'storcli lit aussi les cartes Dell PERC : l\'installer suffit.',
      noTool: '{0} n\'est pas installé', noToolText: 'Les températures et les grappes RAID de votre {1} viennent de {0}. Vous pouvez l\'installer depuis Réglages › Sources et licences, sous votre responsabilité.',
      noRaidDataTool: 'Les données RAID viennent de {0} : pas encore disponibles.',
      instTitleX: 'Installer {0} ({1})', instDownload: '{0} est un outil propriétaire de {1}. Storage Adapter ne le fournit pas : il le télécharge pour vous depuis le site de {1}, vérifie l\'empreinte SHA-256 de l\'archive avec celle que l\'application connaît, et l\'installe dans {2} avec sa licence.',
      instUpload: '{0} est un outil propriétaire de {1}, qui ne le remet qu\'une fois sa licence acceptée sur son site. Téléchargez {3} depuis la page de {1} ci-dessous, puis choisissez le fichier ici : le NAS vérifie son empreinte SHA-256 avec celle que l\'application connaît avant de l\'installer dans {2}.',
      instText2X: 'Vous l\'installez sous votre propre responsabilité, aux conditions de la licence de {0}. Storage Adapter ne s\'en sert que pour lire ; il ne modifie jamais une carte.',
      instAcceptX: 'J\'accepte les conditions de la licence de {0} et j\'installe {1} sous ma propre responsabilité.', licenceLinkX: 'Page de téléchargement et licence de {0}',
      chooseFile: 'Archive téléchargée depuis {0} ({1}) :', wrongName: 'Ce n\'est pas {0} : son empreinte ne correspondra pas.', useUpload: 'La télécharger plutôt dans mon navigateur',
      inst_uploading: 'Envoi de l\'archive au NAS… {0}', err_no_upload: 'aucune archive reçue', err_wrong_size: 'le fichier n\'a pas la taille attendue : est-ce la bonne archive ?',
      err_bad_source: 'cette archive ne s\'installe pas de cette façon', err_source_not_allowed: 'cette archive ne s\'installe pas de cette façon', err_upload_failed: 'échec de l\'envoi de l\'archive ({0})',
      bootTitle: 'L\'assistant root ne reviendra pas après un redémarrage', bootText: 'Il tourne, mais n\'est pas activé au démarrage : au prochain redémarrage, températures, grappes RAID et santé des disques seront vides. Créez une fois la tâche du Planificateur ci-dessous : elle active l\'assistant au démarrage et le relance à chaque démarrage.',
      tempChartR: 'Température des puces, {0}', tempChartLimitR: 'Températures, {0} · tirets : seuil critique', r24: '24 h', r7: '7 jours', r30: '30 jours', dAgo: '−{0} j',
      exportHistory: 'Exporter l\'historique…', expTemps: 'Températures des cartes (CSV)', expPorts: 'Erreurs des ports par heure (CSV)', expDisks: 'Températures des disques (CSV)',
      boardSub: '{0} contrôleurs sur une même carte · {1}', fwMismatch: 'Différent selon la puce', fwMismatchTip: 'Les puces de cette carte n\'ont pas le même firmware. Chaque puce se flashe séparément : mettez-les à la même version.', chipN: 'Puce {0}',
      // révision 7 : vue d'ensemble
      kAdapters: 'Cartes', kChips: '{0} puces contrôleur', kHba: '{0} HBA', kRaid: '{0} RAID', kDisks: 'Disques connectés', kOnPorts: 'sur {0} ports', kHottest: 'Puce la plus chaude',
      kFirmware: 'Firmware', kFwNew: 'mise(s) à jour disponible(s)', kFwUnknown: 'index pas encore vérifié',
      stPartial: 'Données partielles', partialTip: 'Température et santé ne sont pas encore lues : {0}.',
      tempNeedsHelper: 'Nécessite l\'assistant root', needTool: 'Nécessite {0}', notReported: 'Non fournie par la carte',
      warnAt: 'Alerte dès {0} °C', critAt: 'Critique dès {0} °C', range24: '24 h : {0}–{1} °C', range24None: '24 h : —', range24Tip: 'Relevé le plus bas et le plus haut des dernières 24 heures',
      portsLabel: 'Ports', lgLinked: 'lié', lgErrors: 'erreurs', lgFree: 'libre', portsErr: '{0} port(s) en erreur', portsNoErr: 'aucune erreur de liaison',
      fwAvail: '{0} disponible', biosAvail: 'BIOS {0} disponible',
      pcieBwT: '≈ {0} Go/s', pcieAtMax: 'maximum de la carte', pcieAtMaxBoth: 'maximum de la carte et du slot',
      pcieSlotLimit: 'limité par le slot : la carte peut faire {0} ×{1}', pcieBelow: 'en dessous de ce que carte et slot permettent ({0} ×{1})',
      pcieSlotAdvice: 'Le port de la carte mère donne moins de lignes ou une génération plus ancienne que ce que la carte supporte. Pour avoir toute la bande passante, mettez la carte dans un slot câblé avec plus de lignes (souvent le premier slot x16, près du processeur).',
      pcieBelowAdvice: 'Les deux côtés pourraient faire mieux : réinsérez la carte, vérifiez le riser ou la nappe éventuels, et laissez la vitesse PCIe sur Auto dans le BIOS.',
      wCard: 'Sur la carte', wFar: 'Côté disques', wLanes: '{0} voies', wBackplane: 'Fond de panier {0}', wBackplaneAny: 'Fond de panier avec gestion de baie', wBackplaneSub: 'Signalé par la carte (SES)',
      wFanout: 'Câble éclaté vers 4 disques', wFanoutSub: 'Supposé : aucun fond de panier signalé. Choisissez le bon ci-dessous',
      wBackplaneType: 'Fond de panier · {0}', wByYou: 'Choisi par vous', wAuto: 'Automatique', wChooseTip: 'Aucune carte ne signale ses câbles : choisissez ce sur quoi ce connecteur est branché',
      cableNames: { bp8087: 'Mini-SAS SFF-8087', bp8643: 'Mini-SAS HD SFF-8643', bp8654: 'SlimSAS SFF-8654', bp8611: 'OCuLink SFF-8611', fanout: 'Éclaté vers 4 disques SATA/SAS', jbod: 'Boîtier externe (JBOD)' }, wJbod: 'Boîtier externe (JBOD)', wJbodSub: 'Câble externe',
      pcieCardCap: 'La carte peut faire', pcieNegotiated: 'Lien actuel', pciePort: 'Le port de la carte mère peut faire', pcieSlot: 'Slot physique', pcieUnknown: 'inconnu',
      pcieNoBios: 'non décrit par le BIOS', pcieSlotSize: 'slot x{0}, câblé x{1}',
      slotLine: 'Slot {0}x{1}, câblé x{2}', portLine: 'Port du slot : {0} ×{1} · {2}', biosLabel: 'BIOS',
            dmLabel: 'Besoin des disques', dmHdd: '{0} HDD', dmSataSsd: '{0} SSD SATA', dmSasSsd: '{0} SSD SAS', dmNvme: '{0} NVMe', dmCap: 'lien {0}',
      ioLabel: 'Utilisé maintenant', ioSplit: 'lecture {0} · écriture {1}', ioPct: '{0} · {1} % du lien', ioVOk: 'Charge normale', ioVNear: 'Charge élevée', ioVOver: 'Lien saturé', unitMBs: 'Mo/s', unitGBs: 'Go/s', colIo: 'Utilisé',
      ioPeak24: 'Pic 24 h : {0} ({1})', ioPeak7: 'pic 7 jours : {0} ({1})', ioLiveOnly: 'Les pics apparaissent après quelques minutes', ioAvg30: 'Moyenne des 30 dernières secondes',
      ioEstMark: 'Besoin des disques estimé ci-dessus', ioTip: 'Mesuré à partir des compteurs de disques de DSM toutes les 2 secondes tant que cette page est ouverte : tout ce que lisent et écrivent les disques de cette carte. Les pics sont des moyennes sur 30 s gardées par le service, même page fermée. Derrière une carte RAID, DSM voit les grappes, pas chaque disque, et le trafic de reconstruction propre à la carte n\'apparaît pas.',
      dmVOk: 'Aucun risque de saturation', dmVNear: 'Saturation possible', dmVOver: 'Saturation probable',
      dmOk: 'Tous les disques ensemble demandent environ {0}, soit {2} % des {1} que porte le lien PCIe.',
      dmNear: 'Tous les disques ensemble peuvent demander environ {0}, soit {2} % des {1} que porte le lien PCIe : les vérifications et reconstructions peuvent ralentir un peu.',
      dmOver: 'Tous les disques ensemble peuvent demander environ {0}, plus que les {1} que porte le lien PCIe ({2} %) : vérifications, reconstructions et contrôles de parité seront freinés par le lien PCIe.',
      dmSlotHint: 'Dans un slot câblé comme la carte, le lien porterait {0}.',
      dmTip: 'Estimation du débit séquentiel de tous les disques lus en même temps (vérification, reconstruction), par type : environ 280 Mo/s par disque dur (limité par ses plateaux), 550 Mo/s par SSD SATA, 1,1 Go/s par SSD SAS, 3,5 Go/s par disque NVMe (limités par leur interface, et par le lien du disque quand la carte l\'indique), comparée au lien PCIe négocié après encodage.',
      kSlot: 'Slot', kWired: 'Câblé', kLink: 'Lien actuel', kCard: 'Carte max', kErrors: 'Erreurs PCIe', cardLanes: 'carte ×{0}', vMax: 'Pleine bande passante', vSlot: 'Limité par le slot', vLow: 'Sous la capacité',
      tabRoot: 'Accès root', rootOk: 'Actif, activé au démarrage', rootNoBoot: 'Actif, pas activé au démarrage', rootOff: 'Inactif',
      rootNeedsTitle: 'Ce qui en dépend', rootNeeds: ['Températures des cartes', 'Grappes RAID, protection du cache et tâches de maintenance', 'Santé des disques derrière les cartes RAID (SMART)', 'Erreurs PCIe sur les noyaux de DSM 7.1', 'Voyants de localisation et arrêt de l\'alarme', 'Installation des outils des constructeurs'],
      rootWithout: 'Sans lui, les ports, les erreurs de liaison, le lien PCIe et les événements du noyau fonctionnent quand même.', rootWhatTitle: 'Ce qu\'il fait',
      noTempData: 'Aucun relevé de température sur cette période', noTempWait: 'Les relevés arrivent toutes les quelques minutes.', allEvents: 'Tout afficher ({0})', fewerEvents: 'Afficher moins',
      locate: 'Localiser', locateStop: 'Arrêter', locating: 'Clignote jusqu\'à {0}', locateOn: 'Voyant de {0} allumé pour {1} min', locateOff: 'Voyant de {0} éteint',
      actionFailed: 'La carte a refusé la commande ({0})', colLocate: 'Voyant',
      silence: 'Couper l\'alarme', silenceConfirm: 'Couper le buzzer de la {0} ? Le problème qui l\'a déclenché reste.', silenced: 'Alarme coupée',
      colHealth: 'Santé', colHours: 'Heures', hDefects: '{0} réalloués', hPending: '{0} en attente', hOk: 'OK', hFail: 'Défaillant',
      smartNote: 'Santé et heures : données SMART lues à travers la carte avec le smartctl de DSM, toutes les heures avec les grappes.',
      enclTitle: 'Boîtier {0}', enclSub: '{0} · {1} baies occupées sur {2}', fansW: 'Ventilateurs', psusW: 'Alimentations', sensorsW: 'Température', baysW: 'Baies du fond de panier',
      bayEmpty: 'vide', noSensors: 'Aucun capteur de ventilateur, d\'alimentation ou de température : fond de panier SGPIO, ou aucun.', sesBays: 'Baies signalées par le noyau (pilote ses)',
      maint: 'Maintenance', modeOff: 'désactivée', nextShort: 'prochaine {0}', runsN: '{0} passages', learnCycle: 'Cycle d\'apprentissage de la batterie', ccShort: 'Vérification de cohérence',
      maintOff: 'Ni lecture de contrôle ni vérification de cohérence planifiée : un secteur défectueux sur des données peu lues n\'apparaît qu\'à la reconstruction, trop tard. Activez-en une avec l\'outil du fabricant.',
      diskTemps: 'Disques derrière les cartes RAID',
      a_pd_health: 'Le disque {slot} s\'use', a_pd_health_t: '{model} en baie {slot} de la {card} : {realloc} secteurs réalloués (référence {reallocWas}), {pending} en attente de réallocation, {media} erreurs de support (référence {mediaWas}). Prévoyez son remplacement ; acquitter fait des valeurs actuelles la référence.',
      a_pd_health_crit: ' Le disque annonce lui-même sa panne : remplacez-le maintenant.',
      a_pd_temp: 'Disque {slot} trop chaud', a_pd_temp_t: '{model} en baie {slot} de la {card} est à {temp} °C (alerte {warn} °C, critique {crit} °C). Vérifiez les ventilateurs et la circulation d\'air du boîtier.',
      a_enclosure: 'Problème de boîtier', a_enclosure_t: 'Sur la {card} : {what}.',
      i_pd_health: 'Usure d\'un disque (SMART)', t_pd_health: 'Secteurs réalloués ou en attente, erreurs de support', i_pd_temp: 'Température des disques', t_pd_temp: 'Dès {0} °C, critique {1} °C',
      i_enclosure: 'Boîtier : ventilateur, alimentation, baie', t_enclosure: 'Dès le signalement',
      ev_locate_on: '{card} : voyant de {slot} allumé ({user})', ev_locate_off: '{card} : voyant de {slot} éteint ({user})', ev_silence: '{card} : alarme coupée ({user})',
      ev_pd_health: '{card} : le disque {slot} s\'use', ev_pd_temp: '{card} : disque {slot} à {temp} °C', ev_enclosure: '{card} : {what}',
      r_pd_health: 'usure du disque', r_pd_temp: 'température du disque', r_enclosure: 'boîtier',
      m_smart: 'Santé des disques derrière les cartes RAID', c_smart: 'MegaRAID, PERC, HPE Smart Array', m_encl: 'Fonds de panier et baies de disques', c_encl: 'Toutes (avec SES)',
      writesNote: 'Storage Adapter n\'écrit rien dans une carte, sauf un voyant de localisation ou la coupure d\'une alarme à votre demande.',
    }
  };

  function dsmLang() {
    var l = 'enu';
    try { l = (SYNO.SDS.Session && SYNO.SDS.Session.lang) || l; } catch (e) { /* harness */ }
    return T[l] ? l : (String(l).indexOf('fr') === 0 ? 'fre' : 'enu');
  }
  function f(s) {
    var a = arguments;
    return String(s).replace(/\{(\d)\}/g, function (m, i) { return a[+i + 1] === undefined || a[+i + 1] === null ? '' : a[+i + 1]; });
  }
  // named placeholders: {phy}, {card}…
  function fn(s, p) {
    return String(s).replace(/\{([a-zA-Z]+)\}/g, function (m, k) { return p[k] === undefined || p[k] === null ? '' : p[k]; });
  }

  // ---------------------------------------------------------------- API
  var clientErrors = [];
  function noteError(msg) {
    msg = String(msg).slice(0, 1500);
    if (clientErrors.length >= 30) return;
    clientErrors.push(new Date().toISOString() + ' ' + msg);
    try { api('POST', 'm=clientlog', { message: msg }); } catch (e) { /* nothing more to do */ }
  }
  window.addEventListener('error', function (ev) {
    if (ev && ev.filename && String(ev.filename).indexOf('storageadapter') !== -1) noteError(ev.message + ' at ' + ev.filename + ':' + ev.lineno);
  });
  function headers() {
    var h = { 'X-Requested-With': 'XMLHttpRequest' };
    try { if (SYNO.SDS.Session.SynoToken) h['X-SYNO-TOKEN'] = SYNO.SDS.Session.SynoToken; } catch (e) { /* harness */ }
    return h;
  }
  function api(method, query, body) {
    var h = headers();
    var opt = { method: method, credentials: 'same-origin', headers: h, cache: 'no-store' };
    if (body !== undefined) { h['Content-Type'] = 'application/json'; opt.body = JSON.stringify(body); }
    return fetch(BASE + 'api.cgi?' + query, opt).then(function (r) {
      return r.json().then(function (j) { j.httpStatus = r.status; return j; }, function () { return { ok: false, error: 'http_' + r.status, httpStatus: r.status }; });
    }, function (e) { return { ok: false, error: String(e) }; });
  }

  var ICONS = {
    overview: '<rect x="4" y="4" width="6.5" height="6.5" rx="1"/><rect x="13.5" y="4" width="6.5" height="6.5" rx="1"/><rect x="4" y="13.5" width="6.5" height="6.5" rx="1"/><rect x="13.5" y="13.5" width="6.5" height="6.5" rx="1"/>',
    ports: '<path d="M9 3v5M15 3v5"/><path d="M6 8h12v3a6 6 0 0 1-12 0z"/><path d="M12 17v4"/>',
    raid: '<ellipse cx="12" cy="6" rx="7" ry="2.5"/><path d="M5 6v6c0 1.4 3.1 2.5 7 2.5s7-1.1 7-2.5V6"/><path d="M5 12v6c0 1.4 3.1 2.5 7 2.5s7-1.1 7-2.5v-6"/>',
    alerts: '<path d="M18 16v-5a6 6 0 0 0-12 0v5l-2 2h16z"/><path d="M10 21h4"/>',
    firmware: '<rect x="7" y="7" width="10" height="10" rx="1.5"/><path d="M10 3v4M14 3v4M10 17v4M14 17v4M3 10h4M3 14h4M17 10h4M17 14h4"/>',
    settings: '<path d="M4 7h10M18 7h2M4 12h4M12 12h8M4 17h12M20 17h0"/><circle cx="16" cy="7" r="2"/><circle cx="10" cy="12" r="2"/><circle cx="18" cy="17" r="2"/>',
    warn: '<path d="M12 3.5L2.5 20h19z"/><path d="M12 10v4.5M12 17.2v.3"/>',
    ok: '<circle cx="12" cy="12" r="9"/><path d="M8 12.5l2.7 2.7L16 9.8"/>',
    info: '<circle cx="12" cy="12" r="9"/><path d="M12 11v5.5M12 7.7v.3"/>',
    check: '<path d="M5 12.5l4.5 4.5L19 7.5"/>',
    arrow: '<path d="M4 12h16M14 6l6 6-6 6"/>',
    // topic icons on the card tiles
    bios: '<rect x="7" y="4.5" width="10" height="15" rx="1.5"/><path d="M4 8h3M4 11h3M4 14h3M4 17h3M17 8h3M17 11h3M17 14h3M17 17h3"/><circle cx="10" cy="7.8" r=".9"/>',
    hdd: '<rect x="4.5" y="2.5" width="15" height="19" rx="2"/><circle cx="12" cy="10" r="4.6"/><circle cx="12" cy="10" r="1"/><path d="M12.8 11l3.4 4.4"/><path d="M7.5 18.5h4.5"/><circle cx="16.5" cy="18.5" r=".6"/>',
    driver: '<rect x="3" y="4.5" width="18" height="15" rx="2"/><path d="M3 8.5h18"/><path d="M9.5 12l-2.2 2.2 2.2 2.2M14.5 12l2.2 2.2-2.2 2.2"/>',
    cache: '<rect x="3" y="7" width="16" height="10" rx="2"/><path d="M21 10.5v3"/><path d="M6.5 10v4M9.5 10v4M12.5 10v4"/>',
    pcie: '<path d="M2.5 14.5h19"/><path d="M4 14.5V7h16v7.5"/><path d="M6 14.5v3.5M8.5 14.5v3.5M11 14.5v3.5M13.5 14.5v3.5M16 14.5v3.5M18.5 14.5v3.5"/><rect x="7" y="9" width="5" height="3" rx=".6"/>',
    ext: '<path d="M14 4h6v6M20 4l-9 9"/><path d="M18 14v5a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1h5"/>'
  };
  // illustrations of each topic on the card tiles, drawn like the controller chip (48 × 48)
  var ART = (function () {
    var D = '#2a3846', M = '#c9d2db', E = '#8a98a8', i, legs = '', fingers = '', drives = '';
    for (i = 0; i < 4; i++) legs += '<rect x="5" y="' + (12 + i * 7) + '" width="8" height="3.2" rx="1" fill="#b9c3cd"/><rect x="35" y="' + (12 + i * 7) + '" width="8" height="3.2" rx="1" fill="#b9c3cd"/>';
    for (i = 0; i < 11; i++) if (i !== 3) fingers += '<rect x="' + (7 + i * 3.3) + '" y="31" width="2.2" height="8" rx=".5" fill="#e2b33c"/>';
    for (i = 0; i < 3; i++) drives += '<rect x="6" y="' + (6 + i * 12.5) + '" width="36" height="10" rx="2.2" fill="' + D + '"/><rect x="10" y="' + (9.5 + i * 12.5) + '" width="17" height="3" rx="1.5" fill="#4a5f75"/><circle cx="36" cy="' + (11 + i * 12.5) + '" r="1.9" fill="#2fbf63"/>';
    return {
      bios: legs + '<rect x="11" y="8" width="26" height="32" rx="3.5" fill="' + D + '"/><circle cx="16.5" cy="13.5" r="1.9" fill="#6f8296"/>' +
        '<text x="24" y="28" font-size="8.5" font-weight="700" fill="#fff" text-anchor="middle" font-family="Menlo, Consolas, monospace">BIOS</text>',
      hdd: '<rect x="8.5" y="3.5" width="31" height="41" rx="3.5" fill="#dfe5eb" stroke="' + E + '" stroke-width="1.2"/>' +
        '<circle cx="24" cy="19" r="12.5" fill="#9fb0c2" stroke="#7d8da0"/><circle cx="24" cy="19" r="8.5" fill="#b9c7d5"/><circle cx="24" cy="19" r="2.8" fill="#5f6f81"/>' +
        '<path d="M34.5 38.5L26.5 22.5" stroke="' + D + '" stroke-width="2.8" stroke-linecap="round"/><circle cx="34.5" cy="38.5" r="2.9" fill="' + D + '"/>' +
        '<circle cx="12" cy="7" r="1" fill="' + E + '"/><circle cx="36" cy="7" r="1" fill="' + E + '"/><circle cx="12" cy="41" r="1" fill="' + E + '"/>',
      raid: drives,
      driver: '<rect x="4" y="7" width="40" height="34" rx="3.5" fill="' + D + '"/><path d="M4 14h40V10.5A3.5 3.5 0 0 0 40.5 7h-33A3.5 3.5 0 0 0 4 10.5z" fill="#3d5168"/>' +
        '<circle cx="9" cy="10.5" r="1.4" fill="#f0a040"/><circle cx="13.5" cy="10.5" r="1.4" fill="#2fbf63"/>' +
        '<path d="M19 21l-6 6 6 6M29 21l6 6-6 6" fill="none" stroke="#7fd3a0" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round"/>',
      cache: '<rect x="3" y="12" width="37" height="24" rx="3.5" fill="' + D + '"/><rect x="40" y="18.5" width="4.5" height="11" rx="1.6" fill="' + D + '"/>' +
        '<rect x="7" y="16" width="8.5" height="16" rx="1.4" fill="currentColor"/><rect x="17.5" y="16" width="8.5" height="16" rx="1.4" fill="currentColor"/><rect x="28" y="16" width="8.5" height="16" rx="1.4" fill="currentColor"/>',
      pcie: '<rect x="3" y="7" width="42" height="25" rx="2.5" fill="#2f6b4f"/><rect x="9" y="11" width="13" height="10" rx="1.6" fill="' + D + '"/>' +
        '<rect x="26" y="12" width="14" height="2.2" rx="1" fill="#8fd1ad" opacity=".7"/><rect x="26" y="17" width="10" height="2.2" rx="1" fill="#8fd1ad" opacity=".7"/>' + fingers,
      board: '<rect x="3" y="5" width="42" height="38" rx="3" fill="#2f6b4f"/><rect x="7" y="9" width="15" height="15" rx="1.5" fill="#b9c3cd"/><rect x="9.5" y="11.5" width="10" height="10" rx="1" fill="' + D + '"/>' +
        '<rect x="27" y="9" width="3" height="16" rx=".8" fill="' + D + '"/><rect x="32" y="9" width="3" height="16" rx=".8" fill="' + D + '"/><rect x="37" y="9" width="3" height="16" rx=".8" fill="' + D + '"/>' +
        '<rect x="7" y="29" width="34" height="4" rx="1" fill="' + D + '"/><rect x="7" y="36" width="22" height="4" rx="1" fill="' + D + '"/><circle cx="37" cy="38" r="2" fill="#e2b33c"/>',
      slot: '<rect x="2" y="27" width="44" height="15" rx="2" fill="#2f6b4f"/><rect x="3" y="15" width="42" height="13" rx="2" fill="' + D + '"/>' +
        '<rect x="5.5" y="19.5" width="5" height="4" rx=".6" fill="#4a5f75"/><rect x="13.5" y="19.5" width="29" height="4" rx=".6" fill="#4a5f75"/><rect x="11" y="15" width="1.6" height="13" fill="#2f6b4f"/>' +
        '<path d="M15 21.5h27" stroke="#e2b33c" stroke-width="1.2" stroke-dasharray="1.2 1.3"/><rect x="42" y="11" width="4" height="17" rx="1" fill="#8a98a8"/>',
      lanes: '<rect x="3" y="12" width="11" height="24" rx="2" fill="' + D + '"/><rect x="34" y="12" width="11" height="24" rx="2" fill="' + D + '"/>' +
        '<path d="M14 17h20M14 22h20M14 27h20M14 32h20" stroke="currentColor" stroke-width="2" stroke-linecap="round"/>' +
        '<circle cx="21" cy="17" r="1.7" fill="#fff"/><circle cx="28" cy="22" r="1.7" fill="#fff"/><circle cx="19" cy="27" r="1.7" fill="#fff"/><circle cx="26" cy="32" r="1.7" fill="#fff"/>',
      ports: '<rect x="5" y="9" width="38" height="25" rx="3.5" fill="' + M + '" stroke="' + E + '" stroke-width="1.2"/><rect x="9.5" y="14" width="29" height="15" rx="2" fill="' + D + '"/>' +
        '<rect x="13" y="19.5" width="22" height="4" rx="1" fill="#e2b33c"/><rect x="18" y="34" width="12" height="9" rx="2" fill="' + E + '"/>'
    };
  })();
  // manufacturer logos in images/vendors: the brand on the card (OEM subsystem vendor) first, else the tool's vendor
  var VENDOR_LOGOS = { broadcom: 'Broadcom', dell: 'Dell', hpe: 'Hewlett Packard Enterprise', microchip: 'Microchip', areca: 'Areca',
    lenovo: 'Lenovo', ibm: 'IBM', fujitsu: 'Fujitsu', infortrend: 'Infortrend', accusys: 'Accusys' };
  var OEM_LOGOS = { '1028': 'dell', '103c': 'hpe', '1590': 'hpe', '17aa': 'lenovo', '1014': 'ibm', '1734': 'fujitsu' };
  function vendorLogo(c) {
    var key = OEM_LOGOS[String(c.oem || '').toLowerCase()] || String(c.vendor || '').toLowerCase().split(' ')[0];
    if (key === 'adaptec') key = 'microchip';
    if (key === 'hewlett') key = 'hpe';
    return VENDOR_LOGOS[key] ? { src: BASE + 'images/vendors/' + key + '.png', name: VENDOR_LOGOS[key] } : null;
  }
  // the plug on the card, drawn from its SFF number, and what the cable feeds on the disk side
  function connArt(type) {
    var D = '#2a3846', S = '#c9d2db', E = '#8a98a8', n = (/SFF-(\d+)/.exec(type || '') || [])[1] || '',
      ext = n === '8644' || n === '8088', slim = n === '8654', old = n === '8087' || n === '8088',
      top = slim ? 13 : old ? 7 : 10, h = 40 - 2 * top, out = '';
    out += '<path d="M50 20H70" stroke="#3b4652" stroke-width="' + (slim ? 6 : 8) + '" stroke-linecap="round"/>';
    out += '<rect x="3" y="' + (top + 3) + '" width="17" height="' + (h - 6) + '" rx="1.5" fill="' + S + '" stroke="' + E + '"/>';
    out += '<rect x="5.5" y="' + (top + 6) + '" width="12" height="' + (h - 12) + '" rx="1" fill="' + D + '"/><path d="M7 20h9" stroke="#e2b33c" stroke-width="1.4" stroke-dasharray="1.2 1"/>';
    out += '<rect x="19" y="' + top + '" width="32" height="' + h + '" rx="3" fill="' + D + '"/>';
    out += ext ? '<rect x="40" y="' + (top + h - 1) + '" width="28" height="4" rx="2" fill="#2b6cb0"/>' : '<rect x="24" y="' + (top - 3) + '" width="' + (old ? 24 : 18) + '" height="3" rx="1" fill="' + E + '"/>';
    if (n) out += '<text x="35" y="23.5" font-size="' + (slim ? 7.5 : 9) + '" font-weight="700" fill="#fff" text-anchor="middle" font-family="Menlo, Consolas, monospace">' + n + '</text>';
    return '<svg class="sta-art" viewBox="0 0 72 40" aria-hidden="true">' + out + '</svg>';
  }
  function farArt(kind) {
    var D = '#2a3846', S = '#c9d2db', E = '#8a98a8', out = '', i, n = (/^bp(\d+)$/.exec(kind) || [])[1];
    if (kind === 'fanout') {
      out += '<path d="M2 20H18" stroke="#3b4652" stroke-width="7" stroke-linecap="round"/>';
      for (i = 0; i < 4; i++) {
        var y = 5 + i * 10;
        out += '<path d="M18 20C28 20 30 ' + y + ' 44 ' + y + '" fill="none" stroke="#c0392b" stroke-width="2.4"/>';
        out += '<rect x="44" y="' + (y - 3.5) + '" width="17" height="7" rx="1.2" fill="' + D + '"/><rect x="61" y="' + (y - 3.5) + '" width="4" height="4" rx=".6" fill="' + D + '"/>';
      }
    } else if (kind === 'jbod') {
      out += '<rect x="4" y="4" width="64" height="32" rx="3" fill="' + S + '" stroke="' + E + '"/>';
      for (i = 0; i < 8; i++) out += '<rect x="' + (8 + (i % 4) * 15) + '" y="' + (8 + Math.floor(i / 4) * 13) + '" width="13" height="11" rx="1.5" fill="' + D + '"/><circle cx="' + (17.5 + (i % 4) * 15) + '" cy="' + (16 + Math.floor(i / 4) * 13) + '" r="1.2" fill="#2fbf63"/>';
    } else {
      var x0 = n ? 26 : 14;
      out += '<rect x="' + (x0 - 6) + '" y="3" width="5" height="34" rx="1.2" fill="#2f6b4f"/>';
      if (n) out += '<rect x="0" y="12" width="21" height="16" rx="2.5" fill="' + D + '"/><text x="10.5" y="22.5" font-size="6.6" font-weight="700" fill="#fff" text-anchor="middle" font-family="Menlo, Consolas, monospace">' + n + '</text>';
      else out += '<rect x="9" y="15" width="8" height="10" rx="1" fill="' + D + '"/>';
      out += '<rect x="' + x0 + '" y="3" width="' + (70 - x0) + '" height="34" rx="2.5" fill="' + S + '" stroke="' + E + '"/>';
      for (i = 0; i < 4; i++) out += '<rect x="' + (x0 + 3) + '" y="' + (6 + i * 7.6) + '" width="' + (64 - x0) + '" height="6" rx="1.2" fill="' + D + '"/><rect x="' + (x0 + 6) + '" y="' + (8 + i * 7.6) + '" width="14" height="2" rx="1" fill="#4a5f75"/><circle cx="64" cy="' + (9 + i * 7.6) + '" r="1.3" fill="#2fbf63"/>';
    }
    return '<svg class="sta-art" viewBox="0 0 72 40" aria-hidden="true">' + out + '</svg>';
  }
  function art(name, cls) { return '<svg class="sta-art ' + (cls || '') + '" viewBox="0 0 48 48" aria-hidden="true">' + ART[name] + '</svg>'; }
  function ico(name, cls) { return '<svg class="sta-ico ' + (cls || '') + '" viewBox="0 0 24 24">' + ICONS[name] + '</svg>'; }

  // ---------------------------------------------------------------- formatting
  function shortName(n) { return String(n || '').replace(/^SAS /, '').replace(/^MegaRAID /, ''); }
  function pad(n) { return (n < 10 ? '0' : '') + n; }
  var MONTHS = { enu: ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'],
                 fre: ['janv.', 'févr.', 'mars', 'avr.', 'mai', 'juin', 'juil.', 'août', 'sept.', 'oct.', 'nov.', 'déc.'] };
  function dayText(t, lang, withYear) {
    var d = new Date(t * 1000), m = MONTHS[lang][d.getMonth()];
    var y = withYear ? ' ' + d.getFullYear() : '';
    return lang === 'fre' ? d.getDate() + ' ' + m + y : m + ' ' + d.getDate() + y;
  }
  function when(t, lang, tt) {
    if (!t) return '—';
    var d = new Date(t * 1000), now = new Date(), hm = pad(d.getHours()) + ':' + pad(d.getMinutes());
    var y = new Date(now.getTime() - 86400000);
    if (d.toDateString() === now.toDateString()) return tt.today + ' ' + hm;
    if (d.toDateString() === y.toDateString()) return tt.yesterday + ' ' + hm;
    return dayText(t, lang, d.getFullYear() !== now.getFullYear()) + ' ' + hm;
  }
  function whenLong(t, lang) {   // "11 déc. à 09:18" / "Dec 11 at 09:18"
    var d = new Date(t * 1000);
    return dayText(t, lang) + (lang === 'fre' ? ' à ' : ' at ') + pad(d.getHours()) + ':' + pad(d.getMinutes());
  }
  function dur(s, lang) {
    s = Math.max(0, Math.round(s / 60));
    if (s < 60) return s + ' min';
    var h = Math.floor(s / 60), m = s % 60;
    if (h < 48) return h + ' h' + (m ? ' ' + pad(m) : '');
    var d = Math.floor(h / 24);
    return d + (lang === 'fre' ? ' j ' : ' d ') + (h % 24) + ' h';
  }
  function num(n, lang) {
    if (n === null || n === undefined || n === '') return '—';
    return String(n).replace(/\B(?=(\d{3})+(?!\d))/g, lang === 'fre' ? ' ' : ',');
  }
  function tb(bytes, lang) {   // decimal terabytes, as disk vendors count
    if (!bytes) return '';
    var v = bytes / 1e12, s = v >= 10 ? Math.round(v) : Math.round(v * 10) / 10;
    return String(s).replace('.', lang === 'fre' ? ',' : '.') + (lang === 'fre' ? ' To' : ' TB');
  }
  function sizeText(s, lang) {   // storcli "6.544 TB" → "6,5 To"
    var m = /([\d.]+)\s*(TB|GB|MB)/.exec(s || '');
    if (!m) return s || '—';
    var v = parseFloat(m[1]), u = m[2];
    var r = v >= 10 ? Math.round(v) : Math.round(v * 10) / 10;
    var unit = lang === 'fre' ? { TB: 'To', GB: 'Go', MB: 'Mo' }[u] : u;
    return String(r).replace('.', lang === 'fre' ? ',' : '.') + ' ' + unit;
  }
  // a friendly name for common NAS disks, from the model string
  function diskName(d, lang) {
    if (!d) return '—';
    var m = (d.model || '').trim(), v = (d.vendor || '').trim(), size = tb(d.bytes, lang), fam = '';
    // "WDC WD80EFZZ-68B" (vendor ATA) or vendor "WDC" + model "WD6002FRYZ-01WD5B0" (behind mpt3sas)
    var full = ((v && v !== 'ATA' && m.indexOf(v) !== 0 ? v + ' ' : '') + m).replace(/^(WDC|HGST|SEAGATE|TOSHIBA|ATA)\s+/i, '');
    var rules = [[/^WD\d+EF(ZZ|ZX|AX|BX|PX)/, 'WD Red Plus'], [/^WD\d+EFRX/, 'WD Red'], [/^WD\d+EF(GX|FX)|^WD\d+FFBX/, 'WD Red Pro'],
      [/^WD\d+(FRYZ|FRYX|FYYZ|FYYG|VRYZ)/, 'WD Gold'], [/^WD\d+PURZ/, 'WD Purple'], [/^WD\d+(EZAZ|EZRZ|EZEX)/, 'WD Blue'],
      [/^WUS72|^WUH72|^HUH72|^HUS72|^HUS7|^HUH7/, 'Ultrastar'], [/^ST\d+VN/, 'Seagate IronWolf'], [/^ST\d+NE/, 'Seagate IronWolf Pro'],
      [/^ST\d+NM/, 'Seagate Exos'], [/^ST\d+MM/, 'Seagate Exos 10E'], [/^MG\d/, 'Toshiba MG'], [/^HAT|^HAS/, 'Synology']];
    for (var i = 0; i < rules.length; i++) if (rules[i][0].test(full)) { fam = rules[i][1]; break; }
    if (fam === 'Ultrastar') fam = (/^HGST/i.test(v) || /^HU/.test(full) ? 'HGST ' : 'WD ') + fam;
    if (fam) return fam + ' ' + size;
    return ((v && v !== 'ATA' ? v + ' ' : '') + m + (size ? ' · ' + size : '')).trim();
  }
  function genText(g) { return g ? g + '.0' : '?'; }
  // PCIe throughput per lane in GB/s, after line encoding (8b/10b up to Gen 2, 128b/130b from Gen 3)
  var LANE_GBS = [0, 0.25, 0.5, 0.985, 1.969, 3.938, 7.563];
  // pins of the chip drawing: 6 on top and bottom, 5 on each side
  var CHIP_PINS = (function () {
    var r = [], i;
    for (i = 0; i < 6; i++) { r.push([27 + i * 12.6, 4, 4, 8]); r.push([27 + i * 12.6, 84, 4, 8]); }
    for (i = 0; i < 5; i++) { r.push([10, 22 + i * 12.6, 8, 4]); r.push([102, 22 + i * 12.6, 8, 4]); }
    return r;
  })();
  function raidTolerance(type) {
    type = String(type || '').toUpperCase();
    if (/RAID6|RAID60/.test(type)) return 2;
    if (/RAID0$|RAID00/.test(type)) return 0;
    if (/RAID(1|5|10|50|1E)/.test(type)) return 1;
    return null;
  }
  function raidPretty(type) { return String(type || '').replace(/^RAID(\d+)/, 'RAID $1'); }

  // ---------------------------------------------------------------- template
  var TEMPLATE = [
    '<v-app-instance class-name="' + APP + '.Instance">',
    '<v-app-window ref="win" :width="1312" :height="790" :min-width="1000" :min-height="600" :resizable="true" syno-id="' + APP + '.Window">',
    '<div class="sta-app" ref="root">',
    // ---- sidebar
    ' <div class="sta-side">',
    '  <a v-for="n in nav" :key="n.id" class="sta-nav" :class="{on: view===n.id}" @click="go(n.id)"><span v-html="n.icon"></span><span class="grow">{{ t[n.id] }}</span>',
    '   <span v-if="n.count" class="sta-count" :class="n.cls">{{ n.count }}</span></a>',
    '  <div class="sta-foot"><div>{{ drivers }}</div><div>{{ fmt(t.linksEvery, settings.intervals.links) }}</div><div>{{ fmt(t.tempsEvery, Math.round(settings.intervals.temps/60)) }}</div>',
    '   <div v-if="beta" style="margin-top:6px"><a @click="diagnostic">{{ t.diag }}</a></div></div>',
    ' </div>',
    ' <div class="sta-main">',
    '  <div v-if="stale" class="sta-pad sta-pad-top"><div class="sta-card sta-banner warn"><span v-html="icon(\'warn\')"></span><div class="grow"><h2>{{ t.staleTitle }}</h2><div class="sta-muted">{{ fmt(t.staleText, uiBuild, stale) }}</div></div><button class="sta-btn" @click="hardReload">{{ t.staleBtn }}</button></div></div>',
    '  <div v-if="!loaded" class="sta-center">{{ authError ? t.sessionExpired : t.loading }}</div>',
    '  <div v-else-if="!serviceRunning" class="sta-pad"><div class="sta-card sta-banner crit"><span v-html="icon(\'warn\')"></span><div class="grow"><h2>{{ t.stoppedTitle }}</h2><div class="sta-muted">{{ t.stoppedText }}</div></div>',
    '   <button v-if="beta" class="sta-btn" @click="diagnostic">{{ t.diag }}</button></div></div>',
    // ================================================================ overview
    '  <div v-else-if="view===\'overview\'" class="sta-pad">',
    '   <div v-if="!cards.length" class="sta-card sta-banner info"><span v-html="icon(\'info\')"></span><div class="grow"><h2>{{ t.noCards }}</h2><div class="sta-muted">{{ t.noCardsText }}</div></div></div>',
    // status: what is wrong (or that all is fine), then the figures that matter across every card
    '   <div v-if="banner" class="sta-card sta-status" :class="banner.cls"><div class="sta-banner" :class="banner.cls"><span v-html="icon(banner.icon)"></span><div class="grow"><h2>{{ banner.title }}</h2><div class="sta-muted">{{ banner.text }}</div></div>',
    '    <div class="sta-btns"><button v-for="(b,i) in banner.buttons" :key="i" class="sta-btn" :class="{primary: b.primary}" @click="b.go()">{{ b.label }}</button></div></div>',
    '    <div class="sta-kpis"><component :is="k.go ? \'a\' : \'div\'" v-for="k in kpis" :key="k.id" class="sta-kpi" :class="[k.cls, {link: !!k.go}]" :title="k.tip" @click="k.go && k.go()">',
    '     <span class="sta-label">{{ k.label }}</span><span class="sta-kpi-val">{{ k.value }}</span><span class="sta-small" :class="k.cls ? \'sta-\' + k.cls + \'-text\' : \'sta-muted\'">{{ k.sub }}</span></component></div></div>',
    // setup notices: one compact line each, details on demand
    '   <div v-if="setupBanner" class="sta-card sta-notice" :class="setupBanner.cls || \'info\'"><span v-html="icon(setupBanner.cls ? \'warn\' : \'info\')"></span><div class="grow"><b>{{ setupBanner.title }}</b><div class="sta-muted sta-small">{{ setupBanner.text }}</div></div>',
    '    <button v-if="helperOk && missingTools.length" class="sta-btn primary" @click="installMissing">{{ t.installForCards }}</button>',
    '    <button class="sta-btn" @click="openSources">{{ t.setUp }}</button></div>',
    // one tile per physical board
    '   <div class="sta-grid2" :class="{single: boards.length===1}">',
    '    <div v-for="b in boards" :key="b.key" class="sta-card sta-board" :class="\'st-\' + boardBadge(b).cls">',
    '     <div class="sta-adapter-title"><div><div class="sta-title-row"><img v-if="vendorLogo(b.cards[0])" class="sta-vlogo" :src="vendorLogo(b.cards[0]).src" :alt="vendorLogo(b.cards[0]).name" :title="vendorLogo(b.cards[0]).name"><span v-else-if="b.cards[0].vendor" class="sta-vendor" :class="\'v-\' + String(b.cards[0].vendor).toLowerCase()">{{ b.cards[0].vendor }}</span><h2>{{ b.name }}</h2></div><div class="sta-muted sta-small">{{ b.sub }}</div></div><span class="sta-badge" :class="boardBadge(b).cls" :title="boardBadge(b).tip">{{ boardBadge(b).text }}</span></div>',
    '     <div class="sta-adapter-body">',
    // each controller chip drawn as a chip, its model inside, lit by its temperature; under it a thermometer, a bar with the thresholds and the last 24 h
    '      <div class="sta-chips"><div v-for="(c,i) in b.cards" :key="c.id" class="sta-chipbox" :class="hasTemp(c) ? (tempCls(c) || \'ok\') : \'na\'">',
    '       <svg class="sta-chip" viewBox="0 0 120 96" :aria-label="chipModel(c)"><rect v-for="(r,k) in CHIP_PINS" :key="k" class="pin" :x="r[0]" :y="r[1]" :width="r[2]" :height="r[3]" rx="1"/>',
    '        <rect class="body" x="18" y="12" width="84" height="72" rx="7"/><rect class="die" x="26" y="20" width="68" height="56" rx="4"/><circle class="dot" cx="32" cy="26" r="2.6"/>',
    '        <text class="model" x="60" :y="b.cards.length>1 ? 50 : 53" :style="{fontSize: chipModel(c).length > 8 ? \'11px\' : \'13.5px\'}">{{ chipModel(c) }}</text>',
    '        <text v-if="b.cards.length>1" class="sub" x="60" y="66">{{ fmt(t.chipN, i+1) }}</text><text v-else-if="c.gen" class="sub" x="60" y="68">{{ c.gen }}</text></svg>',
    '       <div class="sta-chipfw" :class="{\'sta-warn-text\': b.fwMismatch}" :title="b.fwMismatch ? t.fwMismatchTip : t.fwLabel">FW {{ c.fw || \'—\' }}</div>',
    '       <template v-if="hasTemp(c)"><div class="sta-thermo" :title="fmt(t.warnAt, c.tempWarn) + \' · \' + fmt(t.critAt, c.tempCrit)"><svg viewBox="0 0 16 28" class="ico"><path class="glass" d="M5 4a3 3 0 0 1 6 0v12.5a6 6 0 1 1-6 0z"/><rect class="fill" x="6.6" :y="thermoY(c)" width="2.8" :height="21 - thermoY(c)" rx="1.4"/><circle class="fill" cx="8" cy="21.2" r="3.6"/></svg>',
    '        <span class="val">{{ c.temp }}<small> °C</small></span></div>',
    '        <div class="sta-tbar" :title="fmt(t.warnAt, c.tempWarn) + \' · \' + fmt(t.critAt, c.tempCrit)"><i class="fill" :style="{width: Math.min(100, c.temp) + \'%\'}"></i><i v-if="c.tempWarn" class="mark warn" :style="{left: c.tempWarn + \'%\'}"></i><i v-if="c.tempCrit" class="mark crit" :style="{left: c.tempCrit + \'%\'}"></i></div>',
    '        <svg v-if="spark(c)" class="sta-spark" viewBox="0 0 100 22" preserveAspectRatio="none"><path class="area" :d="spark(c).area"/><path class="line" :d="spark(c).line"/></svg>',
    '        <div class="sta-small sta-muted sta-gauge-cap" :title="t.range24Tip">{{ tempRange(c) }}</div></template>',
    '       <template v-else><div class="sta-thermo na"><svg viewBox="0 0 16 28" class="ico"><path class="glass" d="M5 4a3 3 0 0 1 6 0v12.5a6 6 0 1 1-6 0z"/></svg><span class="val">—</span></div>',
    '        <div class="sta-small sta-gauge-cap"><a v-if="tempReason(c).go" @click="tempReason(c).go()">{{ tempReason(c).text }}</a><span v-else class="sta-muted">{{ tempReason(c).text }}</span></div></template></div></div>',
    '      <div class="sta-facts">',
    '       <div class="sta-fact"><span class="sta-fact-ico" v-html="art(\'bios\')"></span><span class="sta-label">{{ t.biosLabel }}</span><span v-if="!b.biosMismatch" class="sta-val mono">{{ b.bios }}</span>',
    '        <template v-else><span v-for="(c,i) in b.cards" :key="c.id" class="mono sta-small sta-warn-text" style="display:block;white-space:nowrap">{{ i+1 }} · {{ c.bios || \'—\' }}</span></template>',
    '        <span v-if="b.fwMismatch" class="sta-small sta-warn-text" style="display:block" :title="t.fwMismatchTip">{{ t.fwMismatch }}</span>',
    '        <a v-if="b.fwNew" class="sta-badge info sta-fw-new" @click="go(\'firmware\')">{{ b.fwNew }}</a></div>',
    '       <template v-if="b.kind===\'hba\'"><div class="sta-fact"><span class="sta-fact-ico" v-html="art(\'hdd\')"></span><span class="sta-label">{{ t.disksLabel }}</span><span class="sta-val">{{ fmt(t.disksOf, b.disks, b.ports.length) }}</span>',
    '         <span class="sta-small" :class="b.errPorts ? \'sta-warn-text\' : \'sta-muted\'" style="display:block">{{ b.errPorts ? fmt(t.portsErr, b.errPorts) : t.portsNoErr }}</span></div>',
    '        <div class="sta-fact"><span class="sta-fact-ico" v-html="art(\'driver\')"></span><span class="sta-label">{{ t.driverLabel }}</span><span class="sta-val">{{ b.cards[0].driver }}</span></div></template>',
    '       <template v-else><div class="sta-fact"><span class="sta-fact-ico" v-html="art(\'raid\')"></span><span class="sta-label">{{ t.arraysLabel }}</span><span class="sta-val">{{ arraysText(b.cards[0]) }}</span></div>',
    '        <div class="sta-fact"><span class="sta-fact-ico" :class="{warn: cacheText(b.cards[0]) !== t.cvReady && cacheText(b.cards[0]) !== t.bbuReady && cacheText(b.cards[0]) !== \'—\'}" v-html="art(\'cache\')"></span><span class="sta-label">{{ t.cacheLabel }}</span><span class="sta-val">{{ cacheText(b.cards[0]) }}</span></div></template>',
    '      </div></div>',
    // PCIe: the slot drawn lane by lane (physical size, wired lanes, negotiated lanes, the card's own lanes), then the values
    '     <div v-if="b.aerCard.pcie && b.aerCard.pcie.gen" class="sta-pcie" :title="pcieTip(b.aerCard)"><div class="sta-pcie-head"><span class="sta-sec-title"><span class="sta-fact-ico small" v-html="art(\'pcie\')"></span><span class="sta-label">{{ t.pcieLabel }}</span></span><span class="sta-badge" :class="pcieView(b.aerCard).vcls">{{ pcieView(b.aerCard).verdict }}</span></div>',
    '      <svg class="sta-slot" viewBox="0 0 400 44" preserveAspectRatio="xMinYMid meet"><text v-if="pcieView(b.aerCard).cardX" class="cardlbl" :x="(pcieView(b.aerCard).x0 + pcieView(b.aerCard).cardX) / 2" y="8">{{ fmt(t.cardLanes, pcieView(b.aerCard).card) }}</text>',
    '       <path v-if="pcieView(b.aerCard).cardX" class="bracket" :d="\'M\' + pcieView(b.aerCard).x0 + \' 14 V11 H\' + pcieView(b.aerCard).cardX + \' V14\'"/>',
    '       <rect class="shell" x="1" y="16" :width="pcieView(b.aerCard).end - 1" height="20" rx="3"/><rect class="key" :x="pcieView(b.aerCard).notch" y="15" width="5" height="22"/>',
    '       <rect v-for="(r,k) in pcieView(b.aerCard).cells" :key="k" class="lane" :class="r.cls" :x="r.x" y="20" :width="r.w" height="12" rx="1.5"/>',
    '       <text v-for="k in pcieView(b.aerCard).ticks" :key="\'t\'+k.label" class="tick" :x="k.x" y="44">{{ k.label }}</text></svg>',
    '      <div class="sta-pcie-kv"><div><span class="sta-label">{{ t.kSlot }}</span><b>{{ pcieView(b.aerCard).slot }}</b><small v-if="pcieView(b.aerCard).slotName">{{ pcieView(b.aerCard).slotName }}</small></div>',
    '       <div><span class="sta-label">{{ t.kWired }}</span><b>{{ pcieView(b.aerCard).wired }}</b><small v-if="pcieView(b.aerCard).wiredGen">{{ pcieView(b.aerCard).wiredGen }}</small></div>',
    '       <div class="link" :class="pcieView(b.aerCard).vcls"><span class="sta-label">{{ t.kLink }}</span><b>{{ pcieView(b.aerCard).link }}</b><small>{{ pcieView(b.aerCard).bw }}</small></div>',
    '       <div><span class="sta-label">{{ t.kCard }}</span><b>{{ pcieView(b.aerCard).cardMax }}</b><small>{{ pcieView(b.aerCard).cardBw }}</small></div>',
    '       <div><span class="sta-label">{{ t.kErrors }}</span><b :class="aerBad(b.aerCard) ? \'sta-warn-text\' : \'\'" style="font-weight:500">{{ aerText(b.aerCard) || \'—\' }}</b></div></div>',
    '      <div v-if="diskDemand(b)" class="sta-demand" :class="diskDemand(b).level" :title="t.dmTip"><div class="sta-demand-head"><span class="sta-sec-title"><span class="sta-fact-ico small" v-html="art(\'hdd\')"></span><span class="sta-label">{{ t.dmLabel }}</span></span><b>{{ diskDemand(b).mix }}</b><span class="grow"></span><span class="sta-badge" :class="diskDemand(b).badge">{{ diskDemand(b).verdict }}</span></div>',
    '       <div class="sta-dbar"><i class="fill" :style="{width: diskDemand(b).pct + \'%\'}"></i><i v-if="diskDemand(b).over" class="over"></i><span class="cap">{{ fmt(t.dmCap, diskDemand(b).linkText) }}</span></div>',
    '       <div class="sta-small" :class="diskDemand(b).level===\'ok\' ? \'sta-muted\' : \'sta-warn-text\'">{{ diskDemand(b).text }}</div></div>',
    '      <div v-if="liveIo(b)" class="sta-live" :class="liveIo(b).level" :title="t.ioTip"><div class="sta-demand-head"><span class="sta-sec-title"><span class="sta-fact-ico small live" v-html="art(\'lanes\')"></span><span class="sta-label">{{ t.ioLabel }}</span></span>',
    '        <b class="sta-live-val">{{ liveIo(b).total }}</b><span class="sta-small sta-muted">{{ liveIo(b).split }}</span><span class="grow"></span><span v-if="liveIo(b).pct !== null" class="sta-badge" :class="liveIo(b).level===\'ok\' ? \'ok\' : \'warn\'">{{ fmt(t.ioPct, liveIo(b).verdict, liveIo(b).pctText) }}</span><span class="sta-live-dot" :class="{on: io.ok}"></span></div>',
    '       <div v-if="liveIo(b).pct !== null" class="sta-dbar live"><i class="fill" :style="{width: Math.min(100, liveIo(b).pct) + \'%\'}"></i><i v-if="liveIo(b).est" class="est" :style="{left: liveIo(b).est + \'%\'}" :title="t.ioEstMark"></i><span class="cap">{{ liveIo(b).cap }}</span></div>',
    '       <svg v-if="liveIo(b).spark" class="sta-live-spark" viewBox="0 0 120 24" preserveAspectRatio="none"><path class="area" :d="liveIo(b).spark.area"/><path class="line" :d="liveIo(b).spark.line"/></svg>',
    '       <div class="sta-small sta-muted">{{ liveIo(b).peaks }}</div></div></div>',
    // ports: one row per chip, one group per connector (4 lanes), so the grid looks like the board
    '     <div v-if="b.ports.length" class="sta-ports-head"><span class="sta-sec-title"><span class="sta-fact-ico small" v-html="art(\'ports\')"></span><span class="sta-label">{{ t.portsLabel }}</span></span><span class="sta-legend"><span><i class="sw ok"></i>{{ t.lgLinked }}</span><span><i class="sw errors"></i>{{ t.lgErrors }}</span><span><i class="sw free"></i>{{ t.lgFree }}</span></span></div>',
    '     <div v-for="ch in b.chips" :key="ch.key" class="sta-chiprow"><span v-if="b.chips.length>1" class="sta-chiplbl">{{ fmt(t.chipN, ch.n) }}</span>',
    '      <div v-for="g in ch.groups" :key="g.key" class="sta-pgroup" :style="g.ports.length < 4 ? {flexGrow: g.ports.length / 4, gridTemplateColumns: \'repeat(\' + g.ports.length + \', 1fr)\'} : null" :title="g.name ? fmt(t.connector, g.name) : null"><div v-for="x in g.ports" :key="x.key" class="sta-port" :class="x.p.state" :title="x.tip" @click="openPort(x.c, x.p)">{{ x.label }}</div></div></div>',
    '     <div class="sta-btns" style="margin-top:14px"><button v-if="b.kind===\'hba\'" class="sta-btn" @click="openPorts(b.cards[0])">{{ t.ports }}</button><button v-else class="sta-btn" @click="openRaid(b.cards[0])">{{ t.raid }}</button>',
    '      <button class="sta-btn" @click="go(\'firmware\')">{{ t.firmware }}</button></div>',
    '    </div>',
    '   </div>',
    '   <div class="sta-grid2">',
    '    <div class="sta-card"><div class="sta-card-head"><h3>{{ fmt(tempLimit ? t.tempChartLimitR : t.tempChartR, rangeLabel) }}</h3>',
    '      <span class="sta-seg"><a v-for="r in [1,7,30]" :key="r" :class="{on: chartDays===r}" @click="setRange(r)">{{ r===1 ? t.r24 : r===7 ? t.r7 : t.r30 }}</a></span>',
    '      <select class="sta-select small" @change="exportHistory($event)"><option value="">{{ t.exportHistory }}</option><option value="temps">{{ t.expTemps }}</option><option value="ports">{{ t.expPorts }}</option><option value="disks">{{ t.expDisks }}</option></select></div>',
    '     <div style="position:relative"><svg class="sta-chart" viewBox="0 0 520 290" preserveAspectRatio="none" style="height:290px">',
    '      <g v-for="g in tempChart.grid" :key="g.y"><line class="grid" x1="0" :x1="40" x2="520" :y1="g.y" :y2="g.y"/><text class="axis" x="0" :y="g.y+4">{{ g.label }}</text></g>',
    '      <line v-if="tempChart.limitY!==null" class="limit" x1="40" x2="520" :y1="tempChart.limitY" :y2="tempChart.limitY"/>',
    '      <path v-for="(l,i) in tempChart.lines" :key="i" class="line" :class="\'l\'+i" :d="l"/>',
    '      <text class="axis" x="40" y="284">{{ tempChart.l0 }}</text><text class="axis" x="280" y="284" text-anchor="middle">{{ tempChart.l1 }}</text><text class="axis" x="520" y="284" text-anchor="end">{{ t.nowW }}</text>',
    '     </svg><div v-if="tempChart.empty" class="sta-chart-empty"><b>{{ t.noTempData }}</b><span class="sta-small sta-muted">{{ chartEmptyWhy }}</span></div></div>',
    '     <div class="sta-legend"><span v-for="(c,i) in cards" :key="c.id"><i :style="{background: lineColor(i)}"></i>{{ shortName(c.name) }}</span></div></div>',
    '    <div class="sta-card"><div class="sta-card-head"><h3>{{ t.lastEvents }}</h3><a v-if="eventCount > 6" class="sta-small" @click="allEvents=!allEvents">{{ allEvents ? t.fewerEvents : fmt(t.allEvents, eventCount) }}</a></div>',
    '     <div v-if="!recentEvents.length" class="sta-muted">{{ t.noEvents }}</div>',
    '     <ul class="sta-events" :class="{scroll: allEvents}"><li v-for="(e,i) in recentEvents" :key="i"><span class="sta-dot" :class="e.cls"></span><span class="grow">{{ e.text }}</span><span class="sta-muted sta-small">{{ e.when }}</span></li></ul></div>',
    '   </div>',
    '  </div>',
    // ================================================================ ports
    '  <div v-else-if="view===\'ports\'" class="sta-pad">',
    '   <div class="sta-head"><h1 class="grow">{{ t.ports }}</h1><span class="sta-muted">{{ t.card }}</span>',
    '    <select class="sta-select" v-model="portCard"><option v-for="c in cards" :key="c.id" :value="c.id">{{ c.name }}</option></select>',
    '    <button class="sta-btn" :disabled="!pc || pc.portsFromPd" @click="resetCounters">{{ t.resetCounters }}</button></div>',
    '   <div v-if="pc && pc.pcie && pc.pcie.gen" class="sta-card"><div class="sta-card-head"><h3>{{ t.pcieLabel }}</h3><span class="sta-small" :class="pcieNote(pc).cls">{{ pcieNote(pc).text }}</span></div>',
    '    <div class="sta-pcie-path"><div class="step"><span class="pic" v-html="art(\'pcie\')"></span><span class="sta-label">{{ t.pcieCardCap }}</span><b>{{ linkText(pc.pcie.maxGen, pc.pcie.maxWidth) }}</b><span class="sta-small sta-muted">{{ bwText(pc.pcie.maxGen, pc.pcie.maxWidth) }}</span></div>',
    '     <span class="wire"></span><div class="step now" :class="pc.pcie.reduced || pc.pcie.portLimits ? \'warn\' : \'ok\'"><span class="pic" v-html="art(\'lanes\')"></span><span class="sta-label">{{ t.pcieNegotiated }}</span><b>{{ linkText(pc.pcie.gen, pc.pcie.width) }}</b><span class="sta-small">{{ bwText(pc.pcie.gen, pc.pcie.width) }}</span></div><span class="wire"></span>',
    '     <div class="step"><span class="pic" v-html="art(\'board\')"></span><span class="sta-label">{{ t.pciePort }}</span><b>{{ pc.pcie.portMaxGen ? linkText(pc.pcie.portMaxGen, pc.pcie.portMaxWidth) : t.pcieUnknown }}</b><span class="sta-small sta-muted">{{ pc.pcie.portMaxGen ? bwText(pc.pcie.portMaxGen, pc.pcie.portMaxWidth) : \'\' }}</span></div>',
    '     <div class="step slot"><span class="pic" v-html="art(\'slot\')"></span><span class="sta-label">{{ t.pcieSlot }}</span><b>{{ pc.pcie.slotName || t.pcieUnknown }}</b><span class="sta-small sta-muted">{{ slotSub(pc.pcie) }}</span></div></div>',
    '    <div v-if="pcieNote(pc).advice" class="sta-small sta-muted" style="margin-top:10px">{{ pcieNote(pc).advice }}</div></div>',
    '   <div v-if="!pc" class="sta-card sta-muted">{{ t.noCards }}</div>',
    '   <template v-else-if="pc.portsFromPd"><div class="sta-card sta-banner info"><span v-html="icon(\'info\')"></span><div class="grow">{{ t.noPhy }}</div><button class="sta-btn" @click="openRaid(pc)">{{ t.raid }}</button></div></template>',
    '   <template v-else>',
    '    <div class="sta-grid2"><div v-for="k in pc.connectors" :key="k.name" class="sta-card"><div class="sta-card-head"><h3>{{ fmt(t.connector, k.name) }}</h3><span class="sta-muted sta-small">{{ fmt(t.wLanes, k.phys.length) }}</span></div>',
    '     <div class="sta-wiring"><div class="end"><span class="pic" v-html="connArt(k.type)"></span><span class="sta-label">{{ t.wCard }}</span><b>{{ k.type }}</b></div>',
    '      <div class="cable"></div>',
    '      <div class="end"><span class="pic" v-html="farArt(pc, k)"></span><span class="sta-label">{{ t.wFar }}</span><b>{{ farEnd(pc, k).name }}</b><span class="sta-small" :class="farEnd(pc, k).guess ? \'sta-warn-text\' : \'sta-muted\'">{{ farEnd(pc, k).sub }}</span>',
    '       <select class="sta-select small" :value="cableChoice(pc, k)" :disabled="busy || !form" :title="t.wChooseTip" @change="setCable(pc, k, $event.target.value)"><option value="">{{ t.wAuto }}</option><option v-for="o in cableKinds" :key="o" :value="o">{{ t.cableNames[o] }}</option></select></div></div>',
    '     <div class="sta-conn"><div v-for="ph in k.phys" :key="ph" class="sta-tile" :class="[portOf(pc, ph).state, {sel: selPhy===ph}]" @click="selPhy=ph">',
    '      <b>{{ fmt(t.port, ph) }}</b><div>{{ portOf(pc, ph).disk ? portOf(pc, ph).disk.dev : t.noDisk }}</div><div class="state">{{ tileState(portOf(pc, ph)) }}</div></div></div></div></div>',
    '    <div class="sta-card nopad"><table class="sta-table"><thead><tr><th>{{ t.colPort }}</th><th>{{ t.colDisk }}</th><th>{{ t.colWhere }}</th><th>{{ t.colRate }}</th><th>{{ t.colIo }}</th><th>{{ t.colInvalid }}</th><th>{{ t.colDisparity }}</th><th>{{ t.colSync }}</th><th>{{ t.colResets }}</th><th>{{ t.colState }}</th><th>{{ t.colLocate }}</th></tr></thead>',
    '     <tbody><tr v-for="p in pc.ports" :key="p.phy" class="click" :class="{strong: p.state===\'errors\'}" @click="selPhy=p.phy">',
    '      <td>{{ fmt(t.port, p.phy) }}</td><td>{{ p.disk ? diskName(p.disk) : \'—\' }}</td><td>{{ p.disk ? p.disk.dev : \'—\' }}</td><td>{{ p.linked ? rateText(p.rate) : \'—\' }}</td><td class="mono">{{ p.disk ? devIo(p.disk.dev) : \'—\' }}</td>',
    '      <td class="mono">{{ p.linked || p.counters.invalid ? num(p.counters.invalid) : \'—\' }}</td><td class="mono">{{ p.linked || p.counters.disparity ? num(p.counters.disparity) : \'—\' }}</td>',
    '      <td class="mono">{{ p.linked || p.counters.lossSync ? num(p.counters.lossSync) : \'—\' }}</td><td class="mono">{{ p.linked || p.counters.resetProblem ? num(p.counters.resetProblem) : \'—\' }}</td>',
    '      <td><span class="sta-badge" :class="p.state===\'errors\' ? \'warn\' : p.state===\'ok\' ? \'ok\' : \'\'">{{ portStateText(p) }}</span></td>',
    '      <td><button v-if="p.disk && bayOf(pc, p.disk.dev)" class="sta-btn small" :disabled="!helperOk || busy" @click.stop="locate(pc, \'\', p.disk.dev)">{{ locating(pc, p.disk.dev) ? t.locateStop : t.locate }}</button></td></tr></tbody></table></div>',
    '    <div v-if="pc.baselineAt" class="sta-muted sta-small" style="margin-top:-8px">{{ fmt(t.sinceReset, whenLong(pc.baselineAt)) }}</div>',
    '    <div class="sta-grid2 wide">',
    '     <div class="sta-card"><div style="display:flex;gap:12px"><span v-html="icon(diagnosis.icon, diagnosis.cls)"></span><div class="grow"><h3 style="margin-bottom:6px">{{ diagnosis.title }}</h3><p>{{ diagnosis.text }}</p>',
    '      <div v-if="diagnosis.phy!==null"><span v-if="watchUntil(diagnosis.phy)" class="sta-muted">{{ fmt(t.watching, when(watchUntil(diagnosis.phy))) }}</span>',
    '       <button v-else class="sta-btn" @click="watchPort(diagnosis.phy)">{{ t.watch24 }}</button></div></div></div></div>',
    '     <div class="sta-card"><div class="sta-card-head"><h3>{{ fmt(t.phyChart, chartPhy) }}</h3><span class="sta-muted sta-small">{{ fmt(t.alertFrom, settings.link.warn) }}</span></div>',
    '      <svg class="sta-chart" viewBox="0 0 400 170" style="height:170px"><g v-for="(b,i) in phyBars" :key="i"><rect class="bar" :x="b.x" :y="b.y" :width="b.w" :height="b.h" rx="2"/>',
    '       <text class="axis" :x="b.x+b.w/2" y="166" text-anchor="middle">{{ b.label }}</text></g></svg></div>',
    '    </div>',
'   <div v-for="e in enclList(pc)" :key="e.key" class="sta-card"><div class="sta-card-head"><h3>{{ e.title }}</h3><span class="sta-muted sta-small grow">{{ e.sub }}</span><span v-if="e.bad" class="sta-badge warn">{{ t.stWarn }}</span></div>',
    '    <div v-if="e.sensors" class="sta-grid3" style="gap:10px;margin-bottom:6px">',
    '     <div v-for="g in e.groups" :key="g.name"><span class="sta-label">{{ g.name }}</span><div v-for="(x,i) in g.items" :key="i" class="sta-small" :class="{\'sta-warn-text\': !x.ok}">{{ x.text }}</div><div v-if="!g.items.length" class="sta-muted">—</div></div></div>',
    '    <div v-else-if="!e.bays.length" class="sta-muted sta-small">{{ t.noSensors }}</div>',
    '    <div v-if="e.bays.length" class="sta-ports"><div v-for="x in e.bays" :key="x.key" class="sta-port" :class="[x.cls, {locate: x.locate}]" :title="x.title" @click="x.dev && locate(pc, \'\', x.dev)">{{ x.label }}</div></div></div>',
    '   </template>',
    '  </div>',
    // ================================================================ raid
    '  <div v-else-if="view===\'raid\'" class="sta-pad">',
    '   <div class="sta-head"><h1>{{ t.raid }}</h1><span class="sta-muted">{{ rc ? rc.name : \'\' }}</span><span class="grow"></span>',
    '    <select v-if="raidCards.length>1" class="sta-select" v-model="raidCard"><option v-for="c in raidCards" :key="c.id" :value="c.id">{{ c.name }}</option></select>',
    '    <button v-if="rc && canSilence(rc)" class="sta-btn" :disabled="!helperOk || busy" @click="silenceAlarm(rc)">{{ t.silence }}</button><button class="sta-btn primary" disabled :title="t.readOnlyBeta">{{ t.checkConsistency }}</button></div>',
    '   <div v-if="!rc" class="sta-card sta-muted">{{ t.noRaid }}</div>',
    '   <div v-else-if="!rc.raid || !rc.raid.vds" class="sta-card sta-banner info"><span v-html="icon(\'info\')"></span><div class="grow">{{ (rc.tool||\'storcli\')===\'storcli\' ? t.noRaidData : fmt(t.noRaidDataTool, toolName(rc)) }}</div><button class="sta-btn" @click="openSources">{{ t.setUp }}</button></div>',
    '   <template v-else>',
    '    <div v-for="v in rc.raid.vds" :key="v.id" class="sta-card"><div class="sta-adapter-title"><div style="display:flex;gap:12px"><span v-html="icon(v.stateKey===\'optimal\' ? \'ok\' : \'warn\', v.stateKey===\'optimal\' ? \'\' : \'warn\')" :style="{color: v.stateKey===\'optimal\' ? \'#1a7f3c\' : \'#c4232c\'}"></span>',
    '      <div><h2>{{ fmt(t.vdTitle, v.id, raidPretty(v.type)) }}</h2><div class="sta-muted sta-small">{{ vdSub(v) }}</div></div></div><span class="sta-badge" :class="v.stateKey===\'optimal\' ? \'ok\' : \'crit\'">{{ t[\'vd_\'+v.stateKey] }}</span></div>',
    '     <div style="display:grid;grid-template-columns:repeat(6,1fr);gap:12px;margin-top:14px">',
    '      <div><span class="sta-label">{{ t.usable }}</span><span class="sta-val">{{ sizeText(v.size) }}</span></div><div><span class="sta-label">{{ t.disksW }}</span><span class="sta-val">{{ vdDisks(v) }}</span></div>',
    '      <div><span class="sta-label">{{ t.strip }}</span><span class="sta-val">{{ stripText(v.strip) }}</span></div><div><span class="sta-label">{{ t.writeP }}</span><span class="sta-val">{{ policyText(v.write) }}</span></div>',
    '      <div><span class="sta-label">{{ t.readP }}</span><span class="sta-val">{{ policyText(v.read) }}</span></div><div><span class="sta-label">{{ t.seenAs }}</span><span class="sta-val mono">{{ v.osDev || \'—\' }}</span></div></div></div>',
    '    <div class="sta-card nopad"><table class="sta-table"><thead><tr><th>{{ t.colSlot }}</th><th>{{ t.colModel }}</th><th>{{ t.colState }}</th><th>{{ t.colRate }}</th><th>{{ t.colTemp }}</th><th>{{ t.colMedia }}</th><th>{{ t.colOther }}</th><th>{{ t.colSmart }}</th><th>{{ t.colHealth }}</th><th>{{ t.colHours }}</th><th v-if="canLocate(rc)">{{ t.colLocate }}</th></tr></thead>',
    '     <tbody><tr v-for="p in rc.raid.pds" :key="p.slot"><td>{{ p.slot }}</td><td>{{ pdModel(p) }}</td><td><span class="sta-badge" :class="pdCls(p)">{{ t[\'pd_\'+p.stateKey] || p.state }}</span> <span v-if="p.foreign" class="sta-badge warn">{{ t.foreignW }}</span></td>',
    '      <td>{{ rateText(p.speed) }}</td><td>{{ p.temp>=0 ? p.temp+\' °C\' : \'—\' }}</td><td class="mono">{{ num(p.mediaErr) }}</td><td class="mono">{{ num(p.otherErr) }}</td><td>{{ p.smart ? t.yes : t.no }}</td>',
    '      <td><span v-if="p.health" :class="{\'sta-warn-text\': healthBad(p)}">{{ healthText(p) }}</span><span v-else class="sta-muted">—</span></td><td class="mono">{{ p.health && p.health.hours ? num(p.health.hours) : \'—\' }}</td>',
    '      <td v-if="canLocate(rc)"><button class="sta-btn small" :disabled="!helperOk || busy" @click="locate(rc, p.slot, \'\')">{{ locating(rc, p.slot) ? t.locateStop : t.locate }}</button></td></tr></tbody></table>',
    '     <div v-if="rc.raid.pds.some(function (x) { return x.health; })" class="sta-muted sta-small" style="padding:8px 16px">{{ t.smartNote }}</div></div>',
    '    <div class="sta-grid3">',
    '     <div class="sta-card"><div class="sta-card-head"><h3>{{ t.cacheProt }}</h3><span v-if="cv" class="sta-badge" :class="cvOk ? \'ok\' : \'warn\'">{{ cvOk ? t.ready : cv.state }}</span></div>',
    '      <template v-if="cv"><div class="sta-big">{{ cv.charge!==undefined ? cv.charge+\' %\' : \'—\' }}</div><div class="sta-muted sta-small">{{ cv.bbu ? t.bbuCharge : t.cvCharge }}</div>',
    '       <div class="sta-bar"><i :style="{width: (cv.charge||0)+\'%\'}"></i></div>',
    '       <div class="sta-grid2" style="gap:8px;margin-top:10px"><div><span class="sta-label">{{ t.temperature }}</span><span class="sta-val">{{ cv.temp!==undefined ? cv.temp+\' °C\' : \'—\' }}</span></div>',
    '        <div><span class="sta-label">{{ t.nextTest }}</span><span class="sta-val">{{ learnText(cv.nextLearn) }}</span></div></div>',
    '       <div v-if="cv.learnMode || cv.learnStatus" class="sta-muted sta-small" style="margin-top:6px">{{ t.learnCycle }} · {{ [cv.learnMode, cv.learnStatus].filter(Boolean).join(\' · \') }}</div></template>',
    '      <div v-else class="sta-muted">{{ t.cvAbsent }}</div></div>',
    '     <div class="sta-card"><div class="sta-card-head"><h3>{{ t.maint }}</h3></div>',
    '      <div style="display:flex;justify-content:space-between"><span>{{ t.patrolRead }}</span><b>{{ patrol.active ? patrol.pct+\' %\' : modeIsOff(\'patrolMode\') ? t.modeOff : t.notRunning }}</b></div>',
    '      <div class="sta-bar blue"><i :style="{width: (patrol.active ? patrol.pct : 0)+\'%\'}"></i></div>',
    '      <div class="sta-muted sta-small">{{ patrolSub }}</div><div class="sta-sep"></div>',
    '      <span class="sta-label">{{ t.lastCc }}</span><div class="sta-val">{{ lastCc }}</div><div class="sta-muted sta-small" style="margin-bottom:10px">{{ ccSub }}</div>',
    '      <span class="sta-label">{{ t.rebuild }}</span><div class="sta-val">{{ rc.raid.bg && rc.raid.bg.rebuild ? fmt(t.rebuilding, rc.raid.bg.rebuild) : t.none }}</div>',
    '      <div v-if="maintOff" class="sta-small sta-warn-text" style="margin-top:8px">{{ t.maintOff }}</div></div>',
    '     <div class="sta-card" :title="t.readOnlyBeta"><div class="sta-card-head"><h3>{{ t.ifCacheFails }}</h3></div><p>{{ t.ifCacheText }}</p>',
    '      <div class="sta-label">{{ t.autoAction }}</div>',
    '      <label class="sta-check disabled"><input type="radio" disabled :checked="settings.cacheFallback===\'wt\'"> {{ t.toWT }}</label>',
    '      <label class="sta-check disabled"><input type="radio" disabled :checked="settings.cacheFallback===\'keep\'"> {{ t.keepWB }}</label>',
    '      <div class="sta-muted sta-small" style="margin-top:6px">{{ t.readOnlyBeta }}</div></div>',
    '    </div>',
'   <div v-for="e in enclList(rc)" :key="e.key" class="sta-card"><div class="sta-card-head"><h3>{{ e.title }}</h3><span class="sta-muted sta-small grow">{{ e.sub }}</span><span v-if="e.bad" class="sta-badge warn">{{ t.stWarn }}</span></div>',
    '    <div v-if="e.sensors" class="sta-grid3" style="gap:10px;margin-bottom:6px">',
    '     <div v-for="g in e.groups" :key="g.name"><span class="sta-label">{{ g.name }}</span><div v-for="(x,i) in g.items" :key="i" class="sta-small" :class="{\'sta-warn-text\': !x.ok}">{{ x.text }}</div><div v-if="!g.items.length" class="sta-muted">—</div></div></div>',
    '    <div v-else-if="!e.bays.length" class="sta-muted sta-small">{{ t.noSensors }}</div>',
    '    <div v-if="e.bays.length" class="sta-ports"><div v-for="x in e.bays" :key="x.key" class="sta-port" :class="[x.cls, {locate: x.locate}]" :title="x.title" @click="x.dev && locate(rc, \'\', x.dev)">{{ x.label }}</div></div></div>',
    '   </template>',
    '  </div>',
    // ================================================================ alerts
    '  <div v-else-if="view===\'alerts\'" class="sta-pad">',
    '   <div class="sta-head"><h1>{{ t.alerts }}</h1><span class="sta-muted">{{ fmt(t.activeN, alerts.length) }}</span><span class="grow"></span><button class="sta-btn" @click="openRules">{{ t.alertSettings }}</button></div>',
    '   <div v-if="!alerts.length" class="sta-card sta-banner ok"><span v-html="icon(\'ok\')"></span><div class="grow">{{ t.noActive }}</div></div>',
    '   <div v-for="a in alertList" :key="a.id" class="sta-card sta-banner" :class="a.sev"><span v-html="icon(\'warn\')"></span>',
    '    <div class="grow"><div style="display:flex;gap:10px;align-items:center;margin-bottom:4px"><h2>{{ a.title }}</h2><span class="sta-badge" :class="a.sev">{{ t[\'sev_\'+a.sev] }}</span></div>',
    '     <div>{{ a.text }}</div><div class="sta-muted sta-small" style="margin-top:4px">{{ a.sinceText }}</div></div>',
    '    <div class="sta-btns"><button v-if="a.action" class="sta-btn primary" @click="a.action.go()">{{ a.action.label }}</button>',
    '     <button class="sta-btn" :disabled="a.ack" @click="ack(a)" style="min-width:108px;justify-content:center">{{ a.ack ? t.acked : t.ack }}</button></div></div>',
    '   <div class="sta-head" style="margin-top:8px"><h2 class="grow">{{ t.resolvedTitle }}</h2><button class="sta-btn" :disabled="!resolved.length" @click="exportCsv">{{ t.exportCsv }}</button></div>',
    '   <div class="sta-card nopad"><div v-if="!resolved.length" class="sta-muted" style="padding:16px">{{ t.noResolved }}</div>',
    '    <table v-else class="sta-table"><thead><tr><th>{{ t.colStart }}</th><th>{{ t.colSev }}</th><th>{{ t.colCard }}</th><th>{{ t.colProblem }}</th><th>{{ t.colDuration }}</th></tr></thead>',
    '     <tbody><tr v-for="r in resolvedRows" :key="r.id"><td>{{ r.start }}</td><td><span class="sta-badge" :class="r.sev">{{ t[\'sev_\'+r.sev] }}</span></td><td>{{ r.card }}</td><td>{{ r.problem }}</td><td>{{ r.duration }}</td></tr></tbody></table></div>',
    '   <div class="sta-muted sta-small">{{ t.alertNote }}</div>',
    '  </div>',
    // ================================================================ firmware
    '  <div v-else-if="view===\'firmware\'" class="sta-pad">',
    '   <div class="sta-head"><h1>{{ t.firmware }}</h1><span class="sta-muted">{{ fmt(t.lastSearch, state.firmwareCheck ? when(state.firmwareCheck).toLowerCase() : t.never) }}</span><span class="grow"></span>',
    '    <button class="sta-btn" :disabled="busy" @click="fwSearch">{{ t.search }}</button></div>',
    '   <div v-if="fwMain" class="sta-card"><div style="display:flex;align-items:center;gap:20px">',
    '     <div style="flex:1"><h2 style="font-weight:500">{{ fwMain.cardName }}</h2><span class="sta-badge" :class="fwCls(fwMain)" style="margin-top:6px">{{ fwStateText(fwMain) }}</span></div>',
    '     <div class="sta-firmware-versions"><div><span class="sta-label">{{ t.installed }}</span><div class="v">{{ fwMain.installed }}</div></div><span v-if="fwMain.state===\'newer\'" v-html="icon(\'arrow\')" style="color:#0a6fd6"></span>',
    '      <div v-if="fwMain.latest"><span class="sta-label">{{ t.latestKnown }}</span><div class="v" :class="{new: fwMain.state===\'newer\'}">{{ fwMain.latest }}</div></div></div>',
    '     <a v-if="fwMain.url" class="sta-btn" :href="fwMain.url" target="_blank" rel="noopener" style="margin-left:20px;text-decoration:none">{{ fmt(t.vendorSite, fwMain.vendor || \'Broadcom\') }} <span v-html="icon(\'ext\')"></span></a></div>',
    '    <div class="sta-sep" style="margin:16px 0"></div>',
    '    <div class="sta-grid2 wide"><div><h3 style="margin-bottom:8px">{{ t.whyMatters }}</h3><p>{{ fwWhy }}</p></div>',
    '     <div><h3 style="margin-bottom:4px">{{ t.reliability }}</h3><ul class="sta-ok-list">',
    '      <li><span v-html="icon(\'check\', fwMain.confirmed ? \'\' : \'warn\')"></span><div><div>{{ fwMain.confirmed ? t.confirmed : t.unconfirmed }}</div><div v-if="fwMain.frozen" class="sta-muted sta-small">{{ fmt(t.frozenBranch, fwMain.branch) }}</div></div></li>',
    '      <li><span v-html="icon(\'check\', fwMain.oem ? \'warn\' : \'\')"></span><div><div>{{ fwMain.oem && fwMain.state === \'oem\' ? t.oemCardIs : fmt(t.vendorLine, fwMain.vendor || \'Broadcom\') }}</div><div class="sta-muted sta-small">{{ t.oemText }}</div></div></li></ul></div></div></div>',
    '   <div class="sta-card nopad"><div v-if="!firmwareRows.length" class="sta-muted" style="padding:16px">{{ t.noFwCard }}</div>',
    '    <table v-else class="sta-table"><thead><tr><th>{{ t.colComponent }}</th><th>{{ t.colInstalled }}</th><th>{{ t.colLatest }}</th><th>{{ t.colState }}</th></tr></thead>',
    '     <tbody><tr v-for="(r,i) in firmwareRows" :key="i"><td>{{ fmt(r.component===\'bios\' ? t.biosComp : t.fwComp, shortName(r.cardName)) }}</td><td class="mono">{{ r.installed || \'—\' }}</td>',
    '      <td class="mono">{{ r.latest || \'—\' }}</td><td><span class="sta-badge" :class="fwCls(r)">{{ fwStateText(r, true) }}</span></td></tr></tbody></table></div>',
    '   <div class="sta-grid2"><div class="sta-card"><h3 style="margin-bottom:8px">{{ t.searchTitle }}</h3>',
    '     <label class="sta-check"><input type="checkbox" v-model="form.firmware.weekly" @change="saveSettings(true)"> {{ t.weekly }}</label>',
    '     <label class="sta-check"><input type="checkbox" v-model="form.firmware.notify" @change="saveSettings(true)"> {{ t.notifyDsm }}</label></div>',
    '    <div class="sta-card"><h3 style="margin-bottom:8px">{{ t.detectOnly }}</h3><p>{{ t.detectOnlyText }}</p></div></div>',
    '  </div>',
    // ================================================================ settings
    '  <div v-else-if="view===\'settings\'" class="sta-pad">',
    '   <h1>{{ t.settings }}</h1>',
    '   <div class="sta-tabs"><a :class="{on: tab===\'rules\'}" @click="tab=\'rules\'">{{ t.tabRules }}</a><a :class="{on: tab===\'sources\'}" @click="tab=\'sources\'">{{ t.tabSources }}</a><a :class="{on: tab===\'root\'}" @click="tab=\'root\'">{{ t.tabRoot }}<span v-if="rootState.cls!==\'ok\'" class="sta-count" :class="rootState.cls" style="margin-left:6px">!</span></a></div>',
    '   <template v-if="tab===\'rules\'">',
    '    <div class="sta-grid2">',
    '     <div class="sta-stack" style="display:flex;flex-direction:column;gap:16px">',
    '      <div class="sta-card"><h3 style="margin-bottom:6px">{{ t.chipTemp }}</h3>',
    '       <div v-for="c in cards" :key="c.id" class="sta-temp-row"><b>{{ c.name }}</b>',
    '        <label><span class="sta-label">{{ t.warning }}</span><input class="sta-input" type="number" v-model.number="cardTemp(c).warn"><span class="unit">°C</span></label>',
    '        <label><span class="sta-label">{{ t.critical }}</span><input class="sta-input" type="number" v-model.number="cardTemp(c).crit"><span class="unit">°C</span></label>',
    '        <span class="sta-muted sta-small" style="padding-bottom:8px;white-space:nowrap">{{ fmt(t.endBelow, cardTemp(c).warn - form.hysteresis) }}</span></div>',
    '       <div v-if="form.disks" class="sta-temp-row"><b>{{ t.diskTemps }}</b>',
    '        <label><span class="sta-label">{{ t.warning }}</span><input class="sta-input" type="number" v-model.number="form.disks.warn"><span class="unit">°C</span></label>',
    '        <label><span class="sta-label">{{ t.critical }}</span><input class="sta-input" type="number" v-model.number="form.disks.crit"><span class="unit">°C</span></label><span></span></div>',
    '       <div class="sta-sep"></div><div class="sta-muted sta-small">{{ fmt(t.tempNote, form.hysteresis) }}</div></div>',
    '      <div class="sta-card"><h3 style="margin-bottom:6px">{{ t.notifyBy }}</h3>',
    '       <label class="sta-check"><input type="checkbox" v-model="form.notify.desktop"> {{ t.nDesktop }}</label>',
    '       <label class="sta-check"><input type="checkbox" v-model="form.notify.email"> {{ t.nEmail }}</label>',
    '       <label class="sta-check"><input type="checkbox" v-model="form.notify.mobile"> {{ t.nMobile }}</label>',
    '       <div class="sta-muted sta-small">{{ t.nNote }}</div><div class="sta-sep"></div>',
    '       <h3 style="margin-bottom:6px">{{ t.critHeat }}</h3>',
    '       <label class="sta-check"><input type="checkbox" v-model="form.critical.repeat"> {{ t.repeat30 }}</label>',
    '       <label class="sta-check disabled" :title="t.readOnlyBeta"><input type="checkbox" disabled> {{ t.shutdown10 }}</label></div>',
    '     </div>',
    '     <div class="sta-card nopad"><div class="sta-card-head pad"><h3>{{ t.watched }}</h3></div>',
    '      <table class="sta-table"><thead><tr><th>{{ t.colIssue }}</th><th>{{ t.colSev }}</th><th>{{ t.colTrigger }}</th></tr></thead>',
    '       <tbody><tr v-for="r in ruleRows" :key="r.id"><td><label class="sta-check" style="margin:0"><input type="checkbox" v-model="form.rules[r.id]"> {{ r.name }}</label></td>',
    '        <td><span class="sta-badge" :class="r.sev">{{ t[\'sev_\'+r.sev] }}</span></td><td class="sta-small">{{ r.trigger }}</td></tr></tbody></table></div>',
    '    </div>',
    '    <div class="sta-btns" style="justify-content:flex-end;margin-top:auto"><button class="sta-btn" @click="testNotify">{{ t.sendTest }}</button><button class="sta-btn primary" :disabled="busy" @click="saveSettings(false)">{{ t.save }}</button></div>',
    '   </template>',
    '   <template v-else-if="tab===\'root\'">',
    '    <div class="sta-card"><div class="sta-card-head"><h3>{{ t.helperTitle }}</h3><span class="sta-badge" :class="rootState.cls">{{ rootState.text }}</span></div>',
    '     <div v-if="helperOk" class="sta-muted">{{ fmt(t.helperOn, state.helper.pid) }}</div><p v-else>{{ t.helperOff }}</p>',
    '     <template v-if="!helperOk || (unit.installed && !unit.enabled)">',
    '      <p v-if="helperOk" class="sta-warn-text">{{ t.bootText }}</p><p v-else class="sta-muted">{{ t.helperHow }}</p>',
    '      <ol class="sta-steps"><li v-for="(x,i) in t.taskSteps" :key="i">{{ x }}</li></ol>',
    '      <div class="sta-cmd"><code>{{ cmdTask }}</code><button class="sta-btn" @click="copy(cmdTask)">{{ copiedText===cmdTask ? t.copied : t.copy }}</button></div>',
    '      <div class="sta-small sta-muted">{{ t.taskResult }}</div></template></div>',
    '    <div class="sta-grid2"><div class="sta-card"><h3 style="margin-bottom:6px">{{ t.rootNeedsTitle }}</h3>',
    '      <ul class="sta-ok-list"><li v-for="(x,i) in t.rootNeeds" :key="i"><span v-html="icon(helperOk ? \'ok\' : \'warn\', helperOk ? \'\' : \'warn\')"></span><span>{{ x }}</span></li></ul>',
    '      <div class="sta-muted sta-small" style="margin-top:8px">{{ t.rootWithout }}</div></div>',
    '     <div class="sta-card"><h3 style="margin-bottom:6px">{{ t.rootWhatTitle }}</h3><p class="sta-muted">{{ fmt(t.helperWhat, unitName) }}</p></div></div>',
    '   </template>',
    '   <template v-else>',
    '    <div class="sta-card nopad"><div class="sta-card-head pad"><h3>{{ t.whereFrom }}</h3></div><table class="sta-table"><thead><tr><th>{{ t.colMeasure }}</th><th>{{ t.colSource }}</th><th>{{ t.colCards }}</th><th>{{ t.colFreq }}</th></tr></thead>',
    '     <tbody><tr v-for="(r,i) in sourceRows" :key="i"><td>{{ r[0] }}</td><td class="mono">{{ r[1] }}</td><td>{{ r[2] }}</td><td>{{ r[3] }}</td></tr></tbody></table></div>',
    '    <div class="sta-card nopad"><div class="sta-card-head pad"><h3>{{ t.openSource }}</h3></div><table class="sta-table"><thead><tr><th>{{ t.colProject }}</th><th>{{ t.colContrib }}</th><th>{{ t.colLicence }}</th></tr></thead>',
    '     <tbody><tr v-for="(r,i) in projectRows" :key="i"><td>{{ r[0] }}</td><td>{{ r[1] }}</td><td>{{ r[2] }}</td></tr></tbody></table></div>',
    '    <div v-if="cards.length" class="sta-card"><h3 style="margin-bottom:6px">{{ t.toolsForCards }}</h3>',
    '     <table class="sta-table"><tbody><tr v-for="c in cards" :key="c.id"><td>{{ c.name }}</td><td class="mono">{{ c.driver }}</td><td>{{ toolName(c) }} <span class="sta-muted">({{ (TOOLS[c.tool||\'storcli\']||{}).vendor }})</span></td>',
    '      <td class="mono">{{ c.toolPackage ? pkgVersion(recommendedFor(c.tool || \'storcli\')) : \'—\' }}</td><td><span v-if="toolReady(c)" class="sta-badge ok">{{ t.toolInstalled }}</span><span v-else class="sta-badge warn">{{ t.toolToInstall }}</span></td></tr></tbody></table>',
    '     <div v-if="missingTools.length" class="sta-btns" style="margin-top:10px"><button class="sta-btn primary" :disabled="!helperOk" @click="installMissing">{{ t.installForCards }}</button>',
    '      <span class="sta-muted sta-small" style="align-self:center">{{ fmt(t.installForCardsText, missingTools.map(function (x) { return TOOLS[x].name; }).join(\', \')) }}</span></div></div>',
    '    <div v-for="tl in toolRows" :key="tl.id" class="sta-card"><div style="display:flex;align-items:center;gap:14px"><span v-html="icon(tl.path ? \'check\' : \'info\')" :style="{color: tl.path ? \'#1a7f3c\' : \'#0a6fd6\'}"></span>',
    '     <div class="grow" style="flex:1"><h3>{{ fmt(tl.path ? t.toolFound : t.toolMissing, tl.name) }}</h3><div class="sta-muted">{{ fmt(t.toolText, tl.vendor, tl.forText) }}</div>',
    '      <div v-if="tl.id===\'perccli\' && !tl.path" class="sta-muted sta-small">{{ t.percByStorcli }}</div>',
    '      <div v-if="!tl.packages.length && !tl.path" class="sta-muted sta-small">{{ fmt(t.noArchive, tl.dir) }}</div>',
    '      <div v-if="tl.info.installedByApp" class="sta-muted sta-small">{{ fmt(t.installedByApp, tl.info.installedByApp.installed, tl.info.installedByApp.acceptedBy) }}</div>',
    '      <div v-for="c in (tl.info.candidates || []).filter(function (x) { return !x.trusted; })" :key="c.path" class="sta-muted sta-small">{{ c.path }} — {{ fmt(t.untrusted, c.why) }}</div></div>',
    '     <span v-if="tl.path" class="sta-mono sta-muted">{{ tl.path }}</span>',
    '     <select v-if="tl.id===\'storcli\' && tl.path && trustedCandidates.length>1" class="sta-select" v-model="form.storcli.prefer" @change="saveSettings(true)"><option value="">{{ t.automatic }}</option><option v-for="c in trustedCandidates" :key="c.path" :value="c.path">{{ c.path }}</option></select>',
    '     <button v-if="tl.info.installedByApp" class="sta-btn" :disabled="busy" @click="removeTool(tl)">{{ t.removeStorcli }}</button>',
    '     <button v-if="tl.packages.length" class="sta-btn" :class="{primary: !tl.path}" @click="openInstall(tl.id)">{{ tl.path ? t.change : fmt(t.installTool, tl.name) }}</button></div></div>',
    '    <div class="sta-card sta-notice" :class="rootState.cls===\'ok\' ? \'\' : rootState.cls"><span v-html="icon(rootState.cls===\'ok\' ? \'ok\' : \'warn\')"></span><div class="grow"><b>{{ t.helperTitle }}</b> · <span :class="rootState.cls===\'ok\' ? \'sta-muted\' : \'sta-warn-text\'">{{ rootState.text }}</span></div><button class="sta-btn" @click="tab=\'root\'">{{ t.tabRoot }}</button></div>',
    '    <div v-if="beta" class="sta-card"><h3 style="margin-bottom:6px">{{ t.diagTitle }}</h3><p class="sta-muted">{{ t.diagText }}</p>',
    '     <div class="sta-btns" style="align-items:center"><button class="sta-btn primary" @click="diagnostic">{{ t.diag }}</button>',
    '      <label class="sta-check" style="margin-left:12px"><input type="checkbox" v-model="form.history.debug" @change="saveSettings(true)"> {{ t.debugLog }}</label></div></div>',
    '   </template>',
    '  </div>',
    ' </div>',
    // ---- install dialog
    ' <div v-if="inst.open" class="sta-modal" @click.self="closeInstall"><div class="sta-dialog">',
    '  <h2>{{ fmt(t.instTitleX, instTool.name, instTool.vendor) }}</h2>',
    '  <p>{{ instSource===\'upload\' ? fmt(t.instUpload, instTool.name, instTool.vendor, instTool.dir, instPkg.file) : fmt(t.instDownload, instTool.name, instTool.vendor, instTool.dir) }}</p><p><b>{{ fmt(t.instText2X, instTool.vendor) }}</b></p>',
    '  <div v-if="!helperOk" class="sta-card sta-banner warn" style="margin:10px 0"><span v-html="icon(\'warn\')"></span><div class="grow">{{ t.needHelper }}</div></div>',
    '  <div v-for="p in instPackages" :key="p.key" class="sta-radio" :class="{on: inst.key===p.key}" @click="pickPkg(p)"><input type="radio" :checked="inst.key===p.key">',
    '   <div><b>{{ pkgLabel(p) }}</b> <span v-if="p.key===recommendedFor(inst.tool)" class="sta-badge info">{{ t.recommended }}</span>',
    '    <div class="sta-muted sta-small">{{ t[\'pkgn_\'+p.key] || p.notes }}</div><div class="sta-muted sta-small sta-mono" style="word-break:break-all">{{ p.file }} · SHA-256 {{ p.sha256 }}</div></div></div>',
    '  <p class="sta-small"><a :href="instSource===\'upload\' && instPkg.url && instPkg.url.indexOf(\'.\', instPkg.url.lastIndexOf(\'/\')) < 0 ? instPkg.url : instTool.page" target="_blank" rel="noopener">{{ fmt(t.licenceLinkX, instTool.vendor) }}</a></p>',
    '  <div v-if="instSource===\'upload\'" style="margin:8px 0"><div class="sta-small">{{ fmt(t.chooseFile, instTool.vendor, instPkg.file) }}</div>',
    '   <input type="file" :disabled="instRunning" @change="inst.file = $event.target.files[0] || null">',
    '   <div v-if="inst.file && inst.file.name !== instPkg.file" class="sta-small" style="color:#a15c00">{{ fmt(t.wrongName, instPkg.file) }}</div></div>',
    '  <label class="sta-check"><input type="checkbox" v-model="inst.accept" :disabled="instRunning"> <b>{{ fmt(t.instAcceptX, instTool.vendor, instTool.name) }}</b></label>',
    '  <div v-if="inst.status" style="margin-top:10px"><div>{{ instText }}</div><div v-if="inst.status.state===\'downloading\' || inst.status.state===\'uploading\'" class="sta-bar blue"><i :style="{width: instPct+\'%\'}"></i></div>',
    '   <button v-if="inst.status.state===\'error\' && inst.status.error===\'download_failed\' && (instPkg.fetch||\'\').indexOf(\'upload\')>=0" class="sta-btn" style="margin-top:6px" @click="inst.source=\'upload\'; inst.status=null">{{ t.useUpload }}</button></div>',
    '  <div class="sta-btns" style="justify-content:flex-end;margin-top:16px"><button class="sta-btn" @click="closeInstall">{{ instRunning ? t.close : (inst.status && inst.status.state===\'done\' ? (instQueue.length ? fmt(t.nextTool, TOOLS[instQueue[0]].name) : t.close) : t.cancel) }}</button>',
    '   <button class="sta-btn primary" :disabled="!inst.accept || !helperOk || instRunning || !inst.key || (instSource===\'upload\' && !inst.file)" @click="startInstall">{{ t.install }}</button></div>',
    ' </div></div>',
    ' <div v-if="toast" class="sta-toast">{{ toast }}</div>',
    '</div>',
    '</v-app-window></v-app-instance>'
  ].join('\n');

  var LINE_COLORS = ['#0a6fd6', '#c0610f', '#6b4fbb', '#1a8a7a'];

  // the vendors' tools (engine/src/tools.cpp)
  var TOOLS = {
    storcli: { name: 'storcli', vendor: 'Broadcom', dir: '/opt/MegaRAID/storcli', page: 'https://www.broadcom.com/support/download-search?dk=storcli', cards: 'LSI / Broadcom' },
    perccli: { name: 'perccli', vendor: 'Dell', dir: '/opt/MegaRAID/perccli', page: 'https://www.dell.com/support/home/drivers/driversdetails?driverid=mgkfv', cards: 'Dell PERC' },
    ssacli: { name: 'ssacli', vendor: 'HPE', dir: '/opt/smartstorageadmin/ssacli/bin', page: 'https://downloads.linux.hpe.com/SDR/project/mcp/', cards: 'HPE Smart Array' },
    arcconf: { name: 'arcconf', vendor: 'Microchip', dir: '/opt/Arcconf', page: 'https://www.microchip.com/en-us/software-library/arcconf', cards: 'Microchip / Adaptec' },
    cli64: { name: 'cli64', vendor: 'Areca', dir: '/opt/Areca', page: 'https://www.areca.com.tw/support/downloads.html', cards: 'Areca' }
  };

  var Instance = {
    template: TEMPLATE,
    data: function () {
      var lang = dsmLang();
      return {
        lang: lang, t: T[lang], view: 'overview', tab: 'rules', stale: '', uiBuild: UI_BUILD, loaded: false, authError: false, beta: false, serviceRunning: true,
        state: { cards: [], alerts: [], events: [], helper: {}, firmware: [] }, settings: { intervals: { links: 30, temps: 300 }, link: { warn: 50 } },
        form: null, io: { ok: false, prev: null, devs: {}, hist: {} }, cableKinds: ['bp8087', 'bp8643', 'bp8654', 'bp8611', 'fanout', 'jbod'], unit: {}, portCard: '', raidCard: '', selPhy: null, phyRows: [], resolved: [], toast: '', busy: false, copiedText: '',
        inst: { open: false, tool: 'storcli', key: '', source: '', file: null, accept: false, status: null }, instQueue: [], timer: null, instTimer: null, TOOLS: TOOLS,
        chartDays: 1, histRows: {}, histAt: 0, allEvents: false, CHIP_PINS: CHIP_PINS
      };
    },
    computed: {
      cards: function () { return this.state.cards || []; },
      alerts: function () { return this.state.alerts || []; },
      helperOk: function () { return !!(this.state.helper && this.state.helper.ok); },
      storcliInfo: function () { return (this.state.helper && this.state.helper.storcli) || {}; },
      storcliPath: function () { return this.storcliInfo.path || ''; },
      trustedCandidates: function () { return (this.storcliInfo.candidates || []).filter(function (c) { return c.trusted; }); },
      untrustedCandidates: function () { return (this.storcliInfo.candidates || []).filter(function (c) { return !c.trusted; }); },
      packages: function () { return (this.state.helper && this.state.helper.packages) || [
        { key: 'p39', version: '007.3811.0000', size: 55296707, sha256: '8487c1d099b451b2045e0d615cb081cba354891ee663cb30b621f2f51c94a40d' },
        { key: 'p28', version: '007.2703.0000.0000', size: 35305088, sha256: 'c15ef2d5b66f1d5988aa2bc318c49025f248d69058533e02a8f0acc86681cc85' }]; },
      recommendedPkg: function () { return this.recommendedFor('storcli'); },
      toolsInfo: function () { return (this.state.helper && this.state.helper.tools) || {}; },
      // one row per vendor tool the cards need (storcli always, the others when such a card is there)
      toolRows: function () {
        var self = this, t = this.t, need = ['storcli'];
        this.cards.forEach(function (c) { if (c.tool && need.indexOf(c.tool) < 0) need.push(c.tool); });
        return need.map(function (id) {
          var info = id === 'storcli' ? self.storcliInfo : (self.toolsInfo[id] || {}), meta = TOOLS[id];
          var names = self.cards.filter(function (c) { return (c.tool || 'storcli') === id; }).map(function (c) { return shortName(c.name); });
          var path = id === 'storcli' ? self.storcliPath : (info.path || '');
          return { id: id, name: meta.name, vendor: meta.vendor, dir: meta.dir, page: meta.page, info: info, path: path,
            forText: names.length ? f(t.toolFor, names.filter(function (n, i) { return names.indexOf(n) === i; }).join(', ')) : meta.cards,
            packages: self.packages.filter(function (p) { return (p.tool || 'storcli') === id; }) };
        });
      },
      // tools the detected cards need and that are not there yet, in card order
      missingTools: function () {
        var self = this, out = [];
        this.cards.forEach(function (c) {
          var tool = c.tool || 'storcli';
          if (tool === 'perccli' && self.storcliPath) return;
          if (!self.toolReady(c) && c.toolPackage && out.indexOf(tool) < 0) out.push(tool);
        });
        return out;
      },
      instTool: function () { var m = TOOLS[this.inst.tool] || TOOLS.storcli; return m; },
      instPackages: function () { var id = this.inst.tool; return this.packages.filter(function (p) { return (p.tool || 'storcli') === id; }); },
      instPkg: function () { var k = this.inst.key; return this.packages.filter(function (p) { return p.key === k; })[0] || {}; },
      instSource: function () {
        var fetch = this.instPkg.fetch || 'download';
        if (this.inst.source && fetch.indexOf(this.inst.source) >= 0) return this.inst.source;
        return fetch.indexOf('download') >= 0 ? 'download' : 'upload';
      },
      unitName: function () { return 'pkg-storageadapter-root.service'; },
      // the DSM Task Scheduler line, as UPS Insight's: runs `sta root` only if the program matches the fingerprint
      // DSM installed, owned by root, with the package (engine/src/rootcmd.cpp). It checks a root-only copy, the one it runs.
      cmdTask: function () {
        var p = '/var/packages/storageadapter';
        return 'B=' + p + '/target/bin/sta; C=/run/storageadapter-task.sta; cp $B $C && chmod 700 $C && if grep -qx "# sta-sha256: $(sha256sum $C | cut -c1-64)" ' + p +
          '/conf/systemd/' + this.unitName + '; then $C root; else echo "Storage Adapter: the program does not match the package fingerprint"; fi';
      },
      drivers: function () { return (this.state.drivers || []).join(' · ') || this.t.noDriver; },
      // newer firmware or BIOS, counted once per board: both chips of a 9300-16i take the same image
      fwUpdates: function () {
        var group = {}, seen = {};
        this.cards.forEach(function (c) { group[c.id] = c.boardGroup || c.id; });
        (this.state.firmware || []).forEach(function (r) { if (r.state === 'newer') seen[(group[r.card] || r.card) + '/' + r.component] = 1; });
        return Object.keys(seen).length;
      },
      // the root helper: running, and enabled at boot
      rootState: function () {
        if (!this.helperOk) return { cls: 'crit', text: this.t.rootOff };
        if (this.unit.installed && !this.unit.enabled) return { cls: 'warn', text: this.t.rootNoBoot };
        return { cls: 'ok', text: this.t.rootOk };
      },
      nav: function () {
        var self = this, crit = this.alerts.some(function (a) { return a.sev === 'crit'; });
        var newer = this.fwUpdates;
        return ['overview', 'ports', 'raid', 'alerts', 'firmware', 'settings'].map(function (id) {
          var n = { id: id, icon: '<svg viewBox="0 0 24 24">' + ICONS[id] + '</svg>', count: 0, cls: '' };
          if (id === 'alerts' && self.alerts.length) { n.count = self.alerts.length; n.cls = crit ? 'crit' : 'warn'; }
          if (id === 'firmware' && newer) { n.count = newer; n.cls = ''; }
          if (id === 'settings' && self.loaded && self.rootState.cls !== 'ok') { n.count = '!'; n.cls = self.rootState.cls; }
          return n;
        });
      },
      // ---- overview
      tempAlert: function () {
        var a = this.alerts.filter(function (x) { return x.rule === 'temperature' && x.sev === 'crit'; });
        return a.length ? a[0] : null;
      },
      tempLimit: function () { return this.tempAlert ? this.tempAlert.params.crit : null; },
      banner: function () {
        var self = this, t = this.t, al = this.alerts;
        if (!this.cards.length) return null;
        if (this.tempAlert) {
          var a = this.tempAlert, mins = Math.max(1, Math.round((this.state.t - (a.params.critSince || a.since)) / 60));
          return { cls: 'crit', icon: 'warn', title: f(t.overheat, a.cardName, a.params.temp), text: f(t.overheatText, a.params.crit, mins),
            buttons: [{ label: t.editThresholds, go: function () { self.openRules(); } }, { label: t.seeAlerts, primary: true, go: function () { self.go('alerts'); } }] };
        }
        if (!al.length) return { cls: 'ok', icon: 'ok', title: t.allGood, text: f(t.allGoodText, this.settings.intervals.links, Math.round(this.settings.intervals.temps / 60)), buttons: [] };
        var cardsWith = {};
        al.forEach(function (x) { cardsWith[x.cardName] = 1; });
        var names = Object.keys(cardsWith), crit = al.some(function (x) { return x.sev === 'crit'; });
        var kind = '';
        this.cards.forEach(function (c) { if (c.name === names[0]) kind = c.kind === 'hba' ? 'HBA' : 'RAID'; });
        var title = names.length === 1 ? f(t.bannerAlerts, al.length, kind || names[0]) : f(t.bannerAlertsMany, al.length);
        var text = al.map(function (x) { return self.alertSentence(x); }).join(' ');
        var buttons = [], link = al.filter(function (x) { return x.rule === 'link_errors' || x.rule === 'sync_errors'; })[0];
        if (link) buttons.push({ label: f(t.seePort, link.params.phy), go: function () { self.openPortById(link.card, link.params.phy); } });
        buttons.push({ label: t.seeAlerts, primary: true, go: function () { self.go('alerts'); } });
        return { cls: crit ? 'crit' : 'warn', icon: 'warn', title: title, text: text, buttons: buttons };
      },
      setupBanner: function () {
        if (!this.cards.length) return null;
        var self = this, missing = this.cards.filter(function (c) { return !self.toolReady(c); });
        if (!missing.length) return null;
        var c = missing[0];
        if ((c.tool || 'storcli') === 'storcli') return { title: this.t.noStorcli, text: this.t.noStorcliText };
        return { title: f(this.t.noTool, TOOLS[c.tool].name), text: f(this.t.noToolText, TOOLS[c.tool].name, shortName(c.name)) };
      },
      // the figures that matter across every card, under the status line
      kpis: function () {
        var self = this, t = this.t, out = [], b = this.boards;
        if (!b.length) return out;
        var chips = this.cards.length, hba = b.filter(function (x) { return x.kind === 'hba'; }).length;
        out.push({ id: 'cards', label: t.kAdapters, value: b.length,
          sub: chips > b.length ? f(t.kChips, chips) : [hba ? f(t.kHba, hba) : '', b.length - hba ? f(t.kRaid, b.length - hba) : ''].filter(Boolean).join(' · ') });
        var disks = 0, ports = 0, err = 0;
        b.forEach(function (x) { disks += x.disks; ports += x.ports.length; err += x.errPorts; });
        out.push({ id: 'disks', label: t.kDisks, value: disks, sub: err ? f(t.portsErr, err) : f(t.kOnPorts, ports), cls: err ? 'warn' : '',
          go: function () { if (err) { var x = null; b.forEach(function (y) { y.ports.forEach(function (z) { if (!x && z.p.state === 'errors') x = z; }); }); self.openPort(x.c, x.p); } else self.go('ports'); } });
        var hot = null;
        this.cards.forEach(function (c) { if (self.hasTemp(c) && (!hot || c.temp > hot.temp)) hot = c; });
        out.push(hot ? { id: 'temp', label: t.kHottest, value: hot.temp + ' °C', sub: this.cards.length > 1 ? this.cardLabel(hot) : f(t.critAt, hot.tempCrit),
          cls: this.tempCls(hot), tip: f(t.critAt, hot.tempCrit), go: function () { self.openRules(); } }
          : { id: 'temp', label: t.kHottest, value: '—', sub: this.cards.length ? this.tempReason(this.cards[0]).text : '' });
        var rows = this.state.firmware || [], newer = this.fwUpdates, known = rows.some(function (r) { return r.state === 'current' || r.state === 'newer'; });
        out.push({ id: 'fw', label: t.kFirmware, value: newer ? newer : known ? t.upToDate : '—', sub: newer ? t.kFwNew : known ? f(t.lastSearch, this.state.firmwareCheck ? this.when(this.state.firmwareCheck).toLowerCase() : t.never) : t.kFwUnknown,
          cls: newer ? 'info' : '', go: function () { self.go('firmware'); } });
        return out;
      },
      chartEmptyWhy: function () {
        var c = this.cards.filter(function (x) { return !(x.temp !== null && x.temp !== undefined); })[0];
        return c ? this.tempReason(c).text : this.t.noTempWait;
      },
      eventCount: function () { return (this.state.events || []).filter(function (e) { return e.code !== 'ack'; }).length; },
      // one tile per physical board: the two chips of a 9300-16i side by side, their ports in a row
      boards: function () {
        var self = this, t = this.t, groups = [], byKey = {};
        this.cards.forEach(function (c) {
          var k = c.boardGroup || c.id;
          if (!byKey[k]) { byKey[k] = { key: k, cards: [] }; groups.push(byKey[k]); }
          byKey[k].cards.push(c);
        });
        var rank = { crit: 3, warn: 2, info: 1, ok: 0 };
        return groups.map(function (g) {
          var c0 = g.cards[0], multi = g.cards.length > 1, ports = [], off = 0, disks = 0, worst = 'ok';
          g.cards.forEach(function (c) {
            (c.ports || []).forEach(function (p) { ports.push({ key: c.id + '/' + p.phy, label: off + p.phy, p: p, c: c }); });
            off += (c.ports || []).length;
            disks += c.disks || (c.raid && c.raid.pds ? c.raid.pds.length : (c.ports || []).filter(function (p) { return p.state !== 'free'; }).length);
            if ((rank[c.status] || 0) > rank[worst]) worst = c.status;
          });
          var fws = g.cards.map(function (c) { return c.fw || '—'; }).filter(function (v, i, a) { return a.indexOf(v) === i; });
          var bioses = g.cards.map(function (c) { return c.bios || '—'; }).filter(function (v, i, a) { return a.indexOf(v) === i; });
          var aerCard = g.cards.filter(function (c) { return self.aerBad(c); })[0] || c0;
          var ids = g.cards.map(function (c) { return c.id; }), newer = (self.state.firmware || []).filter(function (r) { return ids.indexOf(r.card) >= 0 && r.state === 'newer' && r.latest; });
          var fwRow = newer.filter(function (r) { return r.component === 'firmware'; })[0], biosRow = newer.filter(function (r) { return r.component === 'bios'; })[0];
          var fwNew = fwRow ? f(t.fwAvail, fwRow.latest) : biosRow ? f(t.biosAvail, biosRow.latest) : '';
          // one row per chip, one group per connector: the grid follows the board
          var chips = [], start = 0;
          g.cards.forEach(function (c, ci) {
            var mine = ports.slice(start, start + (c.ports || []).length), groups = [];
            start += mine.length;
            if (c.connectors && c.connectors.length && !c.portsFromPd) {
              c.connectors.forEach(function (k) {
                var gp = mine.filter(function (x) { return k.phys.indexOf(x.p.phy) >= 0; });
                if (gp.length) groups.push({ key: k.name, name: k.name, ports: gp });
              });
            }
            if (!groups.length) for (var i = 0; i < mine.length; i += 4) groups.push({ key: 'g' + i, name: '', ports: mine.slice(i, i + 4) });
            if (groups.length) chips.push({ key: c.id, n: ci + 1, groups: groups });
          });
          ports.forEach(function (x) { x.tip = self.portTip(x.c, x.p, x.label); });
          return { key: g.key, cards: g.cards, kind: c0.kind, status: worst, ports: ports, disks: disks, fw: fws.join(' / '), fwMismatch: fws.length > 1, bios: bioses.join(' / '), biosMismatch: bioses.length > 1, aerCard: aerCard,
            errPorts: ports.filter(function (x) { return x.p.state === 'errors'; }).length, fwNew: fwNew, chips: chips,
            name: multi ? c0.board : c0.name, sub: multi ? f(t.boardSub, g.cards.length, self.cardSub(c0)) : self.cardSub(c0) };
        });
      },
      rangeLabel: function () { return this.chartDays === 1 ? this.t.r24 : this.chartDays === 7 ? this.t.r7 : this.t.r30; },
      tempChart: function () {
        var days = this.chartDays, span = days * 86400, now = this.state.t || Date.now() / 1000, from = now - span, self = this;
        var series = function (c) { return days === 1 ? (c.temps24h || []) : (self.histRows[c.id] || []); };
        var all = [];
        this.cards.forEach(function (c) { series(c).forEach(function (p) { all.push(p[1]); }); });
        if (this.tempLimit) all.push(this.tempLimit);
        var lo = 30, hi = 90;
        if (all.length) {
          var mn = Math.min.apply(null, all), mx = Math.max.apply(null, all);
          lo = Math.floor((mn - 10) / 10) * 10; hi = Math.ceil((mx + 5) / 10) * 10;
          if (hi - lo < 40) lo = hi - 60;
          lo = Math.max(0, lo);
        }
        var top = 14, bottom = 262, X = function (t) { return 40 + (t - from) / span * 480; }, Y = function (v) { return bottom - (v - lo) / (hi - lo) * (bottom - top); };
        var step = (hi - lo) <= 40 ? 10 : 20, grid = [];
        lo = Math.floor(lo / step) * step; hi = Math.ceil(hi / step) * step;
        for (var v = hi, i = 0; v >= lo; v -= step, i++) grid.push({ y: Y(v), label: v + (i === 0 ? ' °C' : '') });
        var lines = this.cards.map(function (c) {
          var pts = series(c).filter(function (p) { return p[0] >= from; }), bucket = 1800 * days;
          // smooth: one point per 30 min over 24 h (average), like the mock-up; wider over 7 and 30 days
          var buckets = {};
          pts.forEach(function (p) { var k = Math.floor((p[0] - from) / bucket); (buckets[k] = buckets[k] || []).push(p[1]); });
          var keys = Object.keys(buckets).map(Number).sort(function (a, b) { return a - b; });
          return keys.map(function (k, j) {
            var b = buckets[k], avg = b.reduce(function (s, x) { return s + x; }, 0) / b.length;
            return (j ? 'L' : 'M') + X(from + k * bucket + bucket / 2).toFixed(1) + ' ' + Y(avg).toFixed(1);
          }).join(' ');
        });
        return { grid: grid, lines: lines, empty: !lines.some(Boolean), limitY: this.tempLimit ? Y(this.tempLimit) : null,
          l0: days === 1 ? this.t.h24 : f(this.t.dAgo, days), l1: days === 1 ? this.t.h12 : f(this.t.dAgo, String(days / 2).replace('.', this.lang === 'fre' ? ',' : '.')) };
      },
      recentEvents: function () {
        var self = this;
        return (this.state.events || []).slice().reverse().filter(function (e) { return e.code !== 'ack'; }).slice(0, this.allEvents ? 200 : 6).map(function (e) {
          return { cls: e.sev === 'ok' ? 'ok' : e.sev === 'info' ? 'info' : e.sev, text: self.eventText(e), when: self.when(e.t) };
        });
      },
      // ---- ports
      pc: function () {
        var id = this.portCard, c = null;
        this.cards.forEach(function (x) { if (x.id === id) c = x; });
        return c || this.cards[0] || null;
      },
      chartPhy: function () {
        if (this.selPhy !== null) return this.selPhy;
        return this.diagnosis.phy !== null ? this.diagnosis.phy : 0;
      },
      diagnosis: function () {
        var t = this.t, c = this.pc;
        var none = { title: t.diagNone, text: t.diagNoneText, phy: this.selPhy, icon: 'ok', cls: '' };
        if (!c) return none;
        var bad = c.ports.filter(function (p) { return p.state === 'errors'; });
        if (!bad.length) return none;
        var conns = {};
        bad.forEach(function (p) { conns['C' + Math.floor(p.phy / 4)] = 1; });
        var cn = Object.keys(conns);
        if (cn.length > 1) return { title: t.diagCard, text: t.diagCardText, phy: bad[0].phy, icon: 'warn', cls: 'warn' };
        if (bad.length > 1) return { title: f(t.diagConnector, cn[0]), text: f(t.diagConnectorText, cn[0]), phy: bad[0].phy, icon: 'warn', cls: 'warn' };
        return { title: f(t.diagCable, bad[0].phy), text: f(t.diagCableText, bad[0].phy, cn[0]), phy: bad[0].phy, icon: 'warn', cls: 'warn' };
      },
      phyBars: function () {
        var days = {}, now = new Date(), order = [];
        for (var i = 6; i >= 0; i--) { var d = new Date(now.getTime() - i * 86400000); var k = d.toDateString(); days[k] = 0; order.push({ k: k, label: d.getDate() }); }
        this.phyRows.forEach(function (r) { var k = new Date(r[0] * 1000).toDateString(); if (k in days) days[k] += r[1]; });
        var vals = order.map(function (o) { return days[o.k]; }), max = Math.max.apply(null, vals.concat([1]));
        var w = 400 / 7;
        return order.map(function (o, i) {
          var h = vals[i] / max * 140;
          return { x: i * w + 8, w: w - 16, h: Math.max(vals[i] ? 3 : 0, h), y: 150 - Math.max(vals[i] ? 3 : 0, h), label: o.label };
        });
      },
      // ---- raid
      raidCards: function () { return this.cards.filter(function (c) { return c.kind === 'raid'; }); },
      rc: function () {
        var id = this.raidCard, c = null;
        this.raidCards.forEach(function (x) { if (x.id === id) c = x; });
        return c || this.raidCards[0] || null;
      },
      cv: function () { return this.rc && this.rc.raid && this.rc.raid.cv && this.rc.raid.cv.state ? this.rc.raid.cv : null; },
      cvOk: function () { var s = String(this.cv && this.cv.state || '').toLowerCase(); return s === 'optimal' || s === 'ready'; },
      patrol: function () { return (this.rc && this.rc.raid && this.rc.raid.bg && this.rc.raid.bg.patrol) || { active: false }; },
      patrolSub: function () {
        var bg = (this.rc && this.rc.raid && this.rc.raid.bg) || {}, parts = [];
        if (bg.patrolRate) parts.push(f(this.t.priority, bg.patrolRate));
        if (!this.patrol.active && bg.patrolNext) parts.push(f(this.t.nextAt, bg.patrolNext));
        if (bg.patrolMode) parts.unshift(bg.patrolMode);
        if (bg.patrolRuns) parts.push(f(this.t.runsN, bg.patrolRuns));
        return parts.join(' · ');
      },
      ccSub: function () {
        var bg = (this.rc && this.rc.raid && this.rc.raid.bg) || {}, parts = [];
        if (bg.ccMode) parts.push(this.modeIsOff('ccMode') ? this.t.modeOff : bg.ccMode);
        if (bg.ccNext && !this.modeIsOff('ccMode')) parts.push(f(this.t.nextShort, bg.ccNext));
        if (bg.ccRuns) parts.push(f(this.t.runsN, bg.ccRuns));
        return parts.join(' · ');
      },
      // no patrol read and no scheduled consistency check: latent bad sectors stay hidden
      maintOff: function () { return this.modeIsOff('patrolMode') && this.modeIsOff('ccMode'); },
      lastCc: function () {
        var rc = this.rc, ev = (this.state.events || []).filter(function (e) { return e.code === 'cc_done' && rc && e.card === rc.id; }).pop();
        if (ev) return dayText(ev.t, this.lang) + ' · ' + (ev.params && ev.params.errors ? ev.params.errors : this.t.noErrors);
        var bg = (rc && rc.raid && rc.raid.bg) || {};
        return bg.ccLast || '—';
      },
      // ---- alerts
      alertList: function () {
        var self = this;
        return this.alerts.slice().sort(function (a, b) { return (b.sev === 'crit') - (a.sev === 'crit') || a.since - b.since; }).map(function (a) {
          var x = self.alertText(a);
          return { id: a.id, sev: a.sev, ack: a.ack, title: x.title, text: x.text, action: x.action,
            sinceText: (a.rule === 'ctl_reset' ? f(self.t.on, self.whenLong(a.params.at || a.since)) : f(self.t.since, self.whenLong(a.since))), raw: a };
        });
      },
      resolvedRows: function () {
        var self = this;
        return this.resolved.slice().reverse().map(function (r) {
          return { id: r.id + r.end, start: self.when(r.since), sev: r.sev === 'ok' ? 'info' : r.sev, card: shortName(r.cardName), problem: self.problemText(r), duration: dur(r.duration, self.lang) };
        });
      },
      // ---- firmware
      firmwareRows: function () { return this.state.firmware || []; },
      fwMain: function () {
        var rows = this.firmwareRows.filter(function (r) { return r.component === 'firmware'; });
        return rows.filter(function (r) { return r.state === 'newer'; })[0] || rows.filter(function (r) { return r.latest; })[0] || null;
      },
      fwWhy: function () {
        var r = this.fwMain;
        if (!r) return '';
        var txt = r.notes ? (r.notes[this.lang] || r.notes.enu || '') : '';
        var c = null;
        this.cards.forEach(function (x) { if (x.id === r.card) c = x; });
        if (r.state === 'newer' && r.fixesSataResets && c && c.sataDisks) {
          txt += f(this.t.concerned, c.sataDisks);
          var reset = (this.state.events || []).filter(function (e) { return e.code === 'ctl_reset' && e.card === r.card; }).pop();
          var al = this.alerts.filter(function (a) { return a.rule === 'ctl_reset' && a.card === r.card; })[0];
          var at = reset ? reset.t : al ? al.since : 0;
          txt += at ? f(this.t.concernedReset, dayText(at, this.lang)).replace(/\.\.$/, '.') : '.';
        }
        return txt;
      },
      // ---- settings
      ruleRows: function () {
        var t = this.t, s = this.form || this.settings;
        var sev = { card_missing: 'crit', vd_degraded: 'crit', pd_failed: 'crit', pd_health: 'warn', pd_temp: 'warn', enclosure: 'warn', ctl_reset: 'warn', link_errors: 'warn', sync_errors: 'warn', pcie_reduced: 'warn', pcie_errors: 'crit', pcie_corrected: 'warn', cache_protection: 'warn', mem_errors: 'warn', spare_used: 'warn', foreign_config: 'warn', ctl_status: 'warn', ctl_event: 'crit', temperature: 'crit' };
        return Object.keys(sev).map(function (id) {
          var trig = t['t_' + id];
          if (id === 'link_errors') trig = f(trig, s.link.warn, s.link.crit);
          if (id === 'sync_errors') trig = f(trig, s.sync.warn, s.sync.crit);
          if (id === 'pd_temp') trig = f(trig, (s.disks || {}).warn || 55, (s.disks || {}).crit || 60);
          return { id: id, name: t['i_' + id], sev: sev[id], trigger: trig };
        });
      },
      sourceRows: function () {
        var t = this.t, iv = this.settings.intervals;
        return [[t.m_ports, '/sys/class/sas_phy', t.c_hba, iv.links + ' s'], [t.m_pcie, '/sys/bus/pci/devices', t.c_all, iv.links + ' s'],
          [t.m_temp, 'storcli /cX show temperature', t.c_sas3, f(t.f_temp, Math.round(iv.temps / 60), Math.round(iv.tempsAlert / 60))],
          [t.m_raid, 'storcli /cX show all J', t.c_mr, f(t.f_raid, Math.round(iv.raid / 3600))], [t.m_sas2, 'lsiutil', t.c_sas2, t.f_later],
          [t.m_events, t.kernelLog, t.c_all, t.f_cont], [t.m_aer, t.aerSrc, t.c_all, iv.links + ' s'],
          [t.m_ctlLog, 'storcli /cX show events', t.c_mr, f(t.f_raid, Math.round(iv.raid / 3600))],
          [t.m_vendor, 'ssacli · arcconf · cli64', t.c_vendor, f(t.f_raid, Math.round(iv.raid / 3600))],
          [t.m_smart, 'smartctl -d megaraid,N · -d cciss,N', t.c_smart, f(t.f_raid, Math.round(iv.raid / 3600))],
          [t.m_encl, 'storcli /cX/eall · /sys/class/enclosure', t.c_encl, iv.links + ' s · ' + f(t.f_raid, Math.round(iv.raid / 3600))]];
      },
      projectRows: function () {
        var t = this.t;
        return [['Unraid-HBAviewer', t.os_hba, 'MIT'], ['megaraid-dashboard', t.os_mrd, 'MIT'], ['smart-ui', t.os_smart, 'MIT'], ['sasutils', t.os_sasutils, 'Apache 2.0'],
          ['node-exporter scripts', t.os_node, 'Apache 2.0'], ['check_lsi_raid', t.os_lsi, 'GPL 3.0'], ['XZ Embedded', t.os_xz, '0BSD'], ['SynoCommunity spksrc', t.os_spksrc, 'BSD-3-Clause']];
      },
      instRunning: function () { var s = this.inst.status && this.inst.status.state; return s === 'starting' || s === 'uploading' || s === 'downloading' || s === 'verifying' || s === 'extracting'; },
      instPct: function () { var s = this.inst.status || {}; return s.total ? Math.min(100, Math.round(100 * (s.bytes || 0) / s.total)) : 0; },
      instText: function () {
        var s = this.inst.status || {}, t = this.t;
        if (s.state === 'downloading') return f(t.inst_downloading, s.total ? this.instPct + ' %' : Math.round((s.bytes || 0) / 1e6) + ' MB', this.instTool.vendor);
        if (s.state === 'uploading') return f(t.inst_uploading, this.instPct + ' %');
        if (s.state === 'done') return f(t.inst_done, s.version, s.path, this.instTool.name);
        if (s.state === 'error') return f(t.inst_error, f(t['err_' + s.error] || s.error, s.detail || ''));
        return t['inst_' + s.state] || '';
      }
    },
    watch: {
      view: function (v) { if (v === 'alerts') this.loadAlerts(); if (v === 'ports') this.loadPhy(); this.refit(true); },
      tab: function () { this.refit(true); },
      portCard: function () { this.selPhy = null; this.loadPhy(); },
      chartPhy: function () { this.loadPhy(); }
    },
    mounted: function () {
      var self = this;
      this.load();
      this.timer = setInterval(function () { self.load(); }, 10000);
      this.$nextTick(function () { self.fit(); });
      window.addEventListener('resize', this.fit);
      // the DSM window is resized or maximised without any browser resize event: follow its body
      var check = function () { if (self.roTarget && self.roTarget.clientHeight !== self.ancH) self.fit(); };
      if (window.ResizeObserver) this.ro = new ResizeObserver(check);
      this.fitTimer = setInterval(check, 1000);   // fallback: one height read per second
      this.ioTimer = setInterval(function () { self.pollIo(); }, 2000);   // bandwidth in use, live
      this.pollIo();
    },
    beforeDestroy: function () {
      clearInterval(this.timer); clearInterval(this.instTimer); window.removeEventListener('resize', this.fit);
      if (this.ro) this.ro.disconnect();
      clearInterval(this.fitTimer); clearInterval(this.ioTimer);
    },
    methods: {
      fmt: f, num: function (n) { return num(n, this.lang); }, shortName: shortName, raidPretty: raidPretty,
      sizeText: function (s) { return sizeText(s, this.lang); }, diskName: function (d) { return diskName(d, this.lang); },
      when: function (t) { return when(t, this.lang, this.t); }, whenLong: function (t) { return whenLong(t, this.lang); },
      icon: function (n, cls) { return ico(n, cls); }, art: function (n, cls) { return art(n, cls); }, vendorLogo: vendorLogo, connArt: connArt,
      cableKey: function (c, k) { return c.id + '|' + k.name; },
      cableChoice: function (c, k) { var m = (this.settings && this.settings.cables) || {}; return m[this.cableKey(c, k)] || ''; },
      farEnd: function (c, k) {
        var t = this.t, type = (k && k.type) || '', user = this.cableChoice(c, k);
        var e = (c.enclosures || []).filter(function (x) { return !x.virtual; })[0];
        var model = e && e.prodId ? ' ' + e.prodId : '';
        if (user) {
          var n = (/^bp(\d+)$/.exec(user) || [])[1];
          if (n) return { kind: user, name: f(t.wBackplaneType, t.cableNames[user]) + model, sub: t.wByYou };
          return { kind: user, name: user === 'jbod' ? t.wJbod : t.wFanout, sub: t.wByYou };
        }
        if (/8644|8088/.test(type)) return { kind: 'jbod', name: t.wJbod, sub: t.wJbodSub };
        if (e || (c.bays || []).length) return { kind: 'backplane', name: model ? f(t.wBackplane, model.trim()) : t.wBackplaneAny, sub: t.wBackplaneSub };
        return { kind: 'fanout', name: t.wFanout, sub: t.wFanoutSub, guess: true };
      },
      farArt: function (c, k) { return farArt(this.farEnd(c, k).kind); },
      setCable: function (c, k, v) {
        if (!this.form) return;
        var m = Object.assign({}, this.form.cables || {});
        if (v) m[this.cableKey(c, k)] = v; else delete m[this.cableKey(c, k)];
        this.$set(this.form, 'cables', m);
        this.saveSettings(true);
      }, lineColor: function (i) { return LINE_COLORS[i % LINE_COLORS.length]; },
      go: function (v) { this.view = v; },
      load: function () {
        var self = this;
        return api('GET', 'm=state').then(function (j) {
          if (j.httpStatus === 401 || j.httpStatus === 403) { self.authError = true; return; }
          if (!j.ok) return;
          self.beta = j.beta; self.serviceRunning = j.serviceRunning; self.unit = j.unit || {};
          self.stale = j.package && UI_BUILD.charAt(0) !== '@' && j.package !== UI_BUILD ? j.package : '';
          self.settings = j.settings;
          if (!self.form) self.form = JSON.parse(JSON.stringify(j.settings));
          var st = j.state || {};
          st.cards = st.cards || []; st.alerts = st.alerts || []; st.events = st.events || []; st.helper = st.helper || {}; st.firmware = st.firmware || [];
          self.state = st;
          if (!self.portCard && st.cards.length) {
            var hba = st.cards.filter(function (c) { return !c.portsFromPd; })[0];
            self.portCard = (hba || st.cards[0]).id;
          }
          if (!self.raidCard) { var rcd = st.cards.filter(function (c) { return c.kind === 'raid'; })[0]; if (rcd) self.raidCard = rcd.id; }
          self.loaded = true;
          if (self.chartDays > 1 && Date.now() - self.histAt > 300000) self.setRange(self.chartDays);
        });
      },
      loadAlerts: function () { var self = this; api('GET', 'm=alerts').then(function (j) { if (j.ok) self.resolved = j.resolved || []; }); },
      loadPhy: function () {
        var self = this, c = this.pc;
        if (!c || c.portsFromPd) { this.phyRows = []; return; }
        api('GET', 'm=phyhours&days=7&card=' + encodeURIComponent(c.id) + '&phy=' + this.chartPhy).then(function (j) { if (j.ok) self.phyRows = j.rows || []; });
      },
      say: function (msg) { var self = this; this.toast = msg; setTimeout(function () { if (self.toast === msg) self.toast = ''; }, 3500); },
      // ---- texts
      cardSub: function (c) {
        var chip = c.chip || this.t.chipUnknown;
        if (c.kind === 'hba') return f(this.t.hbaSub, chip, c.mode || 'IT');
        var mem = (c.storcli && c.storcli.memory) || '';
        var m = /(\d+)\s*MB/.exec(mem), cache = m ? (+m[1] >= 1024 ? (+m[1] / 1024) + (this.lang === 'fre' ? ' Go' : ' GB') : m[1] + (this.lang === 'fre' ? ' Mo' : ' MB')) : '?';
        return f(this.t.raidSub, chip, cache);
      },
      statusCls: function (c) { return c.status === 'crit' ? 'crit' : c.status === 'warn' ? 'warn' : 'ok'; },
      statusText: function (c) { return c.status === 'crit' ? this.t.stCrit : c.status === 'warn' ? this.t.stWarn : this.t.stOk; },
      // the chip's name, else the board's model number (ARC-1883, 3154-8i), else what it is
      chipModel: function (c) {
        if (c.chip) return c.chip;
        var w = shortName(c.board || c.name).replace(/ \(\d\/\d\)$/, '').split(' ').pop() || '';
        return /\d/.test(w) ? w : (c.kind === 'hba' ? 'HBA' : 'RAID');
      },
      thermoY: function (c) { return 18 - Math.max(0, Math.min(1, c.temp / 100)) * 14; },
      // last 24 h as a small line under the bar, one point per 30 min
      spark: function (c) {
        var pts = c.temps24h || [];
        if (pts.length < 3) return null;
        var t1 = pts[pts.length - 1][0], t0 = t1 - 86400, b = {}, keys;
        pts.forEach(function (p) { if (p[0] >= t0) { var k = Math.floor((p[0] - t0) / 1800); (b[k] = b[k] || []).push(p[1]); } });
        keys = Object.keys(b).map(Number).sort(function (x, y) { return x - y; });
        if (keys.length < 2) return null;
        var vals = keys.map(function (k) { return b[k].reduce(function (s, x) { return s + x; }, 0) / b[k].length; });
        var lo = Math.min.apply(null, vals), hi = Math.max.apply(null, vals);
        if (hi - lo < 6) { var m = (hi + lo) / 2; lo = m - 3; hi = m + 3; }
        var X = function (k) { return (k / 48 * 100).toFixed(1); }, Y = function (v) { return (20 - (v - lo) / (hi - lo) * 18).toFixed(1); };
        var line = keys.map(function (k, i) { return (i ? 'L' : 'M') + X(k) + ' ' + Y(vals[i]); }).join(' ');
        return { line: line, area: line + ' L' + X(keys[keys.length - 1]) + ' 22 L' + X(keys[0]) + ' 22 Z' };
      },
      hasTemp: function (c) { return c.temp !== null && c.temp !== undefined; },
      cardLabel: function (c) {   // "9300-16i chip 2" when a board has two chips, else the short name
        var same = this.cards.filter(function (x) { return x.boardGroup && x.boardGroup === c.boardGroup; });
        return same.length > 1 ? shortName(c.board || c.name).replace(/ \(\d\/\d\)$/, '') + ' · ' + f(this.t.chipN, same.indexOf(c) + 1) : shortName(c.name);
      },
      // why a card shows no temperature, and where to fix it
      tempReason: function (c) {
        var self = this;
        if (!this.helperOk) return { text: this.t.tempNeedsHelper, go: function () { self.openRoot(); } };
        if (!this.toolReady(c)) return { text: f(this.t.needTool, (TOOLS[c.tool || 'storcli'] || TOOLS.storcli).name), go: function () { self.openSources(); } };
        return { text: this.t.notReported };
      },
      tempRange: function (c) {
        var v = (c.temps24h || []).map(function (p) { return p[1]; });
        if (v.length < 2) return this.t.range24None;
        return f(this.t.range24, Math.min.apply(null, v), Math.max.apply(null, v));
      },
      // "Normal" only when we can actually see the card: no temperature and no tool means partial data
      boardBadge: function (b) {
        var self = this;
        if (b.status === 'crit' || b.status === 'warn') return { cls: b.status, text: this.statusText(b), tip: '' };
        var blind = b.cards.filter(function (c) { return !self.hasTemp(c) && (!self.helperOk || !self.toolReady(c)); })[0];
        if (blind) return { cls: 'partial', text: this.t.stPartial, tip: f(this.t.partialTip, this.tempReason(blind).text) };
        return { cls: 'ok', text: this.t.stOk, tip: '' };
      },
      portTip: function (c, p, label) {
        var t = this.t, bits = [f(t.port, label)];
        if (p.connector) bits.push(f(t.connector, p.connector));
        if (p.disk) bits.push(this.diskName(p.disk) + (p.disk.dev ? ' (' + p.disk.dev + ')' : ''));
        if (p.linked) bits.push(this.rateText(p.rate));
        bits.push(this.portStateText(p));
        return bits.filter(function (x) { return x && x !== '—'; }).join(' · ');
      },
      tick: function (frac) {   // threshold mark across the gauge arc
        var cx = 62, cy = 54, a = (150 + Math.min(1, Math.max(0, frac)) * 240) * Math.PI / 180, c = Math.cos(a), s = Math.sin(a);
        return 'M' + (cx + 35 * c).toFixed(2) + ' ' + (cy + 35 * s).toFixed(2) + ' L' + (cx + 53 * c).toFixed(2) + ' ' + (cy + 53 * s).toFixed(2);
      },
      tempCls: function (c) { return c.temp >= c.tempCrit ? 'crit' : c.temp >= c.tempWarn ? 'warn' : ''; },
      arc: function (frac) {   // gauge: 240° arc, opening at the bottom
        var cx = 62, cy = 54, r = 44, a0 = 150 * Math.PI / 180, a1 = a0 + Math.max(0.001, frac) * 240 * Math.PI / 180;
        var x0 = cx + r * Math.cos(a0), y0 = cy + r * Math.sin(a0), x1 = cx + r * Math.cos(a1), y1 = cy + r * Math.sin(a1);
        return 'M' + x0.toFixed(2) + ' ' + y0.toFixed(2) + ' A' + r + ' ' + r + ' 0 ' + (frac * 240 > 180 ? 1 : 0) + ' 1 ' + x1.toFixed(2) + ' ' + y1.toFixed(2);
      },
      bwText: function (g, w) {
        var v = (LANE_GBS[g] || 0) * (w || 0);
        return v ? f(this.t.pcieBwT, (Math.round(v * 10) / 10).toFixed(1).replace('.', this.lang === 'fre' ? ',' : '.')) : '';
      },
      linkText: function (g, w) { return g ? 'PCIe ' + genText(g) + ' ×' + w : '—'; },
      pcieText: function (c) {
        var l = c.pcie || {};
        if (!l.gen) return '—';
        return genText(l.gen) + ' ×' + l.width + ' · ' + this.bwText(l.gen, l.width);
      },
      // is it the most the card and the motherboard allow?
      pcieNote: function (c) {
        var l = c.pcie || {}, t = this.t;
        if (!l.gen) return null;
        var bg = l.bestGen || l.maxGen, bw = l.bestWidth || l.maxWidth;
        if (l.reduced) return { cls: 'sta-warn-text', text: f(t.pcieBelow, genText(bg), bw), advice: t.pcieBelowAdvice };
        if (l.portLimits) return { cls: 'sta-warn-text', text: f(t.pcieSlotLimit, genText(l.maxGen), l.maxWidth), advice: t.pcieSlotAdvice };
        return { cls: 'sta-muted', text: l.portMaxGen ? t.pcieAtMaxBoth : t.pcieAtMax, advice: '' };
      },
      // what all the disks of a board can ask of the PCIe link at once (scrub, rebuild, parity check), against what the link carries
      diskDemand: function (b) {
        var l = (b.aerCard && b.aerCard.pcie) || {}, t = this.t;
        if (!l.gen || !l.width) return null;
        // typical sequential maximum per drive, GB/s: a hard disk is limited by its platters, an SSD by its interface
        var PER = { hdd: 0.28, unknown: 0.28, sataSsd: 0.55, sasSsd: 1.1, nvme: 3.5 }, n = { hdd: 0, unknown: 0, sataSsd: 0, sasSsd: 0, nvme: 0 }, gbs = { hdd: 0, unknown: 0, sataSsd: 0, sasSsd: 0, nvme: 0 };
        b.cards.forEach(function (c) {
          if (c.drives) Object.keys(c.drives).forEach(function (k) { if (k in n) { n[k] += c.drives[k]; gbs[k] += c.drives[k] * PER[k]; } });
          else ((c.raid && c.raid.pds) || []).forEach(function (p) {
            var med = String(p.med || ''), intf = String(p.intf || '');
            var k = /nvme/i.test(intf) ? 'nvme' : /ssd/i.test(med) ? (/sas/i.test(intf) ? 'sasSsd' : 'sataSsd') : med ? 'hdd' : 'unknown';
            var line = parseFloat(String(p.speed || '').replace(',', '.'));   // the drive's own link, "6.0Gb/s": an SSD cannot pass it
            n[k]++;
            gbs[k] += line > 0 && k !== 'nvme' ? Math.min(PER[k], line * 0.0917) : PER[k];
          });
        });
        var self = this, gb = function (v) { return f(t.pcieBwT, (Math.round(v * 10) / 10).toFixed(1).replace('.', self.lang === 'fre' ? ',' : '.')).replace('≈ ', ''); };
        var total = 0, mix = [];
        Object.keys(n).forEach(function (k) { total += gbs[k]; });
        if (n.hdd + n.unknown) mix.push(f(t.dmHdd, n.hdd + n.unknown) + ' ' + gb(gbs.hdd + gbs.unknown));
        if (n.sataSsd) mix.push(f(t.dmSataSsd, n.sataSsd) + ' ' + gb(gbs.sataSsd));
        if (n.sasSsd) mix.push(f(t.dmSasSsd, n.sasSsd) + ' ' + gb(gbs.sasSsd));
        if (n.nvme) mix.push(f(t.dmNvme, n.nvme) + ' ' + gb(gbs.nvme));
        if (!total) return null;
        var link = LANE_GBS[l.gen] * l.width, card = LANE_GBS[l.maxGen || l.gen] * (l.maxWidth || l.width), r = total / link;
        var level = r <= 0.7 ? 'ok' : r <= 1 ? 'near' : 'over';
        var text = f(level === 'ok' ? t.dmOk : level === 'near' ? t.dmNear : t.dmOver, gb(total), gb(link), Math.round(r * 100));
        if (level !== 'ok' && l.portLimits && card > link) text += ' ' + f(t.dmSlotHint, gb(card));
        return { mix: mix.join(' · ') + (mix.length > 1 ? ' ≈ ' + gb(total) : ''), pct: Math.min(100, r * 100).toFixed(1), over: r > 1, level: level,
          badge: level === 'ok' ? 'ok' : 'warn', verdict: level === 'ok' ? t.dmVOk : level === 'near' ? t.dmVNear : t.dmVOver, text: text, linkText: gb(link) };
      },
      // the slot drawing: lanes scaled to the physical slot (or the widest known end), wired lanes outlined, negotiated lanes lit
      pcieView: function (c) {
        var l = c.pcie || {}, t = this.t;
        var wired = l.slotWidth || l.portMaxWidth || 0, phys = l.slotSize || 0;
        var n = Math.max(phys, wired, l.maxWidth || 0, l.width || 0, 1);
        n = [1, 2, 4, 8, 16, 32].filter(function (x) { return x >= n; })[0] || n;
        var x0 = 30, end = 398, w = (end - 4 - x0) / n, cells = [], vcls = l.reduced || l.portLimits ? 'warn' : 'ok';
        for (var i = 0; i < n; i++) {
          var cls = i < (l.width || 0) ? 'on ' + vcls : (wired && i >= wired) || (!wired && i >= (l.maxWidth || n)) ? 'nowire' : 'off';
          cells.push({ x: (x0 + i * w + 1).toFixed(1), w: Math.max(1, w - 2).toFixed(1), cls: cls });
        }
        var ticks = [1, 4, 8, 16, 32].filter(function (k) { return k <= n && (k === n || k === l.width || k === wired || k === l.maxWidth || k === 1); })
          .map(function (k) { return { label: 'x' + k, x: (x0 + k * w - w / 2).toFixed(1) }; });
        var note = this.pcieNote(c) || {};
        return {
          cells: cells, ticks: ticks, x0: x0, end: end, notch: 16, card: l.maxWidth, cardX: l.maxWidth ? Math.round(x0 + Math.min(l.maxWidth, n) * w - 2) : 0,
          slot: phys ? 'x' + phys : '—', slotName: l.slotName || '', wired: wired ? 'x' + wired : '—',
          wiredGen: (l.slotGen || l.portMaxGen) ? 'PCIe ' + genText(l.slotGen || l.portMaxGen) : '',
          link: genText(l.gen) + ' ×' + l.width, bw: this.bwText(l.gen, l.width),
          cardMax: genText(l.maxGen) + ' ×' + l.maxWidth, cardBw: this.bwText(l.maxGen, l.maxWidth),
          vcls: vcls, verdict: l.reduced ? t.vLow : l.portLimits ? t.vSlot : t.vMax, advice: note.advice
        };
      },
      // what the slot can physically take: the BIOS's size and wired lanes, else the motherboard port's capability
      slotLine: function (c) {
        var l = c.pcie || {}, t = this.t, bits = [];
        if (l.slotSize || l.slotWidth) {
          bits.push(f(t.slotLine, l.slotName ? l.slotName + ' ' : '', l.slotSize || '?', l.slotWidth || '?'));
          var g = l.slotGen || l.portMaxGen;
          if (g) bits.push('PCIe ' + genText(g));
        } else if (l.portMaxGen) bits.push(f(t.portLine, genText(l.portMaxGen), l.portMaxWidth, this.bwText(l.portMaxGen, l.portMaxWidth)));
        return bits.join(' · ');
      },
      slotSub: function (l) {
        if (!l.slotSize && !l.slotWidth) return l.slotName ? '' : this.t.pcieNoBios;
        return f(this.t.pcieSlotSize, l.slotSize || '?', l.slotWidth || '?') + (l.slotGen ? ' · PCIe ' + genText(l.slotGen) : '');
      },
      pcieTip: function (c) {
        var l = c.pcie || {}, t = this.t, out = [], sep = this.lang === 'fre' ? ' : ' : ': ';
        if (!l.gen) return '';
        out.push(t.pcieNegotiated + sep + this.linkText(l.gen, l.width) + ' (' + this.bwText(l.gen, l.width) + ')');
        out.push(t.pcieCardCap + sep + this.linkText(l.maxGen, l.maxWidth));
        out.push(t.pciePort + sep + (l.portMaxGen ? this.linkText(l.portMaxGen, l.portMaxWidth) : t.pcieUnknown));
        if (l.slotName || l.slotSize) out.push(t.pcieSlot + sep + [l.slotName, this.slotSub(l)].filter(Boolean).join(' · '));
        return out.join('\n');
      },
      aerBad: function (c) {
        return this.alerts.some(function (a) { return a.card === c.id && (a.rule === 'pcie_errors' || a.rule === 'pcie_corrected'); });
      },
      aerText: function (c) {
        var a = (c.pcie || {}).aer, t = this.t;
        if (!a) return '';
        if (this.alerts.some(function (x) { return x.card === c.id && x.rule === 'pcie_errors'; })) return t.aerUnc;
        if (a.corRate) return f(t.aerCor, a.corRate);
        if (a.uncSinceBoot) return t.aerBoot;
        return t.aerNone;
      },
      arraysText: function (c) {
        var v = (c.raid && c.raid.vds) || [];
        if (!c.raid) return '—';
        if (!v.length) return this.t.arraysNone;
        var self = this;
        return v.length + ' · ' + v.map(function (x) { return raidPretty(x.type) + ' ' + (self.t['vd_' + x.stateKey] || x.state).toLowerCase(); }).join(', ');
      },
      cacheText: function (c) {
        var cv = c.raid && c.raid.cv;
        if (!c.raid) return '—';
        if (!cv || !cv.state) return this.t.cvAbsent;
        var s = String(cv.state).toLowerCase();
        if (s === 'optimal' || s === 'ready') return cv.bbu ? this.t.bbuReady : this.t.cvReady;
        return f(this.t.cvNot, cv.bbu ? 'BBU' : 'CacheVault', cv.state);
      },
      rateText: function (r) {
        var v = parseFloat(r);
        if (!v) return '—';
        return (Math.round(v * 10) / 10) + ' Gb/s';
      },
      portOf: function (c, phy) { var p = null; c.ports.forEach(function (x) { if (x.phy === phy) p = x; }); return p || { state: 'free' }; },
      tileState: function (p) { return p.state === 'free' ? this.t.free : p.state === 'errors' ? this.t.errorsW : this.rateText(p.rate); },
      portStateText: function (p) {
        if (p.state === 'free') return this.t.stFree;
        if (p.state !== 'errors') return this.t.stNormal;
        var d = this.diagnosis;
        return d.title === this.t.diagCard ? this.t.stCard : d.title.indexOf(this.t.diagConnector.split('{')[0]) === 0 && d.title !== f(this.t.diagCable, p.phy) ? this.t.stConnector : this.t.stCable;
      },
      watchUntil: function (phy) { var p = this.pc ? this.portOf(this.pc, phy) : null; return p && p.watchUntil ? p.watchUntil : 0; },
      vdSub: function (v) {
        var n = raidTolerance(v.type), st = this.t['vd_' + v.stateKey] || v.state;
        return n === null ? st : n === 0 ? f(this.t.toleratesNone, st) : f(this.t.tolerates, st, n);
      },
      vdDisks: function (v) {
        var pds = v.pds || (this.rc && this.rc.raid.pds) || [];
        if (!pds.length) return '—';
        return pds.length + ' × ' + sizeText(pds[0].size, this.lang) + ' ' + (pds[0].intf || '');
      },
      stripText: function (s) { return this.lang === 'fre' ? String(s || '—').replace('KB', 'Ko').replace('MB', 'Mo') : (s || '—'); },
      policyText: function (p) { return { WriteBack: 'Write Back', WriteThrough: 'Write Through', AlwaysWriteBack: 'Always Write Back', ReadAhead: 'Read Ahead', NoReadAhead: 'No Read Ahead' }[p] || p || '—'; },
      pdModel: function (p) { return diskName({ model: p.model, vendor: p.vendor }, this.lang).replace(/ $/, '') || p.model; },
      pdCls: function (p) { return p.stateKey === 'online' ? 'ok' : p.stateKey === 'failed' || p.stateKey === 'offline' ? 'crit' : p.stateKey === 'rebuild' ? 'warn' : ''; },
      learnText: function (s) {
        var m = /(\d{4})\/(\d{2})\/(\d{2})/.exec(s || '');
        if (!m) return s || '—';
        return dayText(new Date(+m[1], +m[2] - 1, +m[3]).getTime() / 1000, this.lang, true);
      },
      fwCls: function (r) { return r.state === 'newer' ? 'info' : r.state === 'current' ? 'ok' : ''; },
      fwStateText: function (r, short) {
        if (r.state === 'newer') return short ? (this.lang === 'fre' ? 'Plus récente détectée' : 'Newer found') : this.t.newerFound;
        if (r.state === 'current') return this.t.upToDate;
        if (r.state === 'oem') return this.t.oemCard;
        return this.t.unknownModel;
      },
      cardTemp: function (c) {
        var tt = this.form.temps;
        if (!tt.cards[c.id]) this.$set(tt.cards, c.id, { warn: tt[c.kind].warn, crit: tt[c.kind].crit });
        return tt.cards[c.id];
      },
      // events, alerts and problems, from codes and numbers sent by the monitor
      params: function (x) {
        var p = {}, src = x.params || {};
        Object.keys(src).forEach(function (k) { p[k] = src[k]; });
        p.card = shortName(x.cardName);
        p.what = this.t['r_' + (src.rule || '')] || '';
        if (p.state && x.rule === 'vd_degraded') p.state = (this.t['vd_' + (src.stateKey || '')] || src.state || '').toLowerCase();
        return p;
      },
      eventText: function (e) {
        var p = this.params(e), t = this.t, key = 'ev_' + e.code;
        if (e.code === 'temperature') key = e.sev === 'crit' ? 'ev_temperature_crit' : 'ev_temperature_warn';
        if (e.code === 'link_errors' && !p.first) key = 'ev_link_errors_n';
        if (e.code === 'firmware_newer' && p.component === 'bios') key = 'ev_bios_newer';
        if (e.code === 'vd_degraded') p.type = raidPretty(p.type);
        if (e.code === 'cc_done') p.type = raidPretty(p.type);
        return fn(t[key] || e.code, p);
      },
      alertSentence: function (a) {
        var t = this.t, p = this.params(a);
        var map = { link_errors: this.lang === 'fre' ? 'Le port {phy} accumule des erreurs de liaison' : 'Port {phy} is collecting link errors',
                    sync_errors: this.lang === 'fre' ? 'Le port {phy} perd sa synchronisation' : 'Port {phy} keeps losing sync',
                    ctl_reset: this.lang === 'fre' ? 'le contrôleur s\'est réinitialisé le {day}' : 'the controller reset on {day}' };
        p.day = dayText(p.at || a.since, this.lang);
        var s = map[a.rule] ? fn(map[a.rule], p) : this.alertText(a).title;
        return s.charAt(0).toUpperCase() + s.slice(1) + '.';
      },
      alertText: function (a) {
        var t = this.t, p = this.params(a), self = this, r = a.rule, title, text, action = null;
        if (r === 'temperature') {
          title = fn(a.sev === 'crit' ? t.a_temperature_crit : t.a_temperature_warn, p);
          text = fn(t.a_temperature_t, { which: a.sev === 'crit' ? t.critW : t.warnW, limit: a.sev === 'crit' ? p.crit : p.warn });
          action = { label: t.editThresholds, go: function () { self.openRules(); } };
        } else {
          title = fn(t['a_' + r] || r, p);
          text = fn(t['a_' + r + '_t'] || '', p);
        }
        if (r === 'link_errors' || r === 'sync_errors') action = { label: f(t.seePort, p.phy), go: function () { self.openPortById(a.card, p.phy); } };
        if (r === 'ctl_reset') {
          var fw = (this.state.firmware || []).filter(function (x) { return x.card === a.card && x.component === 'firmware' && x.state === 'newer' && x.fixesSataResets; })[0];
          var c = null;
          this.cards.forEach(function (x) { if (x.id === a.card) c = x; });
          if (fw && c && c.sataDisks) text += t.a_ctl_reset_sata;
          action = { label: t.seeFirmware, go: function () { self.go('firmware'); } };
        }
        if (r === 'vd_degraded') { p.type = raidPretty(p.type); title = fn(t.a_vd_degraded, p); if (p.pd) text += fn(t.a_vd_pd, p); action = { label: t.seeRaid, go: function () { self.go('raid'); } }; }
        if (r === 'pd_failed') { if (p.smart) text += t.a_pd_smart; action = { label: t.seeRaid, go: function () { self.go('raid'); } }; }
        if (r === 'pd_health' || r === 'pd_temp') {
          if (r === 'pd_health' && a.sev === 'crit') text += t.a_pd_health_crit;
          action = { label: t.seeRaid, go: function () { self.raidCard = a.card; self.go('raid'); } };
        }
        if (r === 'enclosure') {
          var ec = null;
          this.cards.forEach(function (x) { if (x.id === a.card) ec = x; });
          if (ec) action = ec.kind === 'hba' ? { label: t.ports, go: function () { self.openPorts(ec); } } : { label: t.seeRaid, go: function () { self.openRaid(ec); } };
        }
        return { title: title, text: text, action: action };
      },
      problemText: function (r) {
        var p = this.params(r), t = this.t;
        if (r.rule === 'cache_protection' && p.learn) return t.p_cache_learn;
        if (r.rule === 'vd_degraded') p.type = raidPretty(p.type);
        if (t['p_' + r.rule]) return fn(t['p_' + r.rule], p);
        return this.alertText(r).title;
      },
      modeIsOff: function (k) {
        var bg = (this.rc && this.rc.raid && this.rc.raid.bg) || {};
        return /^disable/i.test(String(bg[k] || ''));
      },
      healthBad: function (p) { var h = p.health || {}; return h.ok === false || !!(h.failing && h.failing.length) || h.pending > 0 || h.uncorrectable > 0 || h.realloc > 0; },
      healthText: function (p) {
        var h = p.health || {}, t = this.t;
        if (h.ok === false || (h.failing && h.failing.length)) return t.hFail;
        if (h.pending > 0) return f(t.hPending, h.pending) + (h.realloc > 0 ? ' · ' + f(t.hDefects, h.realloc) : '');
        if (h.realloc > 0) return f(t.hDefects, h.realloc);
        return t.hOk;
      },
      // enclosures of a card: storcli's (with SES sensors) and the bays the kernel's ses driver lists
      enclList: function (c) {
        if (!c) return [];
        var self = this, t = this.t, out = [], ok = function (s) { return /^(ok|optimal|not installed|not available|unsupported|n\/a|unknown|-)?$/i.test(String(s || '').trim()); };
        (c.enclosures || []).forEach(function (e) {
          var groups = [
            { name: t.fansW, items: (e.fanList || []).map(function (x, i) { return { ok: ok(x.status), text: i + ' · ' + x.status + (x.speed ? ' · ' + x.speed : '') }; }) },
            { name: t.psusW, items: (e.psus || []).map(function (x, i) { return { ok: ok(x.status), text: i + ' · ' + x.status }; }) },
            { name: t.sensorsW, items: (e.temps || []).map(function (x, i) { return { ok: ok(x.status), text: i + ' · ' + (x.temp !== undefined ? x.temp + ' °C · ' : '') + x.status }; }) }];
          var sensors = groups.some(function (g) { return g.items.length; });
          if (e.virtual && !sensors) return;   // the RAID card's own SGPIO enclosure: nothing to show
          out.push({ key: 'e' + e.eid, title: f(t.enclTitle, e.eid), sub: f(t.enclSub, e.prodId || '—', e.pds, e.slots), sensors: sensors, groups: groups, bays: [],
            bad: !ok(e.state) || groups.some(function (g) { return g.items.some(function (x) { return !x.ok; }); }) });
        });
        (c.bays || []).forEach(function (e) {
          var bays = (e.slots || []).map(function (x) {
            var st = String(x.status || '').toLowerCase(), bad = x.fault || st === 'critical' || st === 'noncritical' || st === 'unrecoverable';
            return { key: e.name + '/' + x.comp, label: x.slot + (x.dev ? ' · ' + x.dev : ''), dev: x.dev || '', title: x.status + (x.fault ? ' · fault' : ''),
              cls: bad ? 'errors' : x.dev ? 'ok' : 'free', locate: x.locate || self.locating(c, x.dev) };
          });
          out.push({ key: 'b' + e.name, title: t.baysW, sub: t.sesBays, sensors: false, groups: [], bays: bays, bad: bays.some(function (b) { return b.cls === 'errors'; }) });
        });
        return out;
      },
      bayOf: function (c, dev) {
        return !!dev && (c.bays || []).some(function (e) { return (e.slots || []).some(function (x) { return x.dev === dev; }); });
      },
      locating: function (c, target) { return !!(target && this.state.locates && this.state.locates[c.id + '|' + target]); },
      canLocate: function (c) { return !!c && c.kind === 'raid' && ['storcli', 'perccli', 'ssacli'].indexOf(c.tool || 'storcli') >= 0; },
      canSilence: function (c) { return ['storcli', 'perccli'].indexOf(c.tool || 'storcli') >= 0 && /present|on|enable/i.test((c.storcli && c.storcli.alarm) || ''); },
      locate: function (c, slot, dev) {
        var self = this, target = dev || slot, on = !this.locating(c, target);
        this.busy = true;
        api('POST', 'm=action', { card: c.id, act: on ? 'locate_on' : 'locate_off', slot: slot || '', dev: dev || '' }).then(function (j) {
          self.busy = false;
          self.say(j.ok ? f(on ? self.t.locateOn : self.t.locateOff, target, (self.settings.actions || {}).locateMin || 30) : f(self.t.actionFailed, j.error || '?'));
          self.load();
        });
      },
      silenceAlarm: function (c) {
        var self = this;
        if (!window.confirm(f(this.t.silenceConfirm, shortName(c.name)))) return;
        this.busy = true;
        api('POST', 'm=action', { card: c.id, act: 'silence' }).then(function (j) {
          self.busy = false;
          self.say(j.ok ? self.t.silenced : f(self.t.actionFailed, j.error || '?'));
          self.load();
        });
      },
      setRange: function (days) {
        var self = this;
        this.chartDays = days;
        if (days === 1) return;
        this.histAt = Date.now();
        api('GET', 'm=temps&hours=' + days * 24).then(function (j) {
          if (!j.ok) return;
          var by = {};
          (j.rows || []).forEach(function (r) { (by[r[1]] = by[r[1]] || []).push([r[0], r[2]]); });
          self.histRows = by;
        });
      },
      exportHistory: function (ev) {
        var self = this, what = ev.target.value;
        ev.target.value = '';
        if (!what) return;
        var days = (this.settings.history && this.settings.history.days) || 30;
        fetch(BASE + 'api.cgi?m=export&what=' + what + '&days=' + days, { credentials: 'same-origin', headers: headers(), cache: 'no-store' })
          .then(function (r) { return r.text(); }).then(function (text) { self.download(text, 'storageadapter-' + what + '-' + self.todayIso() + '.csv', 'text/csv'); });
      },
      // ---- navigation
      openPorts: function (c) { this.portCard = c.id; this.go('ports'); },
      openPort: function (c, p) { if (c.portsFromPd) { this.openRaid(c); return; } this.portCard = c.id; this.selPhy = p.phy; this.go('ports'); },
      openPortById: function (id, phy) { this.portCard = id; var self = this; this.$nextTick(function () { self.selPhy = phy; }); this.go('ports'); },
      openRaid: function (c) { this.raidCard = c.id; this.go('raid'); },
      openRules: function () { this.tab = 'rules'; this.go('settings'); },
      openSources: function () { this.tab = 'sources'; this.go('settings'); },
      openRoot: function () { this.tab = 'root'; this.go('settings'); },
      // ---- actions
      ack: function (a) { var self = this; api('POST', 'm=ack', { id: a.id }).then(function () { self.load(); }); },
      resetCounters: function () {
        var self = this;
        if (!window.confirm(this.t.resetConfirm)) return;
        api('POST', 'm=resetCounters', { card: this.pc.id }).then(function (j) { if (j.ok) self.say(self.t.resetDone); setTimeout(function () { self.load(); }, 800); });
      },
      watchPort: function (phy) {
        var self = this;
        api('POST', 'm=watch', { card: this.pc.id, phy: phy }).then(function (j) { if (j.ok) self.say(self.t.watchDone); setTimeout(function () { self.load(); }, 800); });
      },
      fwSearch: function () {
        var self = this;
        this.busy = true;
        api('POST', 'm=firmwareCheck', {}).then(function (j) { self.busy = false; self.say(j.ok && j.result === 'ok' ? self.t.searchDone : self.t.searchFail); self.load(); });
      },
      saveSettings: function (quiet) {
        var self = this;
        this.busy = true;
        api('POST', 'm=settings', this.form).then(function (j) {
          self.busy = false;
          if (j.ok) { self.settings = j.settings; if (!quiet) self.say(self.t.saved); self.load(); } else self.say(self.t.saveFailed);
        });
      },
      testNotify: function () { var self = this; api('POST', 'm=testNotify', {}).then(function (j) { if (j.ok) self.say(self.t.testSent); }); },
      copy: function (text) {
        var self = this;
        var done = function () { self.copiedText = text; setTimeout(function () { self.copiedText = ''; }, 2000); };
        if (navigator.clipboard && navigator.clipboard.writeText) navigator.clipboard.writeText(text).then(done, done);
        else { var ta = document.createElement('textarea'); ta.value = text; document.body.appendChild(ta); ta.select(); try { document.execCommand('copy'); } catch (e) { /* ignore */ } document.body.removeChild(ta); done(); }
      },
      openInstall: function (tool) {
        tool = typeof tool === 'string' ? tool : 'storcli';
        this.inst = { open: true, tool: tool, key: this.recommendedFor(tool), source: '', file: null, accept: false, status: null };
      },
      installMissing: function () {
        this.instQueue = this.missingTools.slice(1);
        if (this.missingTools.length) this.openInstall(this.missingTools[0]);
      },
      pkgVersion: function (key) { var p = this.packages.filter(function (x) { return x.key === key; })[0]; return p ? p.version : key; },
      pickPkg: function (p) { if (!this.instRunning) { this.inst.key = p.key; this.inst.source = ''; this.inst.status = null; } },
      pkgLabel: function (p) {
        var lbl = this.t['pkg_' + p.key] ? f(this.t['pkg_' + p.key], p.version, Math.round(p.size / 1e6)) : TOOLS[p.tool].name + ' · ' + p.version + (p.size ? ' · ' + Math.round(p.size / 1e6) + (this.lang === 'fre' ? ' Mo' : ' MB') : '');
        return lbl;
      },
      // the package suited to the cards: storcli P28 for SAS2/SAS3 HBAs, arcconf 3 for aacraid cards
      recommendedFor: function (tool) {
        // the engine picks each card's package from its model (card.toolPackage); with several cards,
        // the oldest release wins (storcli P28 still reads the newer cards, P39 no longer reads the 9300)
        var wanted = this.cards.filter(function (c) { return (c.tool || 'storcli') === tool && c.toolPackage; }).map(function (c) { return c.toolPackage; });
        var order = this.packages.filter(function (p) { return (p.tool || 'storcli') === tool; }).map(function (p) { return p.key; });
        if (wanted.length) return wanted.sort(function (a, b) { return order.indexOf(b) - order.indexOf(a); })[0];
        var cards = this.cards, has = function (fn) { return cards.some(fn); };
        var pk = this.packages.filter(function (p) { return (p.tool || 'storcli') === tool; });
        if (tool === 'storcli') return has(function (c) { return c.kind === 'hba' && (c.gen === 'SAS2' || c.gen === 'SAS3'); }) ? 'p28' : 'p39';
        for (var i = 0; i < pk.length; i++) {
          var drv = (pk[i].drivers || '').split(',');
          if (has(function (c) { return c.tool === tool && drv.indexOf(c.driver) >= 0; })) return pk[i].key;
        }
        return pk.length ? pk[0].key : '';
      },
      toolReady: function (c) {
        var tool = c.tool || 'storcli';
        if (tool === 'storcli' || tool === 'perccli') return !!this.storcliPath;
        return !!(this.toolsInfo[tool] && this.toolsInfo[tool].path);
      },
      toolName: function (c) { return (TOOLS[c.tool || 'storcli'] || TOOLS.storcli).name; },
      // an archive the administrator downloaded in their browser: sent in 4 MB pieces
      uploadArchive: function (key, file) {
        var self = this, size = file.size, chunk = 4 * 1024 * 1024;
        var send = function (off) {
          var last = off + chunk >= size, part = file.slice(off, Math.min(size, off + chunk));
          var h = headers();
          h['Content-Type'] = 'application/octet-stream';
          return fetch(BASE + 'api.cgi?m=upload&key=' + encodeURIComponent(key) + '&offset=' + off + (last ? '&done=1' : ''), { method: 'POST', credentials: 'same-origin', headers: h, body: part, cache: 'no-store' })
            .then(function (r) { return r.json(); }).then(function (j) {
              if (!j.ok) throw new Error(j.error || 'upload');
              self.inst.status = { state: 'uploading', bytes: Math.min(size, off + chunk), total: size };
              return last ? j : send(off + chunk);
            });
        };
        this.inst.status = { state: 'uploading', bytes: 0, total: size };
        return send(0);
      },
      closeInstall: function () {
        var done = this.inst.status && this.inst.status.state === 'done';
        this.inst.open = false;
        clearInterval(this.instTimer);
        this.load();
        // "install the tools for my cards": the next vendor's tool, once this one is installed
        if (done && this.instQueue.length && !this.instRunning) { var next = this.instQueue.shift(), self = this; setTimeout(function () { self.openInstall(next); }, 300); }
        else if (!done) this.instQueue = [];
      },
      startInstall: function () {
        var self = this, source = this.instSource;
        var go = function () {
          self.inst.status = { state: 'starting' };
          return api('POST', 'm=install', { key: self.inst.key, accept: self.inst.accept, source: source });
        };
        var p = source === 'upload'
          ? this.uploadArchive(this.inst.key, this.inst.file).then(go, function (e) {
            var code = String(e && e.message || e);
            self.inst.status = { state: 'error', error: self.t['err_' + code] ? code : 'upload_failed', detail: code };
            return null;
          })
          : go();
        p.then(function (j) {
          if (!j) return;
          if (!j.ok) { self.inst.status = { state: 'error', error: j.error }; return; }
          clearInterval(self.instTimer);
          self.instTimer = setInterval(function () {
            api('GET', 'm=installStatus').then(function (s) {
              if (s.ok && s.install) self.inst.status = s.install;
              if (!self.instRunning) { clearInterval(self.instTimer); self.load(); }
            });
          }, 1000);
        });
      },
      removeStorcli: function () { this.removeTool({ id: 'storcli', name: 'storcli' }); },
      removeTool: function (tl) {
        var self = this;
        if (!window.confirm(tl.id === 'storcli' ? this.t.removeConfirm : f(this.t.removeToolConfirm, tl.name))) return;
        this.busy = true;
        api('POST', 'm=remove', { tool: tl.id }).then(function (j) {
          self.busy = false;
          if (j.ok) self.say(tl.id === 'storcli' ? self.t.removed : f(self.t.toolRemoved, tl.name)); else self.say(j.error || 'error');
          self.load();
        });
      },
      exportCsv: function () {
        var self = this, rows = [[this.t.colStart, this.t.colSev, this.t.colCard, this.t.colProblem, this.t.colDuration, 'start_iso', 'end_iso', 'rule']];
        this.resolved.slice().reverse().forEach(function (r) {
          rows.push([self.when(r.since), self.t['sev_' + (r.sev === 'ok' ? 'info' : r.sev)], shortName(r.cardName), self.problemText(r), dur(r.duration, self.lang),
            new Date(r.since * 1000).toISOString(), new Date(r.end * 1000).toISOString(), r.rule]);
        });
        var csv = rows.map(function (r) { return r.map(function (c) { return '"' + String(c).replace(/"/g, '""') + '"'; }).join(self.lang === 'fre' ? ';' : ','); }).join('\r\n');
        this.download('﻿' + csv, 'storageadapter-alerts.csv', 'text/csv');
      },
      download: function (text, name, type) {
        var a = document.createElement('a');
        a.href = URL.createObjectURL(new Blob([text], { type: type + ';charset=utf-8' }));
        a.download = name;
        document.body.appendChild(a);
        a.click();
        setTimeout(function () { URL.revokeObjectURL(a.href); document.body.removeChild(a); }, 1000);
      },
      // the browser cache keeps the old storageadapter.js after an upgrade (the version, 0.1.0, does not change between builds):
      // fetch the files again past the cache, so the reload gets the new ones
      hardReload: function () {
        var urls = [BASE + 'storageadapter.js', BASE + 'style.css'];
        Array.prototype.forEach.call(document.querySelectorAll('script[src*="3rdparty/storageadapter/"], link[href*="3rdparty/storageadapter/"]'), function (e) { urls.push(e.src || e.href); });
        Promise.all(urls.map(function (u) { return fetch(u, { cache: 'reload', credentials: 'same-origin' }).catch(function () {}); })).then(function () { window.location.reload(); });
      },
      todayIso: function () { var d = new Date(); return d.getFullYear() + '-' + pad(d.getMonth() + 1) + '-' + pad(d.getDate()); },
      // two readings of the disk counters 2 s apart give the bandwidth in use right now
      pollIo: function () {
        var self = this;
        if (document.hidden || (this.view !== 'overview' && this.view !== 'ports') || this.ioBusy) return;
        this.ioBusy = true;
        api('GET', 'm=io').then(function (j) {
          self.ioBusy = false;
          if (!j.ok || !j.devs) { self.io = { ok: false, prev: null, devs: {}, hist: self.io.hist }; return; }
          var prev = self.io.prev, devs = {}, dt = prev ? (j.ms - prev.ms) / 1000 : 0;
          if (prev && dt >= 0.5 && dt < 30) {
            Object.keys(j.devs).forEach(function (d) {
              var a = j.devs[d], b = prev.devs[d];
              if (!b || a[0] < b[0] || a[1] < b[1]) return;
              devs[d] = { rd: (a[0] - b[0]) * 512 / dt, wr: (a[1] - b[1]) * 512 / dt };
            });
          }
          var hist = Object.assign({}, self.io.hist);
          if (Object.keys(devs).length) self.boards.forEach(function (bd) {
            var tot = 0;
            bd.cards.forEach(function (c) { (c.blockDevs || []).forEach(function (d) { if (devs[d]) tot += devs[d].rd + devs[d].wr; }); });
            var h = (hist[bd.key] || []).slice(-59);
            h.push(tot);
            hist[bd.key] = h;
          });
          self.io = { ok: true, prev: { ms: j.ms, devs: j.devs }, devs: devs, hist: hist };
        });
      },
      bps: function (v) {
        var t = this.t, dec = this.lang === 'fre' ? ',' : '.';
        if (v >= 1e9) return (v / 1e9).toFixed(2).replace('.', dec) + ' ' + t.unitGBs;
        if (v >= 1e7) return Math.round(v / 1e6) + ' ' + t.unitMBs;
        return (v / 1e6).toFixed(1).replace('.', dec) + ' ' + t.unitMBs;
      },
      devIo: function (dev) { var x = this.io.devs[dev]; return x ? this.bps(x.rd + x.wr) : '—'; },
      liveIo: function (b) {
        var t = this.t, self = this, devs = [], rd = 0, wr = 0, seen = 0, card = null;
        b.cards.forEach(function (c) { devs = devs.concat(c.blockDevs || []); if (c.io && !card) card = c; });
        if (!devs.length) return null;
        devs.forEach(function (d) { var x = self.io.devs[d]; if (x) { rd += x.rd; wr += x.wr; seen++; } });
        var live = seen > 0;
        if (!live) {   // until the page has two readings: the monitor's last 30 s average
          b.cards.forEach(function (c) { if (c.io && c.io.at) { rd += c.io.rd; wr += c.io.wr; live = true; } });
          if (!live) return null;
        }
        var l = (b.aerCard && b.aerCard.pcie) || {}, link = l.gen && l.width ? LANE_GBS[l.gen] * l.width * 1e9 : 0;
        var total = rd + wr, pct = link ? Math.round(total / link * 1000) / 10 : null;
        var dm = this.diskDemand(b), est = dm && link ? Math.min(100, +dm.pct) : 0;
        var level = pct === null || pct <= 70 ? 'ok' : pct <= 95 ? 'near' : 'over';
        // the 24 h and 7 day peaks: the highest 30 s average of the board's chips
        var p24 = 0, p24At = 0, p7 = 0, p7At = 0;
        b.cards.forEach(function (c) {
          var io = c.io || {};
          if (io.peak24) { p24 += io.peak24; p24At = Math.max(p24At, io.peak24At || 0); }
          if (io.peak7) { p7 += io.peak7; p7At = Math.max(p7At, io.peak7At || 0); }
        });
        var peaks = [];
        if (p24) peaks.push(f(t.ioPeak24, this.bps(p24), this.when(p24At)));
        if (p7) peaks.push(f(t.ioPeak7, this.bps(p7), this.whenLong(p7At)));
        var h = this.io.hist[b.key] || [], spark = null;
        if (h.length >= 3) {
          var hi = Math.max.apply(null, h.concat([link ? link * 0.1 : 1e6])), n = 60;
          var X = function (i) { return ((n - h.length + i) / (n - 1) * 120).toFixed(1); }, Y = function (v) { return (23 - v / hi * 21).toFixed(1); };
          var line = h.map(function (v, i) { return (i ? 'L' : 'M') + X(i) + ' ' + Y(v); }).join(' ');
          spark = { line: line, area: line + ' L' + X(h.length - 1) + ' 24 L' + X(0) + ' 24 Z' };
        }
        return { verdict: level === 'ok' ? t.ioVOk : level === 'near' ? t.ioVNear : t.ioVOver, pctText: pct === null ? '' : String(pct).replace('.', this.lang === 'fre' ? ',' : '.'), total: this.bps(total), split: f(t.ioSplit, this.bps(rd), this.bps(wr)), pct: pct, level: level, est: est,
          cap: link ? f(t.dmCap, dm ? dm.linkText : this.bps(link)) : '', spark: spark, peaks: peaks.join(' · ') || (seen ? t.ioLiveOnly : t.ioAvg30) };
      },
      refit: function (top) {
        var self = this;
        this.$nextTick(function () {
          self.fit();
          var m = self.$refs.root && self.$refs.root.querySelector('.sta-main');
          if (top && m) m.scrollTop = 0;
        });
      },
      fit: function () {
        var el = this.$refs.root;
        if (!el || !el.parentElement) return;
        var main = el.querySelector('.sta-main'), keep = main ? main.scrollTop : 0;
        el.style.height = '0px';
        var anc = el.parentElement;
        while (anc && anc !== document.body && anc.clientHeight < 200) anc = anc.parentElement;
        if (!anc || anc === document.body) { el.style.height = ''; return; }
        var h = Math.floor(anc.getBoundingClientRect().bottom - el.getBoundingClientRect().top - (parseFloat(getComputedStyle(anc).borderBottomWidth) || 0));
        el.style.height = (h > 200 ? h : 600) + 'px';
        this.ancH = anc.clientHeight;   // as it is with the app inside: a later change means the DSM window was resized
        if (main) main.scrollTop = keep;
        if (this.ro && this.roTarget !== anc) { this.ro.disconnect(); this.ro.observe(anc); this.roTarget = anc; }
      },
      // The bundle comes from the API; the browser adds what only it knows.
      diagnostic: function () {
        var self = this;
        fetch(BASE + 'api.cgi?m=diag', { credentials: 'same-origin', headers: headers(), cache: 'no-store' }).then(function (r) { return r.text(); }, function (e) { return 'download failed: ' + e; }).then(function (body) {
          var head = ['===== browser', 'Storage Adapter ' + (self.state.version || '') + ' · interface build ' + UI_BUILD + (self.stale ? ' (stale: package build ' + self.stale + ')' : '') + ' · ' + navigator.userAgent, 'vue ' + (window.Vue && window.Vue.version) + ' · language ' + self.lang,
            'window ' + window.innerWidth + '×' + window.innerHeight, '', '===== errors seen by the application', clientErrors.join('\n') || '(none)', ''].join('\n');
          self.download(body + '\n' + head, 'storageadapter-diagnostic-' + self.todayIso() + '.txt', 'text/plain');
        });
      }
    }
  };

  if (window.SYNO && typeof SYNO.namespace === 'function') SYNO.namespace(APP);
  var ns = window.SYNO.SDS.App.StorageAdapter = window.SYNO.SDS.App.StorageAdapter || {};
  ns.Instance = window.Vue.extend(Instance);
})();
