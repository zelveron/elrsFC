# ELRS Mini R1 engineering notes

PCB1 contains STM32H743 WingH743 and WingH743B designs. PCB2 contains the four-layer 54 × 30 mm ELRS Mini R1. The JLCPCB BOM and placement list omit the underside radio. The owner confirmed an E28-2G4M12S and its own antenna. U2 has no copper link to AE1. Its 14 pads match the module manual. U1 directly controls it over SPI. This is the SX1280-family ExpressLRS driver and one RF path. A generic ESP32 Wi-Fi receiver cannot replace U2.

## Recovered wiring

The top-side BOM sometimes uses one description for multiple different connectors. Follow the Gerber pad nets. Numbers in the following table are ESP32-S3 GPIO numbers.

| Function | GPIO | Physical path |
|---|---|---|
| Boot | 0 | SW1 grounds U1 pad 5. SW2 grounds CHIP_PU on U1 pad 4. |
| Native USB | 19 D−, 20 D+ | R44 / R43, J15. Avoid using these as UART pins. |
| Radio FSPI | SCK 12, MOSI 13, MISO 14, NSS 15 | U2 pads 5 via R5, 4, 3, 6 |
| Radio control | BUSY 16, DIO1 17, RESET 18 | U2 pads 10, 11, 9. U2 pad 1 is 3.3 V. Pads 2, 7, 8, 14 are ground. DIO2 and DIO3 are open. |
| Sensor HSPI | SCK 35, MOSI 36, MISO 37, CS 38 | U3 pads 13 via R9, 14, 1 and 12. INT1 is GPIO39, available but polled data-ready is used. |
| I²C | SDA 33, SCL 34 | LIS2MDL and BMP388. Fix 9 polls both for the dashboard and enabled receiver telemetry. |
| PWM, J1 to J8 | 21, 5, 6, 7, 8, 9, 10, 11 | U6 SN74AHCT541 and R12–R19. Three to six assigned ports use LEDC. See the dashboard for active roles. |
| Buffer gate | 3 | High drives Q1 through R29 and takes both U6 active-low enables low. R30 pulls the gate down. R28 pulls the enable lines up. |
| CRSF | TX 1, RX 2 | J10 pins 2 and 3. Pin 1 is ground. Stock UART output remains available at 420000 baud. No loopback cable needed. |
| GPS | TX 43, RX 44 | J9 from pin 1 is GND, 5V_FILTERED, GPS_TX, GPS_RX. The M80Q driver listens on J9.4 at 38400 baud. Leave J9.3 open. Verify J9.2 power first. |
| External compass | SDA 41, SCL 42 | J11 carries 3.3 V, SCK, MOSI, MISO. J12 carries ground, unused CS, compass SDA and SCL. The display must stay disconnected. |
| Red, blue, green LED | supply, 48, 47 | D5 indicates 3.3 V. D6 is the receiver LED. D7 is green with valid control data and healthy IMU. |
| Battery monitor | 4 | J13 pad 1 through 100 kΩ + 100 kΩ over 10 kΩ and a 1 kΩ series resistor. The net name is not a validated voltage rating. Leave disconnected. |

J14 feeds 5V_SERVO. L7 connects it to 5V_FILTERED for U6 and the external logic feed through D3. USB supplies VIN_LOGIC through U10 and D4. USB-only tests can run radio, IMU and controller logic while the servo rail stays unpowered. Never assume that a measured RC channel means the servo rail is powered.

The receiver uses the upstream SPI and timing stack, including binding, channel decoding, frequency hopping and link telemetry. The configured single power value requests +5 dBm for bench telemetry. RF power and range were not measured. Native USB uses the hardware serial/JTAG controller. The RX packet handler snapshots twelve channels in a short critical section. The 250 Hz control task runs independently and reads the IMU on HSPI. Sync and telemetry packets cannot refresh the 150 ms control timestamp. Each mode slot has an independent 350 ms expiry. A standard Hybrid or Wide mode is required. The FC skips Full Res frames even if ExpressLRS reports a link. Disable team racing. The no-signal action is to inhibit the common output buffer, not to guarantee any physical surface position. J10 has standard upstream behavior and is outside the servo lock.

## Fix 10 surface test

The [USB bench workflow](fix10.md) uses the shared GPIO3 gate only after disconnecting LEDC on every configured motor header and setting those GPIOs low. The receiver uses a separate volatile test latch. While latched, no normal controller step can enable PWM. The dedicated Manual mixer reads fresh RC controls only in transmitter mode. The board retains the Fix 9 storage namespace. The setup AP stays inhibited for the rest of a servo test boot. A board already in setup mode requires a restart with external power removed. See [release measurements](fix10-tests.md).

## Fix 9 controller and lab

See [the bench guide](fix9.md) and [hardware measurements](fix9-tests.md). The main task still runs at a nominal 4 ms interval on core 1. Navigation, virtual controller work and auxiliary sensors run on core 0. The navigation worker uses UART2 and I2C0. No GPS or compass data changes physical pulse commands. The simulator consumes a separate controller instance. The physical gate remains locked throughout HIL and until restart.

The current settings namespace is `elrsfc-fix9`. The older map can be imported without retaining the previous standalone PWM grant. Tuning is stored separately from the map. Rebuild from the modular dashboard sources as described in [Build and test](fix9.md#build-and-test).

## Historical Fix 6 changes

See [verification and controller review](fix6-tests.md). The shared R1Settings header validates a 72-byte configuration before storage and at boot. NVS stores the active map, explicit bench permission and AP key in elrsfc-fix6. When no Fix 6 map exists, the firmware imports the 29-byte Fix 5 map prefix and retains defaults for the added fields. It never imports standalone permissions from Fix 5. A map write clears the permission first. The controller task alone owns PWM. A separate low-priority task services the auxiliary bus. Neither JSON encoding nor HTTP runs in the control loop.

Both Mini R1 portals use the shared `wifi_ap_password` defined in each release's `src/lib/OPTIONS/options.cpp`. On entering setup, the firmware migrates a different saved Wi-Fi credential, checks the write and verifies the WPA2 configuration with the driver. Unchanged credentials skip the flash write. This shared password is visible to anyone with the code or firmware. Changing it has no effect on the ELRS binding phrase.

The board uses the ExpressLRS Wi-Fi transition to stop RF after 60 seconds without an initial connection. The Mini R1 handler then locks the buffer and serves the embedded page. Generic OTA and stock receiver settings are unavailable. The control loop continues sampling the IMU while Wi-Fi is active.

## Fix 4 diagnostics (historical)

The commissioning task copies raw readings into one-slot FreeRTOS queues. The lower-priority USB task formats IMU snapshots and detailed reports after command acknowledgments and status traffic. A stalled host cannot make the sensor loop wait for space. Snapshot delivery is best effort. The streak and last rejected readings are maintained in RAM at sample time, independently of USB throughput.

The diagnostic code reads twelve bytes starting at 0x1F in bank 0 as signed big-endian XYZ accelerometer and XYZ gyro words. The configured ranges are ±8 g and ±1000 °/s. Sensor output is configured for 1 kHz. The controller polls at 250 Hz. USB snapshots default to 1 Hz and can be increased to 4 Hz. Invalid samples never enter the bias average. The first usable sample sets a time baseline. The six acceptance checks and 500-sample requirement are retained. The data displayed are from the sensor frame before the attitude filter and orientation mapping.

The optional read-only probe distinguishes skipped tests, idle-low lines, incomplete reads and returned bytes. No I²C setting is written at boot. The controller uses a new elrsfc-fix4 NVS namespace for opt-in bench profiles. The ExpressLRS config namespace and startup code are unchanged from Fix 3.

## Startup inherited from Fix 3

The original 3.6.3 ISM ELF digest is a115c7498a0dfd380e9e19ffd2821e7a3606b382bbb0345c10915a8801aedcdc. Its prefix matches the board log. Resolving that build's exception PC 0x420085f8 locates handleSerialIO in src/rx-serial/devSerialIO.cpp at line 234. The call sites are rx_main.cpp line 2184 and Arduino main.cpp line 50. The instruction reads through register A3, which was zero. A2 matches the address of serial0. The error path after options_init failed did not start serial0 but the loop still dereferenced serial0.io. The monitor's failure to receive a status line was a symptom of the crash.

The log also shows three Wire timeouts and failed filesystem initialization, followed by a failed application header read. The underlying cause of those earlier errors has not been established. The firmware now uses the DIO SDK configuration and DIO loader at 80 MHz. The receiver initializes directly from the Mini R1 settings in lib/OPTIONS/options.cpp and lib/OPTIONS/hardware.cpp. At boot it neither formats the filesystem nor reads JSON from a computed sketch offset. The receiver still uses EEPROM emulation backed by NVS for binding. Wi-Fi configuration files and generic OTA images are unsupported for this board. Use the USB installer.

The serial handler checks both pointer levels. Layout, EEPROM startup, PWM initialization and application header checks have a fail-closed path. In the normal path three identical header reads at 0x10000 are required before receiver settings, after radio setup, and again after the IMU. These limited checks do not validate every byte in flash. A STOP-flash-early, STOP-flash-radio or STOP-flash-imu label identifies the first failing checkpoint. It does not establish that the named peripheral is defective. STOP-layout, STOP-storage and STOP-pwm identify other initialization failures. Disconnect USB and record any recurring message. The optional i2c command reads ID registers with bounded open-drain signaling only if the lines are high at idle, the output buffer is locked, no RC link is live and standalone mode is off. STOP-flash-i2c identifies a failed subsequent header check.

The USB sender uses the S3 Serial/JTAG EP1 FIFO, with a separate low-priority transmit task. The monitor keeps startup messages, reports one log-limit notice and follows the same USB device during the startup window. D7 pulses briefly after the USB sender starts. D6 indicates ExpressLRS status.

## PCB verification and historical Fix 4 sizes

Gerber X2 pad attributes were cross-checked against the chip pinouts. A separate approximate geometry check modeled flashed pads, trace strokes, filled regions, and plated holes. The 92 named nets with connected pads each formed one pad group. No inter-net copper overlap was detected by this model. The CSV lists the cumulative trace centerline lengths in mm and the layers carrying line segments. Power pours and pads are not counted as line length. These checks do not establish assembly quality, impedance, electrical ratings, supply noise or timing. For reproduction, put the extracted PCB2 Gerbers and drill files under a directory named board and run extract_pad_map.py and check_geometry.py from its parent. The geometry script used Shapely 2.2.0.

| Image | Static RAM bytes | App flash usage reported by linker | Host result |
|---|---:|---:|---|
| 3.6.3 ISM | 68,156 | 1,081,021 | Built |
| 3.6.3 CE | 68,196 | 1,081,841 | Built |
| 4.1.0 ISM | 68,988 | 1,106,633 | Built |
| 4.1.0 CE | 69,020 | 1,107,445 | Built |

Source includes both modified upstream releases. See test-log.txt for host checks. Linux pseudo-terminal tests simulate USB renumbering, silent links, short fragments, early boot messages, and bursts of stale data. C++ tests run the R1USB sender against a simulated FIFO and clock. The simulated flash endpoint exercises the actual bundled esptool write routine, with compressed blocks, limited write ranges and byte-for-byte verification. A separate run against all twelve prior release images verified recognition and retention of simulated NVS and filesystem data. The listed read pairs in recovery-tests.txt are offset and length in bytes. No action creates an automatic flash backup. It cannot validate USB enumeration, chip eFuses, hardware interrupts, actual servo pulses, radio binding, sensor quality or real-time flight behavior.

## Rebuilding

The Python launcher, controller integration and tests are GPL-3.0-only. The upstream components retain their own licenses. Corresponding project sources are under sources. Each source tree contains the upstream GPL license. The original project uses PlatformIO 6.2.0, espressif32 6.12.0, Arduino-ESP32 2.0.17 (3.20017.241212+sha.dcc1105b), tool-esptoolpy 4.9.0 and Xtensa GCC 8.4.0+2021r2-patch5. Dependencies under lib include the versions specified by each release. Async web server dependencies were resolved locally. MAVLink headers are from c_library_v2 commit e54a8d2e8cf7985e689ad1c8c8f37dc0800ea87b. The offline launcher bundles esptool 4.9.0, pySerial 3.5 and IntelHex 2.3.0 with license files.

From the extracted ZIP root, with PlatformIO and Node.js available, build both targets in each source tree. The initial build requires access to the PlatformIO tool packages. The installer itself works offline.

```bash
python3 dashboard/assemble.py
for version in 3.6.3 4.1.0
do
  mkdir -p "sources/ExpressLRS-$version/src/.pio"
  pio run -d "sources/ExpressLRS-$version/src" -e Unified_ESP32S3_2400_RX_via_UART -e Unified_ESP32S3_2400_RX_via_CE
done
python3 makeimages.py
python3 mini.py check
bash tests/run.sh
```

The UART target produces the ISM application. The CE target enables EU CE/LBT. The appended metadata uses hardware/targets.json and hardware/RX/MiniR1.json. For a pin change update the compiled lib/OPTIONS/hardware.cpp and acceptance checks too. The integration is in src/R1Board.cpp, src/R1USB.h, src/R1Flight.h, src/rx_main.cpp and lib/SX1280Driver/SX1280.cpp relative to each PlatformIO project. A custom version suffix identifies these builds. Do not use a generic receiver OTA update as it would remove the integrated flight controller. The upstream automatic Wi-Fi timer stays disabled. The Mini R1 uses its own boot window. No binding phrase is embedded.

The merged image starts at 0x0000 and includes the S3 bootloader, partition table at 0x8000, blank NVS, boot_app0 at 0xe000 and the complete application with appended ExpressLRS configuration at 0x10000. The repair command writes only the application at 0x10000, skipping the original bootloader, partition table, NVS and OTA selection. Neither repair nor fresh installation erases the data partition at 0x670000–0x7effff. The untouched second app slot is not selected. The build includes a random upstream flash discriminator, so rebuilt image digests will differ.

## Technical references

- [TBS CRSF frame reference](https://github.com/tbs-fpv/tbs-crsf-spec/blob/main/crsf.md)
- [Espressif Wi-Fi API](https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32s3/api-reference/network/esp_wifi.html)

- [Bosch BMP388 datasheet](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bmp388-ds001.pdf)
- [ST LIS2MDL datasheet](https://www.st.com/resource/en/datasheet/lis2mdl.pdf)
- [ExpressLRS 3.6.3](https://github.com/ExpressLRS/ExpressLRS/tree/3.6.3) and [4.1.0](https://github.com/ExpressLRS/ExpressLRS/tree/4.1.0)
- [ExpressLRS binding and version compatibility](https://www.expresslrs.org/quick-start/binding/) and [switch modes](https://www.expresslrs.org/software/switch-config/)
- [Espressif ESP32-S3 datasheet](https://documentation.espressif.com/esp32-s3_datasheet_en.pdf) and [boot mode selection](https://docs.espressif.com/projects/esptool/en/release-v4/esp32s3/advanced-topics/boot-mode-selection.html)
- [Ebyte E28 module documentation](https://www.f1depo.com/class/INNOVAEditor/assets/E28-2G4M12S_Usermanual_EN_v1.7.pdf)
- [ICM-42688-P register map](https://invensense.tdk.com/wp-content/uploads/2022/12/DS-000347-ICM-42688-P-v1.7.pdf)
- [Four-channel surface direction checks](https://ardupilot.org/plane/docs/guide-four-channel-plane.html)
- [RadioMaster NEXUS-XR](https://radiomasterrc.com/products/nexus-xr-control-system)
