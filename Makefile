# Storage Adapter for DSM — developer entry points (everything runs in Docker).
#   make test    build the engine natively (dev image) and run the tests against simulated cards
#   make dev     UI harness with simulated cards and demo history: http://localhost:8766/
#   make shots   screenshots of every screen (English and French) in build/screenshots
#   make sync    copy the package into the spksrc tree (build/spksrc/cross + build/spksrc/spk)
#   make spk     build the SPK with the SynoCommunity toolchain (ARCH=x64-7.1 by default)
#   make clean
# CHANNEL=stable (default): no diagnostic file and no debug log. CHANNEL=beta: both, and Package Center shows "beta".
VERSION  ?= 1.0.0
REV      ?= 1
CHANNEL  ?= stable
ARCH     ?= x64-7.1
BETA     := $(if $(filter beta,$(CHANNEL)),1,0)
ROOT     := $(CURDIR)
DEV_IMG  := sta-dsm-dev
UI_IMG   := sta-dsm-uitest
CROSS    := build/spksrc/cross/storageadapter
SPK      := build/spksrc/spk/storageadapter

dev-image:
	docker build -q -t $(DEV_IMG) -f docker/dev.Dockerfile docker

ui-image: dev-image
	docker build -q -t $(UI_IMG) -f docker/uitest.Dockerfile docker

test: dev-image
	docker run --rm -v "$(ROOT)":/src -w /src/engine $(DEV_IMG) \
	  sh -c 'make -j8 BUILD=/tmp/b DEV=1 && make -j8 BUILD=/tmp/s DEV=1 BETA=0 && python3 tests/run_tests.py /tmp/b/sta /tmp/s/sta'

dev: dev-image
	docker run --rm -it -p 8766:8766 -v "$(ROOT)":/src -w /src $(DEV_IMG) \
	  sh -c 'make -s -C engine BUILD=/tmp/b DEV=1 -j8 && python3 tools/dev_server.py /tmp/b/sta 8766 $(ARGS)'

shots: ui-image
	docker run --rm -v "$(ROOT)":/src $(UI_IMG) sh tools/screenshots.sh

sync:
	rm -rf $(CROSS) $(SPK)
	mkdir -p $(CROSS)/src/engine $(CROSS)/src/ui $(CROSS)/src/share $(SPK)
	cp packaging/cross/storageadapter/Makefile packaging/cross/storageadapter/PLIST $(CROSS)/
	cp packaging/dist/Makefile LICENSE $(CROSS)/src/
	cp -R engine/Makefile engine/src engine/third_party $(CROSS)/src/engine/
	cp ui/src/storageadapter.js ui/src/style.css $(CROSS)/src/ui/
	cp -R ui/texts ui/images $(CROSS)/src/ui/
	cp share/firmware-index.json $(CROSS)/src/share/
	cp -R packaging/spk/storageadapter/. $(SPK)/
	sed -i.bak -e 's/^PKG_VERS = .*/PKG_VERS = $(VERSION)/' -e 's/^STA_BETA = .*/STA_BETA = $(BETA)/' $(CROSS)/Makefile
	sed -i.bak -e 's/^SPK_VERS = .*/SPK_VERS = $(VERSION)/' -e 's/^SPK_REV = .*/SPK_REV = $(REV)/' \
	  -e 's/^BETA = .*/BETA = $(if $(filter 1,$(BETA)),1,)/' $(SPK)/Makefile
	sed -i.bak -e "s/@UI_BUILD@/$(VERSION)-$(REV)/" $(CROSS)/src/ui/storageadapter.js
	rm -f $(CROSS)/Makefile.bak $(SPK)/Makefile.bak $(CROSS)/src/ui/storageadapter.js.bak
	find build/spksrc -name .DS_Store -delete

spk: sync
	tools/build_spk.sh $(ARCH)

clean:
	rm -rf build/spk build/spksrc build/screenshots

.PHONY: dev-image ui-image test dev shots sync spk clean
