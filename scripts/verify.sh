#!/bin/sh
set -eu
opk=$1
readelf=$2
for f in build/rgpad build/pad build/banner.png packaging/default.gcw0.desktop packaging/rgpad.png LICENSE packaging/LICENSE-XID; do
    unsquashfs -cat "$opk" "${f##*/}" | cmp - "$f"
done
cmp build/rgpad-usb dist/rgpad-usb
for f in build/rgpad build/pad dist/rgpad-usb; do
    info=$("$readelf" -hlAd "$f")
    for pattern in 'ELF32' 'little endian' 'o32, mips32r2' 'FP ABI: Hard float'; do
        printf '%s\n' "$info" | grep -Fq "$pattern" || { echo "$f missing $pattern" >&2; exit 1; }
    done
    if [ "$f" = build/rgpad ]; then
        for pattern in '/lib/ld-uClibc.so.0' '[libSDL-1.2.so.0]' '[libSDL_image-1.2.so.0]' '[libSDL_ttf-2.0.so.0]'; do
            printf '%s\n' "$info" | grep -Fq "$pattern" || { echo "$f missing $pattern" >&2; exit 1; }
        done
    elif printf '%s\n' "$info" | grep -q 'NEEDED'; then
        echo "Expected a static binary for $f" >&2
        exit 1
    fi
done
echo "OPK contents and MIPS binaries verified."
