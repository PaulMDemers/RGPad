TARGET := mipsel-gcw0-linux-uclibc
SDK := $(CURDIR)/.tools/$(TARGET)_sdk-buildroot
ROOT := $(SDK)/$(TARGET)/sysroot
LIB := $(ROOT)/usr/lib
GCC := $(SDK)/lib/gcc/$(TARGET)/5.5.0
LLVM = $(shell brew --prefix llvm)/bin
FLAGS := -std=c11 -Wall -Wextra -O2
PAD_OPK := dist/rgpad.opk
PAD_ART := dist/rgpad.png
DEMO := dist/RGPadDemo.app
BUNDLE := $(PAD_OPK) $(PAD_ART) dist/rgpad-usb scripts/rgpad-stage \
          scripts/adam-install.sh scripts/adam-ssh.sh README.md docs/rgpad.md LICENSE packaging/LICENSE-XID artwork/rgpad.png

.PHONY: all test clean preview
all: rgpad

test: pad-check demo-test
	python3 scripts/test-artwork.py
	@for script in scripts/*.sh scripts/rgpad-stage; do sh -n "$$script" || exit 1; done

clean:
	rm -f build/rgpad build/rgpad.o build/rgpad-usb build/rgpad-usb.o build/pad build/pad.o \
	  build/banner.png build/banner.bmp build/ui-preview build/pad-vectors build/pad-monitor \
	  build/xid-test build/menu.bmp build/active.bmp build/xbox.bmp build/waiting.bmp build/demo.png \
	  $(PAD_OPK) $(PAD_ART) dist/rgpad-usb dist/rgpad-adam.zip
	rm -rf $(DEMO)

build/pad: src/controls.h src/report.h src/xid.h
build/pad build/rgpad-usb: build/%: src/%.c Makefile
	@mkdir -p build
	$(LLVM)/clang --target=mipsel-linux-gnu -march=mips32r2 -mabi=32 -mfpxx \
	  --sysroot="$(ROOT)" -fPIC $(FLAGS) -c $< -o $@.o
	ld.lld -static -m elf32ltsmip -e __start -L"$(LIB)" -L"$(GCC)" -s -o $@ \
	  "$(LIB)/crt1.o" "$(LIB)/crti.o" "$(GCC)/crtbeginT.o" $@.o \
	  --start-group -lgcc -lgcc_eh -lc --end-group "$(GCC)/crtend.o" "$(LIB)/crtn.o"

build/pad-monitor: scripts/pad-monitor.c
	@mkdir -p build
	cc -O2 $< -framework IOKit -framework CoreFoundation -o $@

.PHONY: adam-usb pad-monitor
adam-usb:
	./scripts/adam-ssh.sh 'uname -a; cat /sys/kernel/config/usb_gadget/mtp/UDC; ls -l /sys/kernel/config/usb_gadget/mtp/configs/c.1'

pad-monitor: build/pad-monitor
	./build/pad-monitor 15

build/rgpad: src/rgpad.c src/controls.h src/report.h Makefile
	@mkdir -p build
	$(LLVM)/clang --target=mipsel-linux-gnu -march=mips32r2 -mabi=32 -mfpxx \
	  --sysroot="$(ROOT)" -I"$(ROOT)/usr/include/SDL" -fPIC $(FLAGS) -c $< -o $@.o
	ld.lld -m elf32ltsmip -e __start --dynamic-linker=/lib/ld-uClibc.so.0 \
	  --sysroot="$(ROOT)" -L"$(LIB)" -L"$(GCC)" -s -o $@ \
	  "$(LIB)/crt1.o" "$(LIB)/crti.o" "$(GCC)/crtbegin.o" $@.o \
	  -lSDL_image -lSDL_ttf -lSDL -lgcc -lc -lgcc "$(GCC)/crtend.o" "$(LIB)/crtn.o"

build/ui-preview: src/rgpad.c src/report.h build/banner.bmp
	@mkdir -p build
	cc $(FLAGS) $< $$(sdl2-config --cflags --libs) -lSDL2_ttf -o $@

preview: build/ui-preview
	./build/ui-preview

$(PAD_ART): artwork/rgpad.png
	@mkdir -p dist
	sips -Z 640 $< --out $@

.PHONY: rgpad pad-check
rgpad: $(PAD_OPK) $(PAD_ART) dist/rgpad-usb

dist/rgpad-usb: build/rgpad-usb
	@mkdir -p dist
	cp $< $@

$(PAD_OPK): build/rgpad build/pad build/banner.png packaging/default.gcw0.desktop packaging/rgpad.png LICENSE packaging/LICENSE-XID
	@mkdir -p dist
	mksquashfs $^ $@ -noappend -all-root -no-xattrs -comp gzip -quiet

pad-check: rgpad
	file $(PAD_ART) | grep -F 'PNG image data, 640 x 480'
	cc -Wall -Wextra scripts/pad-vectors.c -o build/pad-vectors
	./build/pad-vectors
	./scripts/verify.sh $(PAD_OPK) "$(LLVM)/llvm-readelf"

.PHONY: pad-install pad-art pad-remove xid-test
pad-art: $(PAD_ART)
	./scripts/adam-install.sh artwork

pad-install: pad-check
	./scripts/adam-install.sh install

pad-remove:
	./scripts/adam-install.sh remove

build/xid-test: scripts/xid-test.c src/xid.h src/report.h Makefile
	@mkdir -p build
	cc -I$(shell brew --prefix libusb)/include/libusb-1.0 -L$(shell brew --prefix libusb)/lib $< -lusb-1.0 -o $@

xid-test: build/xid-test
	./build/xid-test

.PHONY: pad-bundle
pad-bundle: test
	rm -f dist/rgpad-adam.zip
	COPYFILE_DISABLE=1 zip -q -X dist/rgpad-adam.zip $(BUNDLE)
	unzip -tq dist/rgpad-adam.zip

# Extract the launcher wordmark. A zero crop offset centers the crop in sips.
build/banner.png: $(PAD_ART) Makefile
	@mkdir -p build
	sips -c 94 640 --cropOffset 1 0 $< --out $@

build/banner.bmp: build/banner.png
	sips -s format bmp $< --out $@

.PHONY: demo demo-test
$(DEMO)/Contents/MacOS/RGPadDemo: mac/Demo.m mac/Info.plist build/banner.png Makefile
	mkdir -p $(@D) $(DEMO)/Contents/Resources
	cp mac/Info.plist $(DEMO)/Contents/
	cp build/banner.png $(DEMO)/Contents/Resources/
	cc -fobjc-arc -Wall -O2 $< -framework Cocoa -framework IOKit -o $@
	codesign --force --sign - $(DEMO)

demo-test: $(DEMO)/Contents/MacOS/RGPadDemo
	$< --test

demo: demo-test
	open $(DEMO)
