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
    sed -n '/^bool isolateMotors(/,/^void command(/{ /^void command(/!p; }' "$base/R1Board.cpp" > "$out/servo_commands.inc"
    sed -n '/^            drivingTest=surfaceTest.step(/,/^        }else{/{ /^        }else{/!p; }' "$base/R1Board.cpp" > "$out/servo_output.inc"
    g++ -std=c++11 -Wall -Wextra -Werror -I"$base" -I"$out" tests/servo10.cpp -o "$out/servo10"
    "$out/servo10"
    echo "Testing $base/R1Flight.h"
    g++ -std=c++11 -Wall -Wextra -Werror -I"$base" tests/advanced.cpp -o "$out/advanced"
    "$out/advanced"
    g++ -std=c++11 -Wall -Wextra -Werror -I"$base" tests/host.cpp -o "$out/host"
    "$out/host"
    g++ -std=c++11 -Wall -Wextra -Werror -I"$base" tests/config.cpp -o "$out/config"
    "$out/config"
    g++ -std=c++11 -Wall -Wextra -Werror -I"$base" -I"$out" tests/usb.cpp -o "$out/usb"
    "$out/usb"
    sed -n '/^void handleSerialIO()/,/^}/p' "$base/rx-serial/devSerialIO.cpp" > "$out/serial_handler.inc"
    g++ -std=c++11 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -I"$base" -I"$out" tests/recovery.cpp -o "$out/recovery"
    "$out/recovery"
done
python3 -ISB tests/flash.py
python3 -ISB tests/monitor.py
python3 -B dashboard/embed.py --check
node tests/dashboard.js
python3 -IB tests/update_console.py
node tests/usb-desktop.js
node tests/lab.js
node tests/updater-ui.js
node tests/servo-ui.js
