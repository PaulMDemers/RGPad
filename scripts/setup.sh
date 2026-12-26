#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
brew install llvm lld squashfs
mkdir -p .tools
cd .tools
target=mipsel-gcw0-linux-uclibc
sdk=${target}_sdk-buildroot
if [ ! -f sdk.tar.gz ]; then
  curl -fsSL --retry 3 "https://github.com/glebm/od-buildroot/releases/download/2020-04-05-rg350-alpha/$sdk.tar.gz" -o sdk.tar.gz.part
  mv sdk.tar.gz.part sdk.tar.gz
fi
echo '47f18f3fd20a91096d1137184b15d3c298705d62d0e87ff438c50a4c99e2eff1  sdk.tar.gz' | shasum -a 256 -c -
# Skip Linux host tools and case-sensitive terminfo data on macOS.
tar -xzf sdk.tar.gz "$sdk/$target/sysroot/usr/include" "$sdk/$target/sysroot/usr/lib" "$sdk/$target/sysroot/lib" "$sdk/lib/gcc/$target/5.5.0"
