#!/bin/bash
# Makes a release tarball for the installer (https://borris84.github.io/ampersand/):
#
#   scripts/package-release.sh <version> <arch> <build dir> <out dir>
#
# <out dir>/amp-hub-<version>-<arch>.tar.gz holds amp-hub-<version>-<arch>/ with:
#   bin/          amp-hub, amp-hub-rx
#   lib/          Piper's libraries (libpiper, onnxruntime)
#   share/piper/  Piper's voice (en_US-amy-low) and espeak-ng-data
#   etc/          amp-hub.env (the example settings), amp-hub.service
#   VERSION
set -euo pipefail
NAME=amp-hub
VERSION=$1
ARCH=$2
BUILD=$(readlink -f "$3")
mkdir -p "$4"
OUT=$(readlink -f "$4")
cd "$(dirname "$0")/.."
DIR="$OUT/$NAME-$VERSION-$ARCH"
rm -rf -- "${DIR:?}"
mkdir -p "$DIR/bin" "$DIR/lib" "$DIR/share/piper" "$DIR/etc"
install -m 755 "$BUILD/$NAME" "$BUILD/$NAME-rx" "$DIR/bin/"
# Piper: the libraries the build was linked with
cp -a "$BUILD"/libpiper/libpiper.so "$DIR/lib/"
cp -a "$BUILD"/libpiper/lib/libonnxruntime*.so* "$DIR/lib/"
# ... and its voice (fetched here if the build didn't)
if [ ! -d "$BUILD/libpiper-etc" ]; then
    wget -q https://ampersand-asl.s3.us-west-1.amazonaws.com/releases/libpiper-etc.tar.gz \
        -O "$BUILD/libpiper-etc.tar.gz"
    tar -xzf "$BUILD/libpiper-etc.tar.gz" -C "$BUILD"
fi
cp -a "$BUILD"/libpiper-etc/. "$DIR/share/piper/"
cp etc/$NAME.env etc/$NAME.service "$DIR/etc/"
cp amp-core/src/rnnoise/COPYING "$DIR/LICENSE.rnnoise"
echo "$VERSION" > "$DIR/VERSION"
tar -czf "$OUT/$NAME-$VERSION-$ARCH.tar.gz" -C "$OUT" "$NAME-$VERSION-$ARCH"
rm -rf -- "${DIR:?}"
echo "$OUT/$NAME-$VERSION-$ARCH.tar.gz"
