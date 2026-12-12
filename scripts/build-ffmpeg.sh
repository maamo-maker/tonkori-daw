#!/usr/bin/env bash
# Builds the pinned FFmpeg as static libraries into libs/ffmpeg-install, with LAME (MP3) and
# Opus built from their pinned sources beside it. Decoders for the formats other DAWs accept;
# encoders for ProRes, DNxHR and DNxHD, MPEG-2 (IMX, in MXF D-10), H.264/HEVC (VideoToolbox on macOS), PCM in WAV, AIFF, CAF and
# W64, FLAC, ALAC, AAC, MP3 and Opus. LGPL throughout (LAME is LGPL, Opus BSD): no GPL parts.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT/libs/ffmpeg"
OUT="$ROOT/libs/ffmpeg-install"
DEPS="$ROOT/libs/codec-deps"
URL=$(awk '$1=="ffmpeg"{print $2}' "$ROOT/deps.lock")
REV=$(awk '$1=="ffmpeg"{print $3}' "$ROOT/deps.lock")
OPUS_URL=$(awk '$1=="opus"{print $2}' "$ROOT/deps.lock")
OPUS_REV=$(awk '$1=="opus"{print $3}' "$ROOT/deps.lock")
LAME_URL=$(awk '$1=="lame"{print $2}' "$ROOT/deps.lock")
LAME_SHA=$(awk '$1=="lame"{print $3}' "$ROOT/deps.lock")
# what was built: the pinned sources and this script (its encoder lists)
STAMP="$REV $OPUS_REV $LAME_SHA $(shasum -a 256 "$0" 2>/dev/null | cut -c1-16 || sha256sum "$0" | cut -c1-16)"

if [ -f "$OUT/.rev" ] && [ "$(cat "$OUT/.rev")" = "$STAMP" ]; then
    echo "FFmpeg $REV already built"; exit 0
fi

case "$(uname -s)" in
    Darwin) DEPS_CFLAGS="-mmacosx-version-min=13.0 -arch arm64"; export MACOSX_DEPLOYMENT_TARGET=13.0
            command -v pkg-config >/dev/null || brew install -q pkgconf ;;     # FFmpeg finds Opus through it
    *)      DEPS_CFLAGS="-fPIC" ;;
esac
JOBS=$( (sysctl -n hw.ncpu 2>/dev/null || nproc) )
rm -rf "$DEPS" && mkdir -p "$DEPS/src"

# Opus, from its pinned commit (CMake, static)
git init -q "$DEPS/src/opus"
git -C "$DEPS/src/opus" remote add origin "$OPUS_URL"
git -C "$DEPS/src/opus" fetch -q --depth 1 origin "$OPUS_REV"
git -C "$DEPS/src/opus" checkout -q FETCH_HEAD
cmake -S "$DEPS/src/opus" -B "$DEPS/src/opus-build" -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DOPUS_BUILD_TESTING=OFF -DOPUS_BUILD_PROGRAMS=OFF \
      -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_INSTALL_PREFIX="$DEPS" -DCMAKE_INSTALL_LIBDIR=lib >/dev/null
cmake --build "$DEPS/src/opus-build" -j"$JOBS" >/dev/null
cmake --install "$DEPS/src/opus-build" >/dev/null

# LAME, from the release tarball, checked against its SHA-256 (or a copy already in libs/codec-sources)
LAME_TGZ="$ROOT/libs/codec-sources/$(basename "$LAME_URL")"
if [ ! -f "$LAME_TGZ" ]; then mkdir -p "$(dirname "$LAME_TGZ")"; curl -fsSL --retry 3 -o "$LAME_TGZ" "$LAME_URL"; fi
echo "${LAME_SHA#sha256:}  $LAME_TGZ" | (shasum -a 256 -c - 2>/dev/null || sha256sum -c -) >/dev/null || { echo "LAME tarball checksum mismatch"; rm -f "$LAME_TGZ"; exit 1; }
tar -xzf "$LAME_TGZ" -C "$DEPS/src"
( cd "$DEPS/src"/lame-* && CFLAGS="-O2 $DEPS_CFLAGS" ./configure --prefix="$DEPS" --disable-shared --enable-static --disable-frontend --disable-decoder --disable-gtktest >/dev/null && make -j"$JOBS" >/dev/null && make install >/dev/null )

if [ ! -d "$SRC/.git" ] || [ "$(git -C "$SRC" rev-parse HEAD 2>/dev/null)" != "$REV" ]; then
    rm -rf "$SRC"
    git init -q "$SRC"
    git -C "$SRC" remote add origin "$URL"
    git -C "$SRC" fetch -q --depth 1 origin "$REV"
    git -C "$SRC" checkout -q FETCH_HEAD
fi

DECODERS="prores,dnxhd,h264,hevc,mpeg1video,mpeg2video,mpeg4,mjpeg,dvvideo,vp8,vp9,av1,png,rawvideo,v210,v210x,ffv1,cfhd,hap,qtrle,targa,tiff,\
pcm_s16le,pcm_s16be,pcm_s24le,pcm_s24be,pcm_s32le,pcm_s32be,pcm_f32le,pcm_f32be,pcm_f64le,pcm_f64be,pcm_s24daud,pcm_bluray,pcm_dvd,\
aac,aac_latm,ac3,eac3,mp2,mp3,alac,flac,opus,vorbis,dca,truehd,mlp"
DEMUXERS="mov,matroska,avi,mxf,mpegts,mpegps,mpegvideo,dv,h264,hevc,m4v,flv,asf,wav,aiff,mjpeg,image2"
PARSERS="h264,hevc,mpegvideo,mpeg4video,mjpeg,dvbsub,aac,ac3,mpegaudio,dnxhd,prores,vp8,vp9,av1,opus,vorbis,flac,dca,mlp"
ENCODERS="prores_ks,dnxhd,mpeg2video,pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le,pcm_f64le,pcm_s16be,pcm_s24be,pcm_s32be,pcm_f32be,pcm_f64be,aac,png,\
flac,alac,libmp3lame,libopus"
MUXERS="mov,mp4,ipod,mxf,mxf_d10,mxf_opatom,matroska,wav,w64,aiff,caf,flac,mp3,ogg,opus"
DEMUXERS="$DEMUXERS,caf,w64,flac,mp3,ogg,aac"

EXTRA=()
case "$(uname -s)" in
    Darwin)
        ENCODERS="$ENCODERS,h264_videotoolbox,hevc_videotoolbox,prores_videotoolbox,aac_at"
        EXTRA+=(--enable-videotoolbox --enable-audiotoolbox --arch=arm64 --extra-cflags=-mmacosx-version-min=13.0)
        ;;
esac

export PKG_CONFIG_PATH="$DEPS/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
cd "$SRC"
make distclean >/dev/null 2>&1 || true
./configure --prefix="$OUT" \
    --enable-static --disable-shared --enable-pic \
    --disable-programs --disable-doc --disable-avdevice --disable-avfilter --disable-debug --disable-network --disable-autodetect \
    --disable-everything --enable-zlib \
    --enable-avcodec --enable-avformat --enable-avutil --enable-swscale --enable-swresample \
    --enable-protocol=file \
    --enable-decoder="$DECODERS" --enable-demuxer="$DEMUXERS" --enable-parser="$PARSERS" \
    --enable-encoder="$ENCODERS" --enable-muxer="$MUXERS" \
    --enable-bsf=h264_mp4toannexb,hevc_mp4toannexb,aac_adtstoasc,extract_extradata \
    --enable-libmp3lame --enable-libopus \
    --pkg-config-flags=--static --extra-cflags="-I$DEPS/include" --extra-ldflags="-L$DEPS/lib" \
    ${EXTRA[@]+"${EXTRA[@]}"} >"$OUT.configure.log" 2>&1 || { tail -40 "$OUT.configure.log"; tail -60 ffbuild/config.log; exit 1; }

make -j"$JOBS" >/dev/null 2>"$OUT.log" || { tail -40 "$OUT.log"; exit 1; }
make install >/dev/null 2>&1
echo "$STAMP" > "$OUT/.rev"
echo "FFmpeg built into $OUT"
