#!/bin/sh
# Collects the installer page in the folder $1: the page, the firmware that "pio run -e esp8266 -e esp32c3 -e esp32s3" has built, and ESP Web Tools.
set -eu
cd "$(dirname "$0")/.."
out=$1
version=$(sed -n 's/^#define PANEL_VERSION "\(.*\)"/\1/p' firmware/src/main.cpp)
for chip in esp8266 esp32c3 esp32s3; do
  grep -aq "riden-panel:$chip:$version:" ".pio/build/$chip/firmware.bin" || { echo "firmware.bin for $chip is not version $version"; exit 1; }
done
mkdir -p "$out/esp-web-tools"
cp installer/index.html "$out/"
# The names of these two files are in every panel that looks for updates: firmware.bin is for the ESP8266, the others have the chip in their name.
cp .pio/build/esp8266/firmware.bin "$out/"
# A new ESP32 needs more than the firmware. Updates send only that.
esp32() {
  cp ".pio/build/$1/firmware.bin" "$out/firmware-$1.bin"
  cp ".pio/build/$1/bootloader.bin" "$out/bootloader-$1.bin"
  cp ".pio/build/$1/partitions.bin" "$out/partitions-$1.bin"
  cp "${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin" "$out/boot-$1.bin"
  echo "{\"chipFamily\": \"$2\", \"parts\": [{\"path\": \"bootloader-$1.bin\", \"offset\": 0}, {\"path\": \"partitions-$1.bin\", \"offset\": 32768},
    {\"path\": \"boot-$1.bin\", \"offset\": 57344}, {\"path\": \"firmware-$1.bin\", \"offset\": 65536}]}"
}
c3=$(esp32 esp32c3 ESP32-C3)
s3=$(esp32 esp32s3 ESP32-S3)
cat > "$out/manifest.json" <<JSON
{"name": "Riden Panel", "version": "$version", "new_install_prompt_erase": true,
 "builds": [{"chipFamily": "ESP8266", "parts": [{"path": "firmware.bin", "offset": 0}]},
  $c3,
  $s3]}
JSON
tmp=$(mktemp -d)
(cd "$tmp" && npm pack esp-web-tools@10.5.2 --silent > /dev/null && tar xzf ./*.tgz)
cp -R "$tmp"/package/dist/web/. "$out/esp-web-tools/"
cp "$tmp/package/LICENSE" "$out/esp-web-tools/" 2> /dev/null || true
rm -rf "$tmp"
