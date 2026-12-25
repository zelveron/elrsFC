# Mini R1 Fix 6 verification

This is a USB bench build. Keep the propeller removed, propulsion and servo power disconnected and the antenna attached. No flight, RF range, mechanical travel or physical failsafe result is implied.

## Installation

The installer recognized the connected Mini R1 as an ESP32-S3 with 8 MB flash and the Fix 5 shared-password 3.6.3 ISM application. It matched the previous ELF prefix `e0671ed3c020143e` and verified the loader, partition, OTA and application checksums. The application write began at 0x10000. The readback matched all 1,003,984 bytes, including appended board metadata. Only this radio and region combination was installed on hardware.

| Image | New ELF prefix | Application and metadata bytes |
|---|---|---:|
| 3.6.3 ISM | 8253f7111a672204 | 1,003,984 |
| 3.6.3 CE | 99eecfbb0eee4905 | 1,004,800 |
| 4.1.0 ISM | c85cc4dae66078db | 1,026,640 |
| 4.1.0 CE | f7ba87dca6953d40 | 1,027,472 |

The previous Fix 5 archive is unchanged. The new installer recognizes both earlier Fix 5 credential variants. The migration imports the saved channel map when present and starts with output permission cleared. The test board had no stored standalone authorization. No ESC, motor, servo power or output-enable command was used.

## Measured over USB

| Check | Result |
|---|---|
| First start | IMU 0x47, calibration 500/500, SAFE, LOCK, trip 0 |
| First setup transition | AP_START at 60.468 s and WIFI at 60.573 s |
| Second setup transition | AP_START at 60.468 s and WIFI at 60.571 s |
| USB streams | 578 and 577 valid JSON records. Each run also had one incomplete or invalid record and recovered without reconnecting. The dashboard ignores incomplete records. |
| Network | The SSID and key matched. Driver credentials and DHCP state passed. A local HTTP GET of /api/config returned 200 and a valid 72-field map. The AP reported zero clients at the checks. |
| USB settings | The board rejected a duplicate servo port and retained the original map. It accepted an unchanged copy of the user's existing map and confirmed NVS readback. A USB restart restored the same values. |
| Recorder | All 160 RAM frames were received in order and displayed in the browser playback view. The observed window was 18.928 s with sensor retries running. Use recorded timestamps for playback. |
| Radio and actuators | No matched transmitter, servo movement, throttle, on-air telemetry or oscilloscope test was performed. |

## PCB2 sensor bus

[Annotated I²C probe points](PCB2-I2C.svg) and [the routing check](routing-check.csv) trace the two digital nets. The BOM specifies R10 and R11 as 5.1 kΩ. No software remap was needed.

| Net | ESP32-S3 | Pull-up | U4 LIS2MDL | U5 BMP388 |
|---|---|---|---|---|
| SDA | GPIO33, U1 pad 38 | R11 pad 1 | 4 | 4 |
| SCL | GPIO34, U1 pad 39 | R10 pad 1 | 1 | 2 |

The direct ID probe read both idle inputs high and no response from 0x1E, 0x76 or 0x77. The 100 kHz fallback also returned no IDs. The new low-phase readback mask was 3. Both inputs read high at least once while software requested a low. These are ESP32 input readings. They cannot isolate a solder, assembly, drive or power issue without electrical measurements. The console leaves the readings unavailable, and the transmitter telemetry skips stale or missing pressure.

With all power removed, check pull-up values, continuity and unintended low-resistance paths to 3V3_SENS, ground and adjacent pads. Verify the markings and orientation of U4 and U5. For powered checks, connect high-impedance probes with power removed, then use USB logic power only. Verify the sensor rail and compare the waveforms on R11.1 and R10.1 with the device pins during a dashboard subscription. If edges reach the chips, inspect the ninth clock for acknowledgement. Check U5 CSB and SDO straps. The circuit's sensor supply is on R10.2 and R11.2. No external voltage or waveform was measured here.

## Software tests

- Both ExpressLRS source trees passed host C++ tests for all 24 primary permutations, mode changes, link expiry, rearming, Manual fallback, travel scaling, wing and V-tail mixes, fresh and stale flaps, PID state and reset, sensor register simulation, USB transport and startup recovery.
- The downlink tests checked the mode, attitude and barometer frame types, encoding, stale-sample suppression and a CRC-8 test vector. Frames use spare CRSF downlink capacity. A transmitter still needs to confirm discovery and reception. Yaw is gyro-relative, and it can drift.
- All four images passed embedded dashboard, layout and integrity checks. Nine simulated installer tests passed. The build used Arduino-ESP32 2.0.17, the Xtensa compiler, the DIO SDK, existing loader and board metadata. The Linux pseudo-terminal suite and a clean PlatformIO rebuild were not run on this Windows machine.
- Chrome tests covered all ten console pages at 1400 and 390 pixels wide, wizard stick detection with simulated motion, profile recall, direction independence, RAM playback, USB readback with fragmented input and mocked Wi-Fi saves. The USB tests replayed a real board frame through a simulated serial chooser. The packaged EXE passed browser discovery and extraction checks, including launch from a folder containing only the executable. The live serial hardware checks used pySerial.
- The active attitude, mixer and fault policy use the firmware parameters. The wizard illustrates draft pilot or proportional Gyro response independently. It cannot detect how a physical linkage is installed. The 3D aircraft depicts calculated deflections.

## Remaining acceptance work

Check real transmitter mapping, model matching, telemetry discovery, RC dropout and recovery. Confirm sign and pulse limits at every active header with propulsion disconnected. Test actual output-gate behavior, arming, sensor faults and power cycling before any consideration of flight. Independent mechanical feedback, external airspeed, battery voltage and GPS sensing are unavailable on this build. The PID and level settings are initial bench values.
