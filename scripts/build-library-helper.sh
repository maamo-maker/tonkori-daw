#!/usr/bin/env bash
# Builds Tonkori Library, the reader of Tonkori LLM's shelves (src/llm/library/helper), with the five libraries under it at
# the versions pinned in deps.lock, all inside the program, into library-helper/. CI and local builds use it; you never need
# to run it by hand. The libraries are built once per pin, the program again whenever its own source changes.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/library-helper"; WORK="$OUT/work"; PRE="$WORK/prefix"
sum () { cat "$@" | (shasum -a 256 2>/dev/null || sha256sum) | cut -c1-16; }
sha () { (shasum -a 256 "$1" 2>/dev/null || sha256sum "$1") | cut -d' ' -f1; }
JOBS="$( (sysctl -n hw.ncpu 2>/dev/null || nproc) )"
PINS="$(grep -E '^(libzim|xapian_core|icu|icu_data|zstd|xz) ' "$ROOT/deps.lock")"
LIBSTAMP="$(printf '%s' "$PINS" | (shasum -a 256 2>/dev/null || sha256sum) | cut -c1-16) $(sed -n '/^# LIBRARIES/,/^# THE PROGRAM/p' "$0" | (shasum -a 256 2>/dev/null || sha256sum) | cut -c1-16)"
STAMP="$LIBSTAMP $(sum "$ROOT"/src/llm/library/helper/* "$ROOT"/src/llm/library/PlainText.h)"
if [ -f "$OUT/.stamp" ] && [ "$(cat "$OUT/.stamp")" = "$STAMP" ] && [ -x "$OUT/Tonkori Library" ]; then
    echo "Tonkori Library already built"; exit 0
fi
mkdir -p "$WORK" "$PRE"

# fetch NAME FILE: from the address in deps.lock, else from Ubuntu's archive of the same file; kept only with its SHA-256
fetch () {
    local url want f="$WORK/$2"
    url=$(printf '%s\n' "$PINS" | awk -v n="$1" '$1==n{print $2}'); want=$(printf '%s\n' "$PINS" | awk -v n="$1" '$1==n{sub("sha256:","",$3); print $3}')
    [ -f "$f" ] && [ "$(sha "$f")" = "$want" ] && return 0
    for u in "$url" ${3:-}; do
        curl -fsSL --retry 3 --connect-timeout 30 -o "$f.part" "$u" || continue
        if [ "$(sha "$f.part")" = "$want" ]; then mv "$f.part" "$f"; return 0; fi
        echo "$u is not the file deps.lock names"; rm -f "$f.part"
    done
    echo "$1 could not be fetched"; exit 1
}
quiet () { local log="$WORK/$1.log"; shift; "$@" > "$log" 2>&1 || { tail -40 "$log"; exit 1; }; }

# LIBRARIES
if [ ! -f "$WORK/.libs" ] || [ "$(cat "$WORK/.libs")" != "$LIBSTAMP" ]; then
    rm -rf "$PRE" "$WORK/src" && mkdir -p "$PRE" "$WORK/src"
    fetch zstd zstd.tar.gz; fetch xz xz.tar.xz; fetch icu icu.tgz; fetch icu_data icu-data.zip; fetch libzim libzim.tar.gz
    fetch xapian_core xapian.tar.xz http://archive.ubuntu.com/ubuntu/pool/universe/x/xapian-core/xapian-core_1.4.33.orig.tar.xz
    cd "$WORK/src"
    for f in zstd.tar.gz xz.tar.xz icu.tgz libzim.tar.gz xapian.tar.xz; do tar xf "$WORK/$f"; done
    export CFLAGS="-O2 -fPIC" CXXFLAGS="-O2 -fPIC"
    HOSTARGS=(); CM=(-DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PRE" -DCMAKE_INSTALL_LIBDIR=lib -DBUILD_SHARED_LIBS=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON)
    if [ "$(uname -s)" = Darwin ]; then
        export MACOSX_DEPLOYMENT_TARGET=13.0 CFLAGS="-O2 -arch arm64 -mmacosx-version-min=13.0" CXXFLAGS="-O2 -arch arm64 -mmacosx-version-min=13.0" LDFLAGS="-arch arm64 -mmacosx-version-min=13.0"
        CM+=(-DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0)
    fi
    echo "zstd";   quiet zstd-c cmake -S zstd-*/build/cmake -B zstd-b "${CM[@]}" -DZSTD_BUILD_PROGRAMS=OFF -DZSTD_BUILD_SHARED=OFF -DZSTD_BUILD_STATIC=ON -DZSTD_LEGACY_SUPPORT=OFF
                   quiet zstd cmake --build zstd-b -j "$JOBS" --target install
    echo "liblzma"; quiet xz-c cmake -S xz-* -B xz-b "${CM[@]}" -DXZ_NLS=OFF -DXZ_DOC=OFF -DXZ_TOOL_XZ=OFF -DXZ_TOOL_XZDEC=OFF -DXZ_TOOL_LZMADEC=OFF -DXZ_TOOL_LZMAINFO=OFF -DXZ_TOOL_SCRIPTS=OFF -DBUILD_TESTING=OFF
                   quiet xz cmake --build xz-b -j "$JOBS" --target install
    # ICU with only the data the reader uses (taking accents off, and normalising), not its 30 MB for every language
    echo "ICU";    rm -rf icu/source/data && (cd icu/source && unzip -q "$WORK/icu-data.zip")
    cat > icu-filter.json <<'JSON'
{ "localeFilter": { "filterType": "language", "includelist": [ "en", "fr" ] },
  "featureFilters": { "brkitr_dictionaries": "exclude", "brkitr_rules": "exclude", "brkitr_tree": "exclude", "brkitr_lstm": "exclude", "brkitr_adaboost": "exclude", "cnvalias": "include",
    "coll_tree": "exclude", "coll_ucadata": "exclude", "confusables": "exclude", "conversion_mappings": "exclude", "curr_supplemental": "exclude", "curr_tree": "exclude",
    "lang_tree": "exclude", "region_tree": "exclude", "rbnf_tree": "exclude", "stringprep": "exclude", "unames": "exclude", "unit_tree": "exclude", "zone_tree": "exclude", "zone_supplemental": "exclude" } }
JSON
    (cd icu/source && ICU_DATA_FILTER_FILE="$WORK/src/icu-filter.json" quiet icu-c ./configure --prefix="$PRE" --enable-static --disable-shared --with-data-packaging=static --disable-tests --disable-samples --disable-extras --disable-icuio --disable-layoutex)
    (cd icu/source && quiet icu make -j "$JOBS" && quiet icu-i make install)
    echo "Xapian"; (cd xapian-core-* && quiet xapian-c ./configure --prefix="$PRE" --enable-static --disable-shared --disable-documentation --disable-backend-chert --disable-backend-remote && quiet xapian make -j "$JOBS" && quiet xapian-i make install)
    echo "libzim"; [ -x "$WORK/py/bin/meson" ] || { python3 -m venv "$WORK/py" && quiet meson-i "$WORK/py/bin/python" -m pip install -q meson==1.9.1 ninja==1.13.0; }
    export PKG_CONFIG_PATH="$PRE/lib/pkgconfig" PATH="$WORK/py/bin:$PATH"
    # the reader only: it cannot write a file of that kind
    (cd libzim-* && quiet zim-c meson setup ../zim-b --wrap-mode=nodownload --prefix="$PRE" --libdir=lib --buildtype=release --default-library=static -Dstatic-linkage=true -Dwerror=false -Dexamples=false -Dtests=false -Ddoc=false -Dwithout_writer=true)
    quiet zim ninja -C zim-b install
    cd "$ROOT"
    unset CFLAGS CXXFLAGS LDFLAGS
    printf '%s' "$LIBSTAMP" > "$WORK/.libs"
fi

# THE PROGRAM
ARGS=(-S "$ROOT/src/llm/library/helper" -B "$WORK/build" -DLIBRARY_PREFIX="$PRE" -DCMAKE_BUILD_TYPE=Release)
command -v ninja >/dev/null && ARGS+=(-G Ninja)
[ "$(uname -s)" = Darwin ] && ARGS+=(-DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0)
quiet program-c cmake "${ARGS[@]}"
cmake --build "$WORK/build" -j "$JOBS"
rm -f "$OUT/Tonkori Library"
cp "$WORK/build/out/Tonkori Library" "$OUT/Tonkori Library"
strip -S "$OUT/Tonkori Library" 2>/dev/null || true         # the debug information only
mkdir -p "$OUT/licences"
cp "$WORK"/src/libzim-*/COPYING      "$OUT/licences/libzim - GPL-2.0-or-later.txt"
cp "$WORK"/src/xapian-core-*/COPYING "$OUT/licences/Xapian - GPL-2.0-or-later.txt"
cp "$WORK"/src/icu/LICENSE           "$OUT/licences/ICU - Unicode-3.0.txt"
cp "$WORK"/src/zstd-*/LICENSE        "$OUT/licences/zstd - BSD-3-Clause.txt"
cp "$WORK"/src/xz-*/COPYING          "$OUT/licences/liblzma - 0BSD.txt"
echo "$STAMP" > "$OUT/.stamp"
ls -la "$OUT"
