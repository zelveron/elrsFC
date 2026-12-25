# Fix 9 bench verification

**22 December 2026 · PCB2, Mini R1 ESP32-S3 · ELRS 3.6.3 ISM · USB on Windows**

**Bench use only.** Continue bench testing with the outputs locked. The 250 Hz mean was maintained during these tests. There were occasional long scheduling intervals at startup. No tests established a worst-case bound with live RF traffic or an aircraft connected.

## Release image

The final application for ELRS 3.6.3 ISM was written to 0x10000, read back and compared byte for byte. It retains the existing bootloader, partition table, OTA selection and settings. The verified region is 1,055,264 bytes. The full image SHA-256 is bd64880ff316b04f3b373346688395b6ff559d51a61d2c2bf407314b4e9ce080.

| Released firmware on USB | Observed |
|---|---:|
| Measured duration | 78.988 s |
| Control ticks | 19,747 |
| Control frequency | 250.000 Hz |
| Calibrated IMU output | 250.000 Hz |
| Mean measured work, sampled windows | 256.11 µs |
| Maximum measured work since boot | 2.629 ms |
| Maximum interval between starts since boot | 4.643 ms |
| Start intervals over 6 ms since boot | 0 |
| Measured work at least 4 ms since boot | 0 |
| Minimum sampled free heap | 114,036 bytes |
| Control stack space at end, low watermark | 5,400 bytes |
| Valid USB frames / malformed frames | 773 / 1 |
| Vibration samples / blackbox entries | 256 / 160 |

All 450 final HIL packets matched the software controller exactly, including loss of IMU and RC input. A second closed-loop run returned 151 responses, reached a simulated bank of 10.1 degrees and ended with both physical and virtual controllers safe. Minimum control task stack space after this run was 4,856 bytes. The physical outputs stayed locked. The board completed calibration, started its Wi-Fi setup service and passed the internal web API check. The final FFT burst spanned 1,019,999 microseconds with a 4,004 microsecond maximum gap. One dashboard line could not be decoded during the combined test. No missing HIL sequence or blackbox entry was found. No usable GPS, external compass, onboard magnetometer or barometer data arrived.

| Restart after the final simulation | Calibration count | Longest start interval | Intervals over 6 ms | Work at least 4 ms | Watchdog trips |
|---|---:|---:|---:|---:|---:|
| 1 | 500 | 19.183 ms | 1 | 0 | 0 |
| 2 | 500 | 4.676 ms | 0 | 0 | 0 |
| 3 | 500 | 4.593 ms | 0 | 0 | 0 |

These restart tests covered the first nine seconds of each boot. The first run recorded the 19.183 ms interval by 2.558 s of uptime at calibration sample 480. Three IMU polls were not ready and the board completed calibration before the end of that run. The final status was SAFE, LOCK, HIL cleared and no standalone PWM permission. Timing variation across restarts remains a qualification item. The earlier runs are included for comparison.

## Earlier Fix 9 measurements

The original board reported approximately 250 IMU samples per second over a 12 s observation. The Fix 9 controller counts individual task starts, measures elapsed work before the periodic stack check and records the worst start interval. It reports the average of each 250-tick window. The means below average those reported windows after startup. Free heap and task stack are separate measurements. These are not CPU utilization figures.

| Measurement | USB simulation and recording | Separate monitoring run |
|---|---:|---:|
| Elapsed board time | 79.040 s | 114.972 s |
| Control iterations between first and last samples | 19,760 | 28,743 |
| Control frequency | 250.00 Hz | 250.00 Hz |
| IMU sample frequency after calibration | 250.00 Hz | 250.00 Hz |
| Mean measured work per 4 ms cycle | 241.44 µs | 200.35 µs |
| Peak measured work since boot | 3,357 µs | 2,637 µs |
| Work measurements ≥ 4 ms | 0 | 0 |
| Additional start gaps over 6 ms in the measured window | 0 | 0 |
| Lowest sampled free heap | 114,028 bytes | 119,656 bytes |
| Minimum control stack space reported at end | 5,400 bytes | 5,640 bytes |
| Decoded dashboard messages | 774 | 1,138 |
| Undecodable dashboard messages | 1 | 0 |

The first run went from WAIT through AP startup to Wi-Fi. The flash readback and restart preceded measurement. A **16.742 ms** interval was already recorded by the first telemetry sample. The long interval counter remained at one. The board completed calibration and returned valid measurements. The worst work measurement was 84% of the nominal cycle. The remaining 643 µs at that peak does not guarantee spare capacity under other loads.

Three subsequent USB restarts reached 500 calibration samples with the HIL latch cleared, the buffer locked, no stored permission and no watchdog trips. Longest intervals in the first nine seconds were 4.284, 4.421 and **18.090 ms**. On the third restart the counter increased by approximately 2.55 s of uptime, during calibration. The IMU recorded three no-ready polls. The second monitoring run on this same boot crossed the 60 s transition to setup mode without further gaps over 6 ms. ExpressLRS schedules a power-on counter reset and possible flash commit two seconds after its startup check. This is a possible source of jitter. No instrumented trace established the cause. Verify it independently before considering use with propulsion.

## Earlier physical tests

- The updater recognized the board and installed the matching 3.6.3 ISM application at offset 0x10000. It compared all 1,054,800 application bytes and verified two locked status lines after reboot. The full packaged image has SHA-256 `d60a7b8d881166bb3c65894a812a832af51a48e2b22f2180057bcf49b862c1a4`. Loader, partition table, OTA selection and receiver settings were left in place.
- The ICM-42688-P returned ID 0x47 and completed the startup bias check. The radio reported 0xA9B7. No live RC packets were received during testing.
- A 256-sample accelerometer and gyro burst spanned 1,020,001 µs with a 4,003 µs maximum gap. The full 160-entry RAM recording returned 26 values per entry. The board's own Wi-Fi setup check reported a successful configuration HTTP response. This did not test a separate wireless client.
- All 450 isolated hardware simulation responses matched the browser controller at the integer protocol boundary. The maximum pulse difference was 0 µs. The trace included IMU and receiver faults. The separate closed-loop browser test passed 152 responses through an allowlisted serial adapter, reached 10.4° simulated bank, injected IMU loss and then radio loss, and ended with the virtual controller safe. Hardware stayed SAFE and LOCK with a zero trip flag. Minimum reported control stack space after this run was 4,856 bytes. The board was restarted after HIL to clear the lock latch.
- The GPS input initialized but received no valid position. The QMC5883L returned no usable sample. The separate onboard LIS2MDL and BMP388 also gave no valid IDs or measurements. The onboard probe reported missing low phases for both lines. This is an electrical diagnostic to investigate, not a component failure diagnosis. Heading, barometric altitude and RF GPS downlink remain unverified on hardware.

![Actual USB hardware simulation during the bank command](Fix9-HIL.png)

The screenshot is from the final run. Hardware simulation locks the outputs until the next restart. This test did not store aircraft settings.

## Automated tests

Both source trees passed the six Windows host executables, with 19 reported check groups in each. Cases included 30,000 quaternion updates, finite-value handling, filtering, calibration, controller faults, hold transitions, twin mixing, all stick mappings, GPS checksum and validity handling, unknown compass identities, QMC5883L and IST8310 identification, overflow, chip changes, dropped reads and stale-data rejection. Four firmware variants passed image validation. Only 3.6.3 ISM ran on the board.

Nine installer tests and two updater request tests passed. The browser installer was also exercised with intercepted HTTP responses and a simulated Web Serial device. It checked the safety box, version mismatch, port release and reconnection. The physical write used that updater's Python backend directly. Windows denied opening a loopback listener in this test environment, so a single uninterrupted browser-to-board update was not exercised. The Linux pseudo-terminal test requires a Linux host and was not run here.

Browser tests covered 16 tabs at desktop and mobile widths, the map, profiles, control channels, calibration calculations, spectrum and navigation fixtures. A simulated Gamepad API device exercised axis inversion with wind, turbulence, vibration and a reversed roll sensor. Requested rate plots and the import of two logs for comparison also passed. The default simulated approach reached ground contact at 0.58 m/s descent and 14.9 m from the origin. This is a single idealized model result. Return, route completion and landing have no physical output path.

## Outstanding checks

Keep propulsion and actuator power disconnected. Check J9 supply, sensor identities, bus voltage, compass axis alignment and fix validity, then repeat timing measurements with a real ELRS connection, downlink, active sensors and a representative aircraft profile. Verify mounting, calibration, correct control and correction directions, PWM timing on a scope and physical failsafe behavior independently. The TX16S USB joystick, physical six-face calibration, range, vibration under load and flight were not tested. No automatic flight or landing is authorized by these results.

See the [bench guide](fix9.md) for setup, wiring and test programs.
