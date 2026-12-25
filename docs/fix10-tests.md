# Mini R1 Fix 10 verification

23 December 2026 · PCB2 · ESP32-S3 · Windows · USB only

## Scope

The test board had no ESC, battery or servo power attached. The radio and flight controller were running on the same ESP32. The isolated simulator uses a separate virtual controller. No physical surface movement, oscilloscope measurement, BEC current capacity, simultaneous supply behavior, USB reverse current, actual RC transmitter or flight performance is verified by this record.

## Hardware

The updater identified the prior Fix 9 ELRS 3.6.3 ISM application. It verified the image, radio family, bootloader, partition table and OTA selection, then replaced only the application at 0x10000. All 1,063,392 application bytes matched on readback. The ICM-42688-P reported 0x47 and completed the 500-sample startup check. The installed full image SHA-256 is `c0cff50dca9061c1a8331f9852fb53e4dfdbefc16639e3a964349d3902c64a0c`.

A physical USB test sent only the preparation request and deliberately withheld the motion heartbeat. The board reported phase 1 with motor demand zero, then phase 3 with expiry reason 2. The gate stayed LOCK across 33 received frames. A reset cleared the test latch and produced 46 more locked frames. Final status was SAFE, LOCK, cal=500, trip=0, saved=0 and auto=0. These are firmware reports. The shared output buffer was kept disabled throughout the hardware test.

| Measurement during the locked run | Result |
|---|---:|
| Duration | 78.936 s |
| Control cycles | 19,734 |
| Control frequency | 250.00 Hz |
| Calibrated IMU rate | 250.00 Hz |
| Mean recorded work per tick | 278.71 microseconds |
| Peak recorded work per tick | 3.376 ms |
| Work measurements at least 4 ms | 0 |
| Additional gaps over 6 ms in the observation window | 0 |
| Lowest sampled free heap | 113,960 bytes |
| Dashboard frames / malformed | 772 / 1 |
| Vibration samples / blackbox records | 256 / 160 |

One 15.935 ms gap between control starts was already recorded by the first telemetry frame. No further gaps over 6 ms occurred in this run. A 250 Hz average does not establish a hard timing guarantee. The means summarize 250-tick windows. The periodic stack measurement is outside the work timer. The lowest observed control stack watermark after the additional closed-loop run was 4,776 bytes. Three IMU polls were not ready. There was no watchdog trip.

All 450 virtual controller replies matched the desktop implementation exactly. A separate closed-loop GUI simulation returned 152 replies with the physical gate still locked. This run included IMU failure and RC loss. The web setup check succeeded. The GNSS receiver, compasses and barometer provided no fresh measurements. A powered, live-RF test is still outstanding.

## Controller and output tests

The Windows host suite reported 21 check groups per ELRS tree. The tests compiled the exact session code, command handler and output branch against simulated GPIO and LEDC functions. They exercised four airframes across eight port rotations, including non-default throttle headers, dual motors, asymmetric travel, slew limiting and subtrim. Assertions required motor outputs to be detached and zero and required all simulated writes to address surface roles.

Negative cases included CH5 changes, non-idle throttle with reversal, out-of-date primary and auxiliary controls, mode changes, incoming RF during direct testing, invalid USB values, replay, command timeout, losing IMU health, pin errors, pending edits and existing standalone permission. Tests also covered the two-minute limit, clock rollover and rejection of ordinary PWM and configuration commands after the test lock engaged.

## GUI and release checks

The browser tests ran on Chromium with a simulated serial device. They exercised the 17 tabs at desktop and mobile widths. The Servo Test cases covered locked preview, type of control, partial and full endpoints, independent movement, sweep and cancellation, center controls, the Stop button, Esc, tab exit, transmitter control, CH5, focus loss, stale telemetry, changed mappings, twin motor exclusions and a Fix 9 device. The GUI screenshot in the guide was captured from this simulation.

All four ESP32-S3 firmware variants passed image checks. Both maintained firmware trees contain identical Mini R1 controller files. The USB launcher passed its extraction check. The installer passed nine tests, two HTTP request checks and a simulated browser update with port release and reconnect. The real board was flashed by the updater backend. The Linux pseudo-terminal suite was not run on Windows.

## Reproduction

- Use `python tools/host-win.py` with the existing R1_SDK and Zig installation, or run `bash tests/run.sh` with the required Linux dependencies. The host tests extract two small sections of R1Board.cpp at build time.
- Run `node tests/servo-ui.js` with Playwright and Chromium. Set CHROME_BIN to use an installed browser.
- The hardware tests require a confirmed USB-only setup with transmitter off, antenna attached and no actuator power, ESC or flight battery. Use the running ELRS major version as the first argument to tests/bench10.py, tests/hil.js and tests/servo-lock.py. The last script requires the explicit USB-only flag and resets the board.
- For the actual wiring and controls, see [the Fix 10 bench guide](fix10.md). Keep serial logs private because they may contain device identifiers, calibration data or location.
