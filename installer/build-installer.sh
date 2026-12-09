#!/bin/bash
# Builds one macOS installer (.pkg) holding everything a Tonkori DAW build ships:
#   Tonkori DAW.app                 -> /Applications (the shortcut booklet, fonts and spaces are inside it)
#   Tonkori Notes.component (AU)    -> /Library/Audio/Plug-Ins/Components
#   Tonkori Notes.vst3              -> /Library/Audio/Plug-Ins/VST3
#   the booklet (PDF), the release notes and this build's test reports -> /Users/Shared/Tonkori DAW
# Each part is a choice in the installer (all on by default). Run on macOS after the app is built and signed.
#   installer/build-installer.sh <path to Tonkori DAW.app> <version> <build number> <output .pkg> <folder of documents>
set -euo pipefail
APP="$1"; VERSION="$2"; BUILD="$3"; OUT="$4"; DOCS="$5"
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
PLUG="$APP/Contents/Resources/Plug-Ins"
ID="com.tonkori.daw"
PB=/usr/libexec/PlistBuddy

# Each part's package holds only the thing itself and names the folder it goes into, as a package made from one
# bundle does: no folder above it is in the package. (The build then runs the installer and checks that the Mac's own
# folders have the permissions they had.)
mkdir -p "$WORK/app" "$WORK/au" "$WORK/vst3" "$WORK/docs" "$WORK/pkgs" "$WORK/res"
ditto "$APP" "$WORK/app/Tonkori DAW.app"
ditto "$PLUG/Components/Tonkori Notes.component" "$WORK/au/Tonkori Notes.component"
ditto "$PLUG/VST3/Tonkori Notes.vst3" "$WORK/vst3/Tonkori Notes.vst3"

# the payload of a package, listed to a file first: a pipe into "grep -q" ends early and, with pipefail, reads as a failure
holds () {  # package path-in-payload
    pkgutil --payload-files "$1" > "$WORK/payload.txt"
    grep -qxF "./$2" "$WORK/payload.txt" || { echo "missing $2 in $(basename "$1")"; exit 1; }
}

# each bundle goes exactly where it is put (the installer would otherwise "relocate" it to an older copy elsewhere),
# whatever version is there already, and replaces that copy whole
component () {  # root identifier name bundle folder-it-goes-into
    local plist="$WORK/$3.plist"
    pkgbuild --analyze --root "$1" "$plist"
    local i=0
    while "$PB" -c "Print :$i:RootRelativeBundlePath" "$plist" > /dev/null 2>&1; do
        "$PB" -c "Set :$i:BundleIsRelocatable false" "$plist" 2> /dev/null || "$PB" -c "Add :$i:BundleIsRelocatable bool false" "$plist"
        "$PB" -c "Set :$i:BundleIsVersionChecked false" "$plist" 2> /dev/null || "$PB" -c "Add :$i:BundleIsVersionChecked bool false" "$plist"
        "$PB" -c "Set :$i:BundleOverwriteAction upgrade" "$plist" 2> /dev/null || "$PB" -c "Add :$i:BundleOverwriteAction string upgrade" "$plist"
        i=$((i + 1))
    done
    [ "$i" -gt 0 ] || { echo "no bundle found in $3"; exit 1; }
    pkgbuild --root "$1" --component-plist "$plist" --identifier "$2" --version "$VERSION.$BUILD" --install-location "$5" "$WORK/pkgs/$3.pkg"
    holds "$WORK/pkgs/$3.pkg" "$4"
}
component "$WORK/app"  "$ID.app"         app        "Tonkori DAW.app"           "/Applications"
component "$WORK/au"   "$ID.notes.au"    notes-au   "Tonkori Notes.component"   "/Library/Audio/Plug-Ins/Components"
component "$WORK/vst3" "$ID.notes.vst3"  notes-vst3 "Tonkori Notes.vst3"        "/Library/Audio/Plug-Ins/VST3"

# the documents: plain files, put in a folder of their own
cp "$DOCS"/* "$WORK/docs/"
chmod 755 "$WORK/docs"; chmod 644 "$WORK/docs"/*      # readable by every user of the Mac, whatever the build's temp folders were
[ -f "$WORK/docs/Tonkori-DAW-Shortcuts.pdf" ] || { echo "the shortcut booklet is not among the documents"; exit 1; }
pkgbuild --root "$WORK/docs" --identifier "$ID.documents" --version "$VERSION.$BUILD" --install-location "/Users/Shared/Tonkori DAW" "$WORK/pkgs/documents.pkg"
holds "$WORK/pkgs/documents.pkg" "Tonkori-DAW-Shortcuts.pdf"

sed -e "s/@VERSION@/$VERSION/g" -e "s/@BUILD@/$BUILD/g" "$HERE/welcome.html" > "$WORK/res/welcome.html"
sed -e "s/@VERSION@/$VERSION/g" -e "s/@BUILD@/$BUILD/g" "$HERE/distribution.xml" > "$WORK/distribution.xml"
cp "$HERE/conclusion.html" "$WORK/res/conclusion.html"

productbuild --distribution "$WORK/distribution.xml" --resources "$WORK/res" --package-path "$WORK/pkgs" "$OUT"
pkgutil --check-signature "$OUT" || true            # unsigned (no Developer ID): reported, not fatal
# the finished installer holds all four parts
pkgutil --expand "$OUT" "$WORK/expanded"
for part in app notes-au notes-vst3 documents; do [ -d "$WORK/expanded/$part.pkg" ] || { echo "installer lacks $part"; exit 1; }; done
ls -l "$OUT"
