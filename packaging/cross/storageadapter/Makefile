PKG_NAME = storageadapter
PKG_VERS = 0.1.0
# 1: beta build (diagnostic file, debug log); 0: stable. Set by the top-level Makefile (CHANNEL).
STA_BETA = 1
PKG_EXT = tar.gz
PKG_DIST_NAME = $(PKG_NAME)-dsm-$(PKG_VERS).$(PKG_EXT)
PKG_DIR = $(PKG_NAME)-dsm-$(PKG_VERS)

DEPENDS =

HOMEPAGE = https://github.com/shadowmedicis/storageadapter-dsm
COMMENT  = Storage Adapter: health of LSI / Broadcom HBA and MegaRAID cards in DSM.
LICENSE  = MIT

# The sources are kept in src/ until they have a release archive of their own.
PRE_DOWNLOAD_TARGET = storageadapter_create_tarball
CHECKSUM_TARGET = nop

CONFIGURE_TARGET = nop
COMPILE_TARGET = storageadapter_compile
INSTALL_TARGET = storageadapter_install

include ../../mk/spksrc.cross-cc.mk

.PHONY: storageadapter_create_tarball
storageadapter_create_tarball:
	@$(MSG) Creating source tarball for $(PKG_NAME)
	@mkdir -p $(DISTRIB_DIR)
	@rm -rf /tmp/$(PKG_DIR) && \
	 cp -r $(CURDIR)/src /tmp/$(PKG_DIR) && \
	 (cd /tmp && tar czf $(DISTRIB_DIR)/$(PKG_DIST_NAME) $(PKG_DIR)) && \
	 rm -rf /tmp/$(PKG_DIR)

.PHONY: storageadapter_compile
storageadapter_compile:
	@$(RUN) $(MAKE) VERSION=$(PKG_VERS) BETA=$(STA_BETA)

.PHONY: storageadapter_install
storageadapter_install:
	@$(RUN) $(MAKE) install VERSION=$(PKG_VERS) BETA=$(STA_BETA) PREFIX=$(STAGING_INSTALL_PREFIX)
