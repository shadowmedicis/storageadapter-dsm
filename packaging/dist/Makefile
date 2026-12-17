# Storage Adapter for DSM: source archive. Builds the engine and installs the files of the
# package under PREFIX (the package's target directory).
VERSION ?= 0.1.0
BETA    ?= 1
PREFIX  ?= /usr/local
BUILD   ?= build

all:
	$(MAKE) -C engine BUILD=$(CURDIR)/$(BUILD) VERSION=$(VERSION) BETA=$(BETA)

install: all
	install -d $(PREFIX)/bin $(PREFIX)/ui/images $(PREFIX)/ui/images/vendors $(PREFIX)/ui/texts/enu $(PREFIX)/ui/texts/fre $(PREFIX)/share/storageadapter
	install -m 755 $(BUILD)/sta $(PREFIX)/bin/sta
	# DSM runs the web API as a CGI of the application: same program, own copy
	install -m 755 $(BUILD)/sta $(PREFIX)/ui/api.cgi
	install -m 644 ui/storageadapter.js ui/style.css $(PREFIX)/ui/
	install -m 644 ui/images/*.png $(PREFIX)/ui/images/
	install -m 644 ui/images/vendors/*.png $(PREFIX)/ui/images/vendors/
	install -m 644 ui/texts/enu/strings $(PREFIX)/ui/texts/enu/strings
	install -m 644 ui/texts/fre/strings $(PREFIX)/ui/texts/fre/strings
	install -m 644 share/firmware-index.json LICENSE $(PREFIX)/share/storageadapter/

clean:
	rm -rf $(BUILD)

.PHONY: all install clean
