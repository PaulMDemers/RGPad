#!/bin/sh
# One-time provisioning from macOS. Run on a trusted USB connection in Adam ECM mode.
set -eu
cd "$(dirname "$0")/.."
remote() { scripts/adam-ssh.sh "$@"; }
admin() {
    if [ -n "${RGPAD_SUDO_ASKPASS:-}" ]; then
        "$RGPAD_SUDO_ASKPASS" | remote "sudo -S -p '' sh -c '$1'"
    else
        remote -tt "sudo sh -c '$1'"
    fi
}
root=/media/data/.rgpad-usb
helper=/run/rgpad-bin/rgpad-usb
boot=/usr/local/etc/init.d/S85rgpad-stage
opk=/media/data/apps/rgpad.opk
art=/media/data/apps/.previews/rgpad.png
upload_art() {
    size=$(wc -c < dist/rgpad.png | tr -d ' ')
    test "$size" -gt 0
    remote "set -eu
        test -f $opk
        mkdir -p ${art%/*}
        tmp=\$(mktemp ${art%/*}/.rgpad.XXXXXX)
        trap 'rm -f \"\$tmp\"' EXIT
        cat >\$tmp
        test \$(wc -c <\$tmp) -eq $size
        chmod 644 \$tmp
        mv \$tmp $art
        sync
        cat $art" < dist/rgpad.png | cmp - dist/rgpad.png
    echo "Verified $art. Press R2 in SimpleMenu to refresh Apps."
}
if [ "${1:-}" = artwork ]; then
    upload_art
    exit 0
fi
remote 'if pidof rgpad rgpad-usb >/dev/null; then echo "Exit RGPad first." >&2; exit 1; fi'
case "${1:-}" in
install)
    stage=$(COPYFILE_DISABLE=1 tar -cf - -C dist rgpad.opk rgpad-usb -C ../scripts rgpad-stage |
        remote 'set -e; d=$(mktemp -d /media/data/apps/.rgpad.XXXXXX); cd "$d"; tar -xf -; echo "$d"')
    case "$stage" in /media/data/apps/.rgpad.??????) ;; *) exit 1;; esac
    remote "cat $stage/rgpad.opk" | cmp - dist/rgpad.opk
    remote "cat $stage/rgpad-usb" | cmp - dist/rgpad-usb
    digest=$(shasum -a 256 dist/rgpad-usb | cut -d " " -f 1)
    boot_digest=$(shasum -a 256 scripts/rgpad-stage | cut -d " " -f 1)
    if remote "cat $boot" 2>/dev/null | cmp -s - scripts/rgpad-stage &&
       remote "cat $root/rgpad-usb" 2>/dev/null | cmp -s - dist/rgpad-usb &&
       remote "test -u $helper && test -x $helper && cat $helper" | cmp -s - dist/rgpad-usb; then
        echo "On-demand helper is current."
    else
        admin "set -e
test ! -L $root
mkdir -p $root
chown root:root $root
chmod 755 $root
install -m 600 $stage/rgpad-usb $root/new
echo \"$digest  $root/new\" | sha256sum -c -
chmod 755 $root/new
install -m 600 $stage/rgpad-stage $root/stage
echo \"$boot_digest  $root/stage\" | sha256sum -c -
chmod 755 $root/stage
mv -f $root/new $root/rgpad-usb
mv -f $root/stage $boot
$boot start"
    fi
    remote "test -x $helper && test -u $helper && cat $helper" | cmp - dist/rgpad-usb
    remote "set -e; mv $stage/rgpad.opk $opk; rm $stage/rgpad-usb $stage/rgpad-stage; rmdir $stage; sync; opkinfo $opk"
    upload_art
    ;;
remove)
    admin "set -e
rm -f $boot $root/rgpad-usb
if grep -q \"^rgpad-bin /var/run/rgpad-bin tmpfs \" /proc/mounts; then umount /run/rgpad-bin; fi
if test -d /run/rgpad-bin; then rmdir /run/rgpad-bin; fi
if test -d $root; then rmdir $root; fi"
    remote "rm -f $opk $art; sync"
    ;;
*) exit 2;;
esac
