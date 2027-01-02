#!/bin/sh
# Collects the installer page in the folder $1: the page, the firmware that "pio run -e esp8266 -e esp32c3" has built, and ESP Web Tools.
set -eu
cd "$(dirname "$0")/.."
out=$1
version=$(sed -n 's/^#define PANEL_VERSION "\(.*\)"/\1/p' firmware/src/main.cpp)
for chip in esp8266 esp32c3; do
  grep -aq "riden-panel:$chip:$version:" ".pio/build/$chip/firmware.bin" || { echo "firmware.bin for $chip is not version $version"; exit 1; }
done
mkdir -p "$out/esp-web-tools"
cp installer/index.html "$out/"
# The names of these two files are in every panel that looks for updates: firmware.bin is for the ESP8266, the others have the chip in their name.
cp .pio/build/esp8266/firmware.bin "$out/"
c3=.pio/build/esp32c3
cp $c3/firmware.bin "$out/firmware-esp32c3.bin"
# A new ESP32 needs more than the firmware. Updates send only that.
cp $c3/bootloader.bin "$out/bootloader-esp32c3.bin"
cp $c3/partitions.bin "$out/partitions-esp32c3.bin"
cp "${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin" "$out/boot-esp32c3.bin"
cat > "$out/manifest.json" <<JSON
{"name": "Riden Panel", "version": "$version", "new_install_prompt_erase": true,
 "builds": [{"chipFamily": "ESP8266", "parts": [{"path": "firmware.bin", "offset": 0}]},
  {"chipFamily": "ESP32-C3", "parts": [{"path": "bootloader-esp32c3.bin", "offset": 0}, {"path": "partitions-esp32c3.bin", "offset": 32768},
    {"path": "boot-esp32c3.bin", "offset": 57344}, {"path": "firmware-esp32c3.bin", "offset": 65536}]}]}
JSON
tmp=$(mktemp -d)
(cd "$tmp" && npm pack esp-web-tools@10.5.2 --silent > /dev/null && tar xzf ./*.tgz)
cp -R "$tmp"/package/dist/web/. "$out/esp-web-tools/"
cp "$tmp/package/LICENSE" "$out/esp-web-tools/" 2> /dev/null || true
rm -rf "$tmp"
