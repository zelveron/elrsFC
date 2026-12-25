# Mini R1 Fix 5 verification

## What changed in the fixed-wing controller

| Finding in the previous build | Fix 5 behavior | Remaining check |
|---|---|---|
| Fixed channel order and J1–J4 roles constrained installation. | Validated CH1–CH4 permutation, a CH6–CH12 mode switch and unique J1–J8 routing. A second aileron can use an independent servo. | Compare every header to the saved map before connecting anything. |
| One sign reversed both stick and feedback. | Each surface combines independent signed pilot and correction values, then clamps the result. Legacy USB linkage trims affect both signs. | Check stick response in Manual, then the response to hand rotation separately. |
| A single switch threshold could not distinguish three modes. | Low, middle and high select three distinct modes including Manual. Default order is Manual, Gyro, Acro. Level remains selectable. | Confirm all three positions in the USB view with a paired transmitter. |
| A newer frame could carry a previous auxiliary switch value. | Expire the selected slot separately after 350 ms. Also require the primary frame within 150 ms. | Measure actual loss and recovery on each supported packet mode. |
| Fixed throttle header could make a test clamp follow the wrong connector after routing changes. | Clamp by throttle role, validate the idle endpoint after reversal, and clear standalone permission before writing a changed map. | Inspect with an oscilloscope. Keep ESC disconnected. |
| Enabling configuration after a link loss could interrupt control or recovery. | Allow automatic Wi-Fi only on a boot with no established link. Stop radio service and inhibit U6 in setup. | Test with a real paired transmitter and interrupted link, without propulsion. |

Gyro is rate damping. Acro uses a proportional rate error with adjustable roll, pitch and yaw targets. This does not guarantee exact rate tracking under load. Level uses the attitude estimate and roll/pitch damping. It does not hold heading or altitude. The Euler-angle estimate is limited near vertical flight, and sustained acceleration can distort its gravity reference. Gains are starting values. There is no aircraft model, tuned inner loop with integral action, airspeed scheduling or demonstrated recovery envelope. The dashboard distinguishes calculated output from the commanded gate state. Actual surface position is unknown.

## Hardware checks on one PCB2

USB only, antenna attached, propeller removed, external propulsion and actuators disconnected. No arming, standalone authorization, servo output command, pairing change or settings POST was requested on the physical board.

- Recognized the Fix 4 3.6.3 ISM image by its ELF identifier and region digests. Preserved the loader, partitions, OTA selection and existing NVS during application writes. The new application has a separate NVS namespace for settings. No full flash backup was made.
- The original Fix 5 build had 984,992 application bytes and the 3.6.3 ISM ELF prefix `002b7a551ade5f8c`. The shared-password update recognized this build, preserved the partition table and radio configuration, and passed a byte comparison of all 985,488 new application bytes. Its ELF prefix is `e0671ed3c020143e`.
- Read the ICM-42688-P ID 0x47. The initial tilted placement correctly held calibration at zero. With the board leveled, 500 consecutive acceptable samples passed. Example readings were roll +0.35°, pitch −3.31° and 3,997 µs between usable samples before learning the aircraft nose direction. The IMU orientation and physical airframe level remain unverified.
- The original no-transmitter run reported BIND at startup, AP_START at roughly 60 seconds, WIFI at 60.56 seconds and a successful on-device HTTP GET of /api/config with a valid map. Output status remained LOCK, with no watchdog trip.
- With the shared password installed, the receiver entered AP_START at 60.335 seconds and WIFI at 60.587 seconds. USB reported the requested SSID and password, the Wi-Fi driver confirmed WPA2 and matching credentials, DHCP was running and the local GET of /api/config returned HTTP 200 with valid settings. The receiver reported zero clients at the time of the check.
- One continuous Wi-Fi-state run yielded 723 valid USB JSON frames with no malformed frames. A separate run spanning the radio-to-Wi-Fi transition yielded 608 complete frames and a partial frame around 60.04 seconds. The USB task drops delayed output and the browser ignores incomplete JSON. Subsequent valid readings resumed without reconnecting.
- Testing the wireless link requires a separate client. The on-device HTTP loopback test covers the server and settings read. A phone or PC must still confirm association, a settings save from the browser and persistence after a power cycle.
- No paired ELRS link, live stick/switch test, RF range measurement, servo waveform, airframe direction check, link-loss response at the pins or flight test was performed.

## U4 and U5 investigation

The owner confirmed both parts are installed. The SPI IMU works. The I²C lines read high at idle. Open-drain transfers and the separate ESP32 100 kHz peripheral returned no chip ID at 0x1E, 0x76 or 0x77. The USB dashboard therefore reports no reply and leaves the graphs empty. A software simulation checked data processing only.

In a separate RAM-only GPIO diagnostic, the controller could read each pin’s input-enable state independently and the digital hold register read zero. With the output data bits low, the correct open-drain output enable bits changed, but both input levels still read high. These were digital register observations, not an external measurement of the waveforms. Neither a faulty IC nor a particular solder joint has been isolated.

| Net | U1 ESP32-S3FN8 | Accessible pull-up | U4 LIS2MDL | U5 BMP388 |
|---|---|---|---|---|
| I²C data | Pad 38, GPIO33 | R11 pad 1 | Pad 4 | Pad 4 |
| I²C clock | Pad 39, GPIO34 | R10 pad 1 | Pad 1 | Pad 2 |
| 3V3_SENS | Sensor supply | R10 and R11 pad 2 | Pads 3, 9, 10 | Pads 1, 6, 10 |

With USB and all other power disconnected, inspect the two 5.1 kΩ pull-ups, check for a bridge to 3V3_SENS or between the nets, and verify continuity using the [pad map](pad-map.csv). In-circuit resistance can include parallel paths. For a powered check, attach high-impedance probes and a common ground with power off. Use only USB power, leave propulsion disconnected and check R10 and R11 pad 1 during a dashboard subscription. The firmware retries about every five seconds. Check for clock transitions and a low acknowledge on the ninth clock. If there is traffic at the pull-ups, compare it at the sensor end. Inspect sensor supply, U5 CSB high and SDO low, and device orientation. See the [PCB2 manufacturing exports](../hardware/PCB2/) and the [datasheets](engineering.md#technical-references).

## Software verification

- Both 3.6.3 and 4.1.0 controller trees passed the host controller, configuration, diagnostics, simulated USB and startup recovery suites under C++11 on Windows. Tests cover all 24 primary channel permutations, direction independence, mirrored ailerons, reversed throttle idle, mode changes, stale packets, lost switch refresh, saturation, arming checks, simulated sensor registers and the boot deadline.
- Nine Python tests cover the offline installer including mock flash, selection, download modes, recognition, corruption and write boundaries. The Linux pseudo-terminal suite was not run on this Windows host.
- Node.js checks cover legacy telemetry, the Fix 5 frame captured over USB, chart conversion, configuration validation, mocked POST and readback, and USB control signal sequences. The page was inspected at desktop and mobile widths with demo data. On-board USB verification used pySerial. The browser serial picker and browser-issued reset still need an interactive device test.
- Both embedded page headers decompress to the same dashboard as the offline file with the desktop-only USB reset script removed. The Wi-Fi server has no bootloader or firmware-write endpoint.
- Cross-compiled four applications for ESP32-S3 using Xtensa GCC and Arduino-ESP32 2.0.17 DIO SDK and the vendored ExpressLRS libraries. This Windows build used direct compiler invocation, the existing release loader, layout and target metadata, then the project image checks. The [PlatformIO recipe](engineering.md#rebuilding) is the standard rebuild route. A fresh PlatformIO build was not run here. Only 3.6.3 ISM was installed on a physical board.

This release is for bench testing. Keep the output lock in place until the relevant checks have passed.
