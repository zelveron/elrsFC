# elrsFC · Mini R1

An ESP32-S3 runs a 2.4 GHz ExpressLRS receiver and a fixed-wing controller on the same board. The Mini R1 uses an Ebyte E28-2G4M12S radio and an ICM-42688-P IMU. The controller reads the sensors at 250 Hz and supports separate aileron, elevator, throttle and rudder outputs.

> [!WARNING]
> **Bench testing only.** Fix 4 has passed host tests. Flight performance, RF range, failsafe behavior and control directions have not been validated on an aircraft. For setup, remove the propeller, disconnect the battery, ESC, motor and servos, and use USB power with the radio antenna connected.

**[Download MiniR1-Fix4.zip](https://github.com/zelveron/elrsFC/raw/refs/heads/main/dist/MiniR1-Fix4.zip)** · [Checksums](dist/SHA256SUMS) · [All commands](COMMANDS.md) · [Board wiring and builds](docs/engineering.md) · [Host test results](docs/test-log.txt)

Fix 4 adds raw IMU readings in sensor counts, g and degrees per second. The `why` command shows the sample that interrupted calibration. The optional `i2c` command checks the BMP388 and LIS2MDL chip IDs. The package includes ExpressLRS 3.6.3 and 4.1.0 builds for ISM and EU CE/LBT. Choose the major version and domain that match your transmitter.

![Mini R1 component and connector map](docs/board.svg)

## PCB2 manufacturing files

The [Mini R1 hardware folder](hardware/PCB2/) contains the original JLCPCB exports for the four-layer ELRS Mini R1 board.

| File | Contents |
|---|---|
| [Gerbers and drill files](hardware/PCB2/JLCPCB_Gerbers_R1.zip) | Copper, solder mask, top paste, silkscreen, board outline, plated and non-plated drills, and the KiCad job file |
| [Bill of materials](hardware/PCB2/JLCPCB_BOM.csv) | 46 BOM entries covering 126 components, with LCSC part numbers |
| [Pick and place](hardware/PCB2/JLCPCB_CPL.csv) | 126 top-side placements with positions in millimeters and rotations in degrees |

**U2 requires separate assembly.** The Gerbers include the 14-pad U2 footprint on the underside. Both assembly CSVs omit U2. Fit the Ebyte E28-2G4M12S separately and connect its own 2.4 GHz antenna. See the [radio wiring](docs/engineering.md#recovered-wiring).

## Getting started on Ubuntu

Save the downloadable firmware ZIP in `~/Downloads`. Use the file linked above for the offline installer. GitHub's source archive has a different directory layout. Check the images without connecting a board.

```bash
python3 "$HOME/Downloads/MiniR1-Fix4.zip" check
```

| Goal | Next step |
|---|---|
| Upgrade an original Mini R1, USB2 or Fix 3 image | [Repair the application](#upgrade-an-existing-mini-r1) |
| Install on a blank Mini R1 or switch ELRS versions | [Select the correct image](#1-fresh-installation-or-version-change-only) |
| Diagnose IMU or I²C behavior | [Inspect the sensors](#sensor-check-with-the-transmitter-off) |
| Pair a RadioMaster ELRS transmitter | [Bind and inspect](#2-bind-and-inspect) |
| Build from source | [PlatformIO instructions](docs/engineering.md#rebuilding) |

## Development

The [3.6.3](sources/ExpressLRS-3.6.3/src/src/) and [4.1.0](sources/ExpressLRS-4.1.0/src/src/) trees contain the modified ExpressLRS sources. Start with `R1Board.cpp` for the board integration, `R1Diag.h` for sensor diagnostics and `R1Flight.h` for attitude estimation, output mixing and safety checks. The [launcher](mini.py) and its dependencies run offline.

From a checkout with Python 3, Bash and a C++ compiler on Linux, run the checks without hardware.

```bash
python3 -B mini.py check
(cd dist && sha256sum -c SHA256SUMS)
bash tests/run.sh
```

The elrsFC integration, launcher and tests are distributed under [GPL-3.0-only](LICENSE). The project incorporates [ExpressLRS](https://github.com/ExpressLRS/ExpressLRS). Third-party dependencies retain their own licenses and notices in the source and vendor directories.

## Upgrade an existing Mini R1

Fix 4 continues to skip full-chip backups. It adds raw IMU snapshots and calibration diagnostics to the existing ExpressLRS and fixed-wing build. Existing backup files remain untouched. See [all terminal and monitor commands](COMMANDS.md).

```bash
sg dialout -c 'python3 "$HOME/Downloads/MiniR1-Fix4.zip" repair'
```

At the BOOT prompt, with USB-C facing down on the component side, hold upper SW1 while plugging in USB and then release SW1. If already connected, hold SW1, tap lower SW2 and release SW1. Press Enter. The repair checks the existing image and automatically selects its version and domain. For Fix 3 option 1 expect `Matched Fix3 3-ISM ELF ffde94017f6c1513`. Type R1 to confirm.

The installer reads a 256-byte application header and uses on-device region checksums. It leaves the bootloader intact and writes only the application, then verifies just those bytes. It leaves the partition table, NVS, OTA selection and filesystem out of the write ranges. Fix 4 has a separate standalone permission setting. Old standalone output permissions do not carry over. If the earlier build cannot be verified, the repair stops without a write.

Keep USB connected. Monitor startup is automatic. Tap SW2 only if prompted. Look for LIVE, fix=4, hdr=OK, cfg=BUILTIN and LOCK. The 500-sample stationary calibration should complete on a healthy level board. A STOP line means startup has been inhibited. Record the line and disconnect USB. Leave the transmitter off during the first check.

## Sensor check with the transmitter off

Keep the radio antenna connected. Use USB power only. Place the board on a level nonconductive support with the cable slack. Confirm `LOCK` in the monitor. Type each word in the live monitor and press Enter. These are separate from Ubuntu shell commands.

1. Wait five seconds, then type `why`. Copy the entire response before running `cal` or resetting. History is held in RAM.
2. Type `raw` to show four snapshots per second. Keep the PCB still and type `cal` to start a new test. The first usable sample establishes timing. A further 500 consecutive passing samples at about 250 Hz take about two seconds.
3. Wait five seconds. Type `why` again. Keep the lines beginning with `# WHY`, `# BREAK`, `# REJECT`, `# SKIP` and `# NOW` that appear. Use `normal` for one snapshot per second or `quiet` for status only.
4. After the calibration check, type `off` and confirm `LOCK`. With the transmitter still off, type `i2c` once. Save the `# I2C` line. Leave power to the motor and servos disconnected. On a STOP message or reboot, save the last stage and disconnect USB.

### How to read the IMU

Each `# RAW` line is a snapshot of the most recent sensor read. The firmware evaluates every usable reading even with printing paused. Stored failure snapshots capture events too brief to see in the live stream. The old Fix 3 log has no saved failure samples that Fix 4 can retrieve.

| Field | Meaning |
|---|---|
| `Araw`, `Graw` | Signed 16-bit accelerometer and gyro counts, in sensor X, Y, Z order. No axis remapping, bias subtraction or filtering. |
| `A_g`, `G_dps` | The same samples in g and degrees per second. This build uses 4096 counts per g and 32.768 counts per degree per second. |
| `\|A\|`, `\|G\|` | Three-axis magnitudes. On a still, level board expect approximately 1 g and close to 0 °/s. |
| `ms`, `age_ms`, `dt_us` | Sample time since boot, age at report time, and elapsed microseconds from the previous usable sample. First sample uses zero for its interval. |
| `gate`, `before` | The result for this exact sample and the streak length just before it. FIRST sets the timing baseline. DONE means calibration has completed. |
| `cal`, `best` | Current and longest passing streaks. A success stays at 500. `R` and `P` on the status line then show roll and pitch in degrees. |
| `resets`, `rejects`, `last` | Resets count broken nonzero streaks. Rejects count all failing samples, including failures at zero. Last identifies the most recent rejection, even after recovery. |
| `# WHY` | Counts by reason since boot or the last accepted `cal`. One sample can fail several checks. |
| `# BREAK` | The most recent sample that reset a nonzero streak. Read `before` and `gate` together. |
| `# REJECT` | The latest rejection if it happened at zero. If the latest rejection broke a streak, BREAK already shows it. |
| `# SKIP`, `# NOW` | Latest skipped sample, if any, and current reading. Increasing age or NO_DATA indicates that fresh samples may be missing. |

### Calibration limits

| Code | Condition in this firmware |
|---|---|
| `GYRO` | Combined gyro magnitude exceeds 3 °/s. A stationary bias or vibration can also contribute. |
| `NORM` | Combined acceleration is outside 0.92–1.08 g. |
| `Z_LOW` | Absolute Z acceleration is below 0.96 g. |
| `X_TILT` | Absolute X acceleration exceeds 0.10 g. |
| `Y_TILT` | Absolute Y acceleration exceeds 0.10 g. |
| `GAP` | More than 20,000 µs elapsed between usable samples. |

Checks use unrounded values. Multiple failures appear together, for example `gate=GYRO+X_TILT`. A normally changing `samples` count can coexist with `cal=0`. A failed check identifies the measured condition. It cannot by itself establish whether electrical noise, movement, bias or another cause produced it.

A poll with no fresh data increments `noReady`. A reserved −32768 value increments `invalid` and marks that sample INVALID16. Acceleration magnitude below 0.05 g or above 7.95 g increments `range` and marks it RANGE. These readings are skipped. A long interruption can trigger GAP on the next usable sample. Check the main `IMU` state and `samples` alongside the diagnostic lines.

### Why BAR showed 00

Fix 3 left both ID fields at zero when the optional I²C probe had not run. Fix 4 shows `MAG=SKIP BAR=SKIP` until you run `i2c`. The ICM-42688-P uses a separate SPI bus, so the ID check is independent of IMU calibration. Automatic I²C setup stays disabled because the earlier build reported bus timeouts.

The one-shot probe reads chip identifiers only. It does not report pressure, altitude or magnetic field strength. On PCB2, U5 pin 5 is grounded, so the expected BMP388 address is 0x76. The second address is also checked.

| Result | Interpretation |
|---|---|
| `MAG=40 BAR=50 0x76=50 0x77=NA` | Expected IDs in hexadecimal. A missing response at the unused alternative address is normal. |
| `LOW` | SDA or SCL was low at idle. The firmware skipped the transactions. Record the two idle levels. |
| `NA` | No complete ID read at that address. Check both addresses and the idle levels. |
| `00` or another unexpected number | The probe completed a read but returned an unexpected value. Record the whole line. |

## 1. Fresh installation or version change only

Use a standard Python 3 installation with a data-capable USB-C cable. The ZIP runs offline. No extraction, package installation or administrator privileges are needed for the installer if your account already has serial access.

1. Close serial monitors and disconnect other ESP devices. Remove servo power and unplug everything except the radio antenna and USB-C. Put the board level and still.
2. On the transmitter, read the version and region at the bottom of the ExpressLRS Lua tool. Use the 2.4 GHz ExpressLRS module. A CC2500 or 4-in-1 module alone cannot bind. For a multiband module use single-band 2.4 GHz.
3. Run the command below and pick the matching row. If both radios have the same ExpressLRS major version and region, install one image. If they differ, an image can only support one major version at a time.

```bash
sg dialout -c 'python3 "$HOME/Downloads/MiniR1-Fix4.zip" flash'
```

| Selection | Transmitter | RX build |
|---|---|---|
| 1 | 3.x, ISM2G4 | 3.6.3 ISM |
| 2 | 3.x, CE_LBT | 3.6.3 EU CE |
| 3 | 4.x, ISM2G4 | 4.1.0 ISM |
| 4 | 4.x, CE_LBT | 4.1.0 EU CE |

Use a domain allowed where you operate. The script never flashes the transmitter.

**At the BOOT prompt**, hold upper SW1, tap and release lower SW2, then let go of SW1. The component side faces up with USB at the bottom. Press Enter. The tool looks for the native Espressif serial device, identifies the ESP32-S3, checks embedded and detected flash size and stops if the chip reports secure boot or flash encryption. The chip ID cannot verify the PCB model.

The fresh install command replaces firmware and resets settings including pairing. It leaves the old filesystem partition unused. Confirm with R1 and keep USB connected. The tool verifies the written image and opens the monitor. It neither creates a backup nor changes eFuses.

## 2. Bind and inspect

Set a fresh EdgeTX fixed-wing model to AETR with no additional stabilization or mixes. Select standard **150 Hz 2.4 GHz LoRa**, Hybrid switches, one radio at a time. Turn off Model Match for initial checks. The FC ignores Full Res frames. A live RF link alone does not prove control packets are reaching the FC.

| Source | Physical output | Required input |
|---|---|---|
| CH1 | J1, aileron | Right stick roll command increases channel value |
| CH2 | J2, elevator | Nose-up command increases channel value |
| CH3 | J3, throttle | Bottom is approximately 1000 µs |
| CH4 | J4, rudder | Right rudder increases channel value |
| CH5 | Arm switch | Low disarms, high arms. Use Arm using CH5 on compatible EdgeTX builds. |
| CH6 | Mode switch | Low for manual, high for roll and pitch self-level |
| — | J5–J8 | Unused. No PWM pulses. |

With a fresh install, look for `BIND`. If it says `WAIT`, type `bind` in the monitor. Select **Bind** in the transmitter's ExpressLRS Lua tool. For a stored profile, use `off` first. When changing radios, turn off the previous transmitter. Radios sharing a binding phrase can share a receiver identity if their ELRS versions, domains and model settings agree. Otherwise bind the second transmitter separately. Do not share your binding phrase.

| Field | Bench acceptance check |
|---|---|
| RF | A radio revision other than 0000 or FFFF. RF_FAIL requires checking the radio and solder joints. The value alone cannot confirm reception. |
| RC, N, age | RC with N increasing and age well below 150 ms. If N stays zero, check the packet mode, model match, antenna, BUSY, DIO1, wiring and transmitter. |
| IMU | 47/OK, cal=500 and samples increasing. CAL needs a level, still board. FAIL or STALE blocks outputs. |
| MAG, BAR | Both show SKIP until the optional i2c command runs. With outputs locked and transmitter off, type i2c. Expected IDs are 40 and 50 in hexadecimal for LIS2MDL and BMP388. |
| CH | Six channels in equivalent pulse widths. Ignore values before the first valid control packet. Check order and signs. |
| R, P | Estimated roll and pitch in degrees. Use the nose step below before interpreting signs. |
| OUT | Requested widths for J1–J4. These are calculated values, independent of the output lock. |
| LOCK, SERVO, PWM | LOCK inhibits U6. SERVO holds J3 at 1000 µs. PWM allows armed proportional throttle. |
| saved, auto | A stored standalone profile and its permission for the current session. trip=1 requires a reset and investigation. |

## 3. Calibrate orientation with outputs locked

Mount parallel to the wing plane with a PCB edge pointing forward. The nose can face any of four edges. Use `cal` to repeat the still calibration. With the board in its intended mounting orientation, raise the nose 30–50 degrees with the wings level. Hold still and type `nose`. Lower the nose to level. The first axis number should now be one of ±1 or ±2. Check that nose up increases P and right wing down increases R. If either sign is wrong, stop and repeat the calibration. A saved mount can be cleared with `forget`.

Keep propulsion disconnected. With CH3, CH5 and CH6 low for at least one second, verify READY. Raise CH5. The monitor may say ARM while still showing LOCK. This tests the control calculations with physical outputs inhibited. Test stick directions and both modes, then lower CH5. Power off the transmitter to confirm that the link goes stale and the controller returns to SAFE. A new low-switch dwell and rising edge are required after signal loss.

## 4. Servo and standalone bench tests

USB powers logic. The buffer and servo headers require a separate regulated 5 V supply. With power off check J14 polarity, the common ground and the supply's current limit before powering servos. J14 odd pins form the 5 V column, even pins ground. The right-side J1–J8 headers run signal, 5 V, ground from left to right in the diagram. Leave J13 disconnected. Never feed a flight pack into J14 or a servo pin.

1. Begin with a scope or logic analyzer and no servos. Then check one unloaded servo at a time. Keep the propeller off and the motor and ESC physically disconnected. Verify MAN, READY, learned axes, level attitude and valid RC input.
2. Type `servo`, confirm with `BENCH`, wait for READY again, then raise CH5. J3 stays at 1000 µs. The surface commands are neutral until armed. In manual, right roll should raise the right aileron and lower the left, nose up should raise the elevator and right rudder should move it right. Check that the linkages cannot bind.
3. In LEVEL, center the sticks. Lower the right wing and check for a left roll correction. Raise the nose and check for down elevator. If a surface moves the wrong way, disarm, type `off`, toggle `rev1`, `rev2` or `rev4`, and repeat. Resolve channel input signs separately. Rudder stays manual. This is a single aileron signal for a linked mechanism or suitable Y harness.
4. Check loss of signal with the motor still disconnected. Verify the actual pins, not just the display. With no new valid frames for 150 ms, lost model match or stale IMU, the software inhibits the buffer. High impedance is not a commanded pulse. Validate downstream failsafe behavior separately. There is also a best-effort software timer that inhibits the buffer after a control task stall. It cannot cover a complete processor failure.
5. For a **scope-only** throttle test, disarm, type `off`, then `pwm` and confirm. After a new low dwell and arm transition J3 now follows throttle. Ensure the ESC is unplugged. Check for approximately 1000–2000 µs at 50 Hz. Use `off` to inhibit the buffer again.
6. Optional independent bench operation is opt-in. Only after a successful armed SERVO test and direction and failsafe checks, disarm, type `off`, return to level and leave CH3/5/6 low until READY. Type `savebench` and confirm with `SAVE BENCH`. It stores the mount and reversals. **On future boots this allows physical PWM including throttle without USB.** With motor and ESC still disconnected, cycle power, wait for calibration, a good link and the low dwell in MAN, then deliberately switch CH5 high. After signal loss, switch low and repeat the full startup checks. `off` suppresses automatic operation for the current boot. `forget` also clears the stored profile. Check saved=0 before unplugging. Quitting the monitor requests `off`. A pulled USB cable provides no stop command.

Do not fly this build. The 250 Hz task uses a complementary filter and provisional PD gains with ±25° roll and ±15° pitch targets. Manual surface travel is ±350 µs around 1500 µs. The controller disarms if self-level sees an unlearned orientation, over 80° bank or over 65° pitch. There is no airspeed, navigation, heading hold, coordinated turn compensation, stall protection, redundant sensor, or independent hardware failsafe. Mechanical travel, sensor bias under vibration, real loop timing, orientation, link range, power integrity, signal loss handling and control stability are unverified.

## Commands, evidence and recovery

[All commands](COMMANDS.md) · [Engineering notes](docs/engineering.md) · [Pad export](docs/pad-map.csv) · [Routing check](docs/routing-check.csv) · [Host tests](docs/test-log.txt) · [Simulated upgrades](docs/recovery-tests.txt)

Keep prior flash images private. To roll back using an existing image, use restore with the original matching filename and sidecar. That action replaces the entire chip contents without creating a new backup.
