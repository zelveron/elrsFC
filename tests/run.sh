#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
mkdir -p "$out/hal" "$out/freertos"
touch "$out/Arduino.h" "$out/esp_system.h" "$out/hal/usb_serial_jtag_ll.h" "$out/freertos/queue.h"
for base in sources/ExpressLRS-*/src/src; do
    sed -n '/^bool sample(uint32_t t)/,/^}/p' "$base/R1Board.cpp" > "$out/sample.inc"
    sed -n '/^void probeDevices()/,/^}/p' "$base/R1Board.cpp" > "$out/probe.inc"
    g++ -std=c++11 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -I"$base" -I"$out" tests/diagnostics.cpp -o "$out/sensors"
    "$out/sensors"
    echo "Testing $base/R1Flight.h"
    g++ -std=c++11 -Wall -Wextra -Werror -I"$base" tests/host.cpp -o "$out/host"
    "$out/host"
    g++ -std=c++11 -Wall -Wextra -Werror -I"$base" -I"$out" tests/usb.cpp -o "$out/usb"
    "$out/usb"
    sed -n '/^void handleSerialIO()/,/^}/p' "$base/rx-serial/devSerialIO.cpp" > "$out/serial_handler.inc"
    g++ -std=c++11 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -I"$base" -I"$out" tests/recovery.cpp -o "$out/recovery"
    "$out/recovery"
done
python3 -ISB tests/flash.py
python3 -ISB tests/monitor.py
