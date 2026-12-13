#!/bin/bash
# Builds amp-load (tools/load-test/amp-load) from this amp-hub checkout, which
# needs its submodules. On Debian or Ubuntu:
#
#   sudo apt install g++ git libopus-dev libgsm1-dev
#   git clone --recurse-submodules -b codec-48k https://github.com/borris84/amp-hub
#   amp-hub/tools/load-test/build.sh
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE/../.."
[ -f amp-core/src/tools/amp-load.cpp ] || { 
    echo "amp-core/src/tools/amp-load.cpp isn't here: git submodule update --init --recursive"; exit 1; }
C=amp-core/src
K=kc1fsz-tools-cpp/src
OBJ=$(mktemp -d)
trap 'rm -rf "$OBJ"' EXIT
echo "Building amp-load..."
for f in kc1fsz-tools-cpp/src/md5/md5c.c ed25519/src/*.c g726-codec/src/g711.c g726-codec/src/g72x.c \
         g726-codec/src/g726_32.c libg722/g722_encode.c libg722/g722_decode.c; do
    gcc -O2 -c -Ikc1fsz-tools-cpp/include -Ig726-codec/src -Ilibg722 -Ied25519/src \
        -o "$OBJ/$(echo $f | tr / _).o" $f
done
c++ -std=c++23 -O2 -Wall \
    -I$C -Iamp-core/include -Ikc1fsz-tools-cpp/include -Iitu-g711-codec/src -Icmsis-dsp-mock/include \
    -Ied25519/src -Ig726-codec/src -Ilibg722 -Ijson/include \
    -o "$HERE/amp-load" \
    $C/tools/amp-load.cpp \
    $C/LineIAX2.cpp $C/PrivateNodes.cpp $C/LineIAX2_base.cpp $C/IAX2Util.cpp $C/IAX2FrameFull.cpp \
    $C/Message.cpp $C/Line.cpp $C/EventLoop.cpp $C/BridgeOut.cpp $C/Resampler.cpp \
    $C/Transcoder_G711_ULAW.cpp $C/Transcoder_SLIN_8K.cpp $C/Transcoder_SLIN_16K.cpp \
    $C/Transcoder_SLIN_48K.cpp $C/Transcoder_G726.cpp $C/Transcoder_G722.cpp $C/Transcoder_Opus.cpp \
    $C/Transcoder_GSM.cpp \
    $K/Common.cpp $K/NetUtils.cpp $K/MicroDNS.cpp $K/StdPollTimer.cpp $K/TaggedBuffer.cpp \
    $K/fixed_math.cpp $K/linux/StdClock.cpp $K/linux/MTLog.cpp \
    itu-g711-codec/src/codec.cpp cmsis-dsp-mock/src/main.cpp cmsis-dsp-mock/src/main-float.cpp \
    "$OBJ"/*.o -lopus -lgsm -lpthread
echo "Built $HERE/amp-load"
