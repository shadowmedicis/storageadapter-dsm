SPK_NAME = storageadapter
SPK_VERS = 0.1.0
SPK_REV = 1
SPK_ICON = src/storageadapter.png

# Set by the top-level Makefile: 1 for a beta (Package Center shows it as beta, with the report link), empty for stable.
BETA = 1
REPORT_URL = https://github.com/shadowmedicis/storageadapter-dsm/issues

DEPENDS = cross/storageadapter

# DSM 7 desktop application (Vue based). XPEnology / DIY boxes with a PCIe slot run x64.
REQUIRED_MIN_DSM = 7.1
REQUIRED_MIN_SRM = 99.0

MAINTAINER = shadowmedicis
DISPLAY_NAME = Storage Adapter
DESCRIPTION = Health of SAS HBA and hardware RAID cards inside DSM: LSI / Broadcom HBA and MegaRAID, Dell PERC, HPE Smart Array, Microchip / Adaptec SmartRAID and HBA, Areca. Chip temperature, link errors per port with the likely cause, PCIe link compared with what the card, the motherboard port and the physical slot allow and with what all the disks can ask at once, bandwidth in use live with 24-hour and 7-day peaks, PCIe AER errors, controller resets and event log, RAID arrays, hot spares, cache protection, maintenance tasks, health and temperature of the disks behind RAID cards through SMART, backplane fans, power supplies and bays, 30-day history with CSV export, firmware versions compared with each vendor\'s latest, alerts and DSM notifications. It never changes a card\'s configuration: the only commands it sends are a disk\'s locate LED and silencing an alarm, when you ask. The vendor\'s tool for each card, storcli, perccli, ssacli or arcconf, is chosen from the card\'s model and installed for you if you accept the vendor\'s licence. Project page: https://github.com/shadowmedicis/storageadapter-dsm
DESCRIPTION_FRE = Santé des cartes HBA SAS et RAID matériel dans DSM : LSI / Broadcom HBA et MegaRAID, Dell PERC, HPE Smart Array, Microchip / Adaptec SmartRAID et HBA, Areca. Température de la puce, erreurs de liaison par port avec leur cause probable, lien PCIe comparé à ce que permettent la carte, le port de la carte mère et le slot physique et à ce que tous les disques peuvent demander ensemble, bande passante utilisée en direct avec pics sur 24 heures et 7 jours, erreurs PCIe AER, réinitialisations et journal du contrôleur, grappes RAID, disques de secours, protection du cache, tâches de maintenance, santé et température des disques derrière les cartes RAID via SMART, ventilateurs, alimentations et baies du fond de panier, historique de 30 jours exportable en CSV, versions de firmware comparées aux dernières de chaque fabricant, alertes et notifications DSM. Elle ne modifie jamais la configuration d\'une carte : les seules commandes envoyées sont le voyant de localisation d\'un disque et la coupure d\'une alarme, à votre demande. L\'outil du fabricant de chaque carte, storcli, perccli, ssacli ou arcconf, est choisi d\'après son modèle et installé pour vous si vous acceptez sa licence. Page du projet : https://github.com/shadowmedicis/storageadapter-dsm
CHANGELOG = "1.0.0, first stable release: health of SAS HBA and RAID cards (LSI / Broadcom, Dell PERC, HPE Smart Array, Microchip / Adaptec, Areca), chip temperature, link errors per port, PCIe link against the slot and the disk demand, live bandwidth in use, RAID arrays, SMART behind RAID cards, firmware check, alerts and DSM notifications. Root access through a one-time DSM Task Scheduler task. Details: https://github.com/shadowmedicis/storageadapter-dsm/releases"
HOMEPAGE = https://github.com/shadowmedicis/storageadapter-dsm
LICENSE = MIT

# The monitor runs under the package account, started by start-stop-status. The root helper is a
# systemd unit the administrator enables once (see src/conf/systemd and docs/DEVELOPMENT_STRATEGY.md).
SSS_SCRIPT = src/start-stop-status.sh

DSM_UI_DIR = ui
DSM_UI_CONFIG = src/ui/config
DSM_APP_NAME = SYNO.SDS.App.StorageAdapter.Instance

SPK_COMMANDS = bin/sta

include ../../mk/spksrc.spk.mk

# spksrc copies only the top level of CONF_DIR; the systemd unit lives in conf/systemd.
SYSTEMD_UNITS = $(wildcard src/conf/systemd/pkg-*)
.PHONY: systemd-units
# The unit runs the helper only if a root-owned copy of the program matches this fingerprint:
# taken from the stripped binary that goes into package.tgz.
systemd-units: strip
	@mkdir -p $(DSM_CONF_DIR)/systemd
	@install -m 0644 $(SYSTEMD_UNITS) $(DSM_CONF_DIR)/systemd/
	@h=$$(sha256sum $(STAGING_DIR)/bin/sta | cut -c1-64) && [ $${#h} -eq 64 ] && \
	 sed -i "s/^# sta-sha256: .*/# sta-sha256: $$h/" $(DSM_CONF_DIR)/systemd/pkg-storageadapter-root.service && \
	 $(MSG) "sta fingerprint $$h"
conf: systemd-units
