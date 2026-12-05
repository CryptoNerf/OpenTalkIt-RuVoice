#!/usr/bin/env bash
# scripts/package.sh RID LIBTISPEECH [VERSION]
#
# Publishes OpenTalkIt+RuVoice for one runtime identifier and zips it into
# dist/OpenTalkIt-RuVoice-<os>.zip, laid out like glebasos's OpenTalkIt
# releases:
#   win-x64, linux-x64   one self-contained executable, the native libraries
#                        in native/ beside it, README.txt
#   osx-arm64, osx-x64   OpenTalkIt+RuVoice.app (ad-hoc signed), README.txt
#
# LIBTISPEECH is the portable engine library made by
# TalkIt_OSS/tools/build_release.sh for the same RID; the host's own CMake
# build is switched off so a release never depends on the build machine.
# VERSION is the release tag (v1.2.3-ru.1) or omitted for a dev build.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
RID="${1:?usage: package.sh RID LIBTISPEECH [VERSION]}"
LIB="${2:?usage: package.sh RID LIBTISPEECH [VERSION]}"
VERSION="${3:-dev}"
VERSION="${VERSION#v}"

case "$RID" in
    win-x64)   OS=windows-x64 ;;
    linux-x64) OS=linux-x64 ;;
    osx-arm64) OS=macos-arm64 ;;
    osx-x64)   OS=macos-x64 ;;
    *) echo "package.sh: unsupported RID $RID" >&2; exit 2 ;;
esac
[[ -f "$LIB" ]] || { echo "package.sh: no engine library at $LIB" >&2; exit 1; }

NAME="OpenTalkIt-RuVoice-$OS"
DIST="$ROOT/dist"
STAGE="$DIST/$NAME"
PUB="$DIST/publish-$RID"
ZIP="$DIST/$NAME.zip"
rm -rf "$STAGE" "$PUB" "$ZIP"
mkdir -p "$STAGE"

publish=(dotnet publish "$ROOT/OpenTalkIt/OpenTalkIt.csproj" -c Release -r "$RID"
         --self-contained true -p:TiSpeechBuildNative=false -o "$PUB" -nologo
         # Without these, publish could hang waiting on a reused MSBuild node.
         -m:1 -nodeReuse:false --disable-build-servers)
[[ "$VERSION" != dev ]] && publish+=("-p:Version=$VERSION")

# The engine library goes in by hand; drop any copy a dev build left in obj/.
case "$RID" in
    osx-*) "${publish[@]}" ;;
    *)     "${publish[@]}" -p:PublishSingleFile=true ;;
esac
rm -f "$PUB"/*.pdb "$PUB"/libtispeech.*

sed "s/@VERSION@/$VERSION/" "$ROOT/packaging/README.txt" > "$STAGE/README.txt"

case "$RID" in
    win-x64|linux-x64)
        exe=OpenTalkIt; [[ "$RID" == win-* ]] && exe=OpenTalkIt.exe
        mv "$PUB/$exe" "$STAGE/"
        mkdir "$STAGE/native"
        cp "$LIB" "$STAGE/native/$(basename "$LIB")"
        # Everything else a single-file publish leaves beside the executable
        # is a native library (Skia, HarfBuzz, ANGLE): NativeLibraryDirectory
        # loads them from native/.
        shopt -s nullglob
        for f in "$PUB"/*; do
            case "$f" in
                *.so|*.dll|*.dylib) mv "$f" "$STAGE/native/" ;;
                *) echo "package.sh: unexpected file in the publish output: $f" >&2; exit 1 ;;
            esac
        done
        ;;
    osx-*)
        APP="$STAGE/OpenTalkIt+RuVoice.app"
        mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
        cp -R "$PUB/." "$APP/Contents/MacOS/"
        cp "$LIB" "$APP/Contents/MacOS/libtispeech.dylib"

        iconset="$DIST/OpenTalkIt.iconset"
        rm -rf "$iconset"; mkdir "$iconset"
        for size in 16 32 128 256 512; do
            sips -z $size $size "$ROOT/OpenTalkIt/Assets/opentalkit.png" --out "$iconset/icon_${size}x${size}.png" >/dev/null
            sips -z $((size * 2)) $((size * 2)) "$ROOT/OpenTalkIt/Assets/opentalkit.png" --out "$iconset/icon_${size}x${size}@2x.png" >/dev/null
        done
        iconutil -c icns "$iconset" -o "$APP/Contents/Resources/OpenTalkIt.icns"
        rm -rf "$iconset"

        short="${VERSION%%-*}"; [[ "$short" =~ ^[0-9]+(\.[0-9]+)*$ ]] || short=0.0.0
        cat > "$APP/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>OpenTalkIt+RuVoice</string>
  <key>CFBundleDisplayName</key><string>OpenTalkIt+RuVoice</string>
  <key>CFBundleIdentifier</key><string>io.github.cryptonerf.opentalkit-ruvoice</string>
  <key>CFBundleExecutable</key><string>OpenTalkIt</string>
  <key>CFBundleIconFile</key><string>OpenTalkIt</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>$short</string>
  <key>CFBundleVersion</key><string>$VERSION</string>
  <key>LSMinimumSystemVersion</key><string>12.0</string>
  <key>NSHighResolutionCapable</key><true/>
</dict></plist>
EOF
        # Local builds carry quarantine/provenance attributes; sign a clean tree.
        xattr -cr "$APP"
        codesign --force --deep --sign - "$APP"
        ;;
esac

# Zip the folder itself, so the archive extracts into one directory.
cd "$DIST"
if [[ "$RID" == osx-* ]]; then
    # Keep extended attributes (stored under __MACOSX, as Finder does): codesign
    # keeps the signatures of the .dll files in Contents/MacOS there, and
    # without them the unpacked app reads as damaged.
    ditto -c -k --sequesterRsrc --keepParent "$NAME" "$ZIP"
    check="$DIST/unpacked-$RID"
    rm -rf "$check"; ditto -x -k "$ZIP" "$check"
    codesign --verify --deep --strict "$check/$NAME/OpenTalkIt+RuVoice.app"
    rm -rf "$check"
elif command -v zip >/dev/null; then
    zip -qry "$ZIP" "$NAME"
else
    7z a -tzip -bso0 "$ZIP" "$NAME"
fi
rm -rf "$PUB"
echo "$ZIP"
