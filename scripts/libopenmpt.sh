#!/bin/zsh
# libopenmpt.sh: downloads libopenmpt 0.8.11 (BSD licence), checks it and builds it for the Vita as port/build.py expects it,
# in tools/libopenmpt-src/vita/ (OUT=<folder> for another place). Needs VitaSDK in $VITASDK or tools/vitasdk. Takes a few minutes.
set -e
T="${0:A:h:h}/tools"; SDK=${VITASDK:-$T/vitasdk}; N=libopenmpt-0.8.11+release; OUT=${OUT:-$T/libopenmpt-src/vita}
mkdir -p "$T/libopenmpt-src"; cd "$T/libopenmpt-src"
[ -f $N.makefile.tar.gz ] || curl -fsSL -o $N.makefile.tar.gz "https://lib.openmpt.org/files/libopenmpt/src/$N.makefile.tar.gz"
echo "ae4066f3b1d2d1dd7989d6cefd94a01a3b4c4ef486a534e4bdb3a70eaad755ca  $N.makefile.tar.gz" | shasum -a 256 -c
rm -rf "$OUT.new"; mkdir -p "$OUT.new"; tar xzf $N.makefile.tar.gz -C "$OUT.new" --strip-components 1
cat > "$OUT.new/build/make/config-vita.mk" <<EOF
CC = $SDK/bin/arm-vita-eabi-gcc
CXX = $SDK/bin/arm-vita-eabi-g++
LD = $SDK/bin/arm-vita-eabi-g++
AR = $SDK/bin/arm-vita-eabi-gcc-ar
CXXFLAGS += -std=gnu++20 -fexceptions -frtti -mtune=cortex-a9 -mfpu=neon -ffunction-sections -fdata-sections -w
CFLAGS += -std=gnu17 -mtune=cortex-a9 -mfpu=neon -ffunction-sections -fdata-sections -w
LDLIBS += -lm
ARFLAGS := rcs
EOF
# Only the library: no decoders of other libraries (MO3 uses the ones built in), no player, no tests.
(cd "$OUT.new" && make CONFIG=vita NO_ZLIB=1 NO_MPG123=1 NO_OGG=1 NO_VORBIS=1 NO_VORBISFILE=1 NO_PORTAUDIO=1 NO_PORTAUDIOCPP=1 \
    NO_PULSEAUDIO=1 NO_SDL2=1 NO_FLAC=1 NO_SNDFILE=1 SHARED_LIB=0 STATIC_LIB=1 OPENMPT123=0 EXAMPLES=0 TEST=0 CHECKED=0 \
    OPTIMIZE=vectorize DEBUG=0 -j4 bin/libopenmpt.a > make.log 2>&1) || { tail -5 "$OUT.new/make.log"; exit 1; }
rm -rf "$OUT"; mv "$OUT.new" "$OUT"; ls -la "$OUT/bin/libopenmpt.a"
