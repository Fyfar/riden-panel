#!/bin/sh
# Collects the installer page in the folder $1: the page, the firmware that "pio run" has built, and ESP Web Tools.
set -eu
cd "$(dirname "$0")/.."
out=$1
version=$(sed -n 's/^#define PANEL_VERSION "\(.*\)"/\1/p' firmware/src/main.cpp)
grep -aq "riden-panel:esp8266:$version:" .pio/build/esp8266/firmware.bin || { echo "firmware.bin is not version $version"; exit 1; }
mkdir -p "$out/esp-web-tools"
cp installer/index.html "$out/"
cp .pio/build/esp8266/firmware.bin "$out/"
cat > "$out/manifest.json" <<JSON
{"name": "Riden Panel", "version": "$version", "new_install_prompt_erase": true,
 "builds": [{"chipFamily": "ESP8266", "parts": [{"path": "firmware.bin", "offset": 0}]}]}
JSON
tmp=$(mktemp -d)
(cd "$tmp" && npm pack esp-web-tools@10.5.2 --silent > /dev/null && tar xzf ./*.tgz)
cp -R "$tmp"/package/dist/web/. "$out/esp-web-tools/"
cp "$tmp/package/LICENSE" "$out/esp-web-tools/" 2> /dev/null || true
rm -rf "$tmp"
