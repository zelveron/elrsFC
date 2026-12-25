# Mini R1 Fix 10 commands

Keep the antenna connected. Use USB power only. Disconnect the flight battery, ESC, motor and servos. Remove the propeller. These commands assume the ZIP is in ~/Downloads on Ubuntu and your account belongs to dialout. The ZIP runs directly. No extraction or sudo is needed.

## Fix 10 Servo Test

Use [the USB GUI procedure](docs/fix10.md) for powered servo testing. The GUI handles the start request, session number, heartbeat and release. A test never requires the terminal commands `servo` or `pwm`. Physical outputs are shown as TEST only while the servo buffer is enabled. Motor commands in the new test read zero for no PWM. `off` stops an active test. Test sessions also accept `ststop` without a confirmation or token.

The USB-only startup precautions above apply to firmware updates and setup. A regulated 5 V BEC is permitted in Servo Test with the motor disconnected, propeller removed and ESC signal lead isolated. Never update or restart with the BEC connected.

## Diagnostics and calibration

Use the [Fix 9 guide](docs/fix9.md) for the GUI workflow, sensor wiring, virtual modes and limitations. Dashboard frames retain the base protocol identifier `r1=6` and include `build=10`. The RAM blackbox now returns 26 fields, including three requested rates.

| Command | Purpose |
|---|---|
| `dash` | Subscribe to status, controller timing, requested rates, GNSS and magnetic readings. The console renews this automatically. |
| `tuning` | Read the 20 running calibration, blend, gain, twin and compass values. |
| `tune9` followed by 20 comma-separated integers | Used by Calibration to store validated values with readback while locked and disconnected from RF. Restart to apply. Use the GUI for units and ranges. |
| `spectrum` | Request 256 six-axis samples with physical outputs locked. Wait for transfer to finish before repeating. |
| `hil` followed by a virtual packet | Used by Simulator over USB only. It latches the physical gate off for the rest of this boot. Restart when finished. |

## Upgrade from Fix 9 or earlier

If a monitor is open, type `quit` there first. In the Ubuntu terminal, run the command below. The firmware revision number and the ExpressLRS version are independent. The installer keeps your current ELRS version and domain. Fix 10 uses the same settings namespace as Fix 9. Clear any standalone bench permissions before upgrading. There is no automatic flash backup.

```bash
sg dialout -c 'python3 "$HOME/Downloads/MiniR1-Fix10.zip" update'
```

1. Close any dashboard or serial monitor and confirm the USB-only bench setup. Press Enter. The installer requests the ROM downloader over USB. For manual recovery only, hold SW1, tap SW2 and release SW1 before running the command with --manual-boot.
2. On the Fix 4 option 1 installation look for `Matched Fix4 3-ISM ELF 025d5300da738c78`. The installer selects the same ELRS version and region.
3. Type `R1` and press Enter. Keep the USB cable connected. The installer verifies the written bytes and opens the monitor.
4. If asked, press only SW2 once. Keep the board still and level. Look for `LIVE`, `fix=10 hdr=OK cfg=BUILTIN`, `LOCK`, then `IMU=47/OK` with `cal=500`. A radio ID of 0000 or FFFF, RF_FAIL, a STOP message or a repeated reset requires investigation. Keep propulsion disconnected.
5. The monitor starts automatically. Type `why` before `cal`. If a command is denied, leave the output lock in place.

## Sensor check with the transmitter off

Keep the radio antenna connected. Use USB power only. Place the board on a level nonconductive support with the cable slack. Confirm `LOCK` in the monitor. Type each word in the live monitor and press Enter. These are separate from Ubuntu shell commands.

1. Wait five seconds, then type `why`. Copy the entire response before running `cal` or resetting. History is held in RAM.
2. Type `raw` to show four snapshots per second. Keep the PCB still and type `cal` to start a new test. The first usable sample establishes timing. A further 500 consecutive passing samples at about 250 Hz take about two seconds.
3. Wait five seconds. Type `why` again. Keep the lines beginning with `# WHY`, `# BREAK`, `# REJECT`, `# SKIP` and `# NOW` that appear. Use `normal` for one snapshot per second or `quiet` for status only.
4. After the calibration check, type `off` and confirm `LOCK`. With the transmitter still off, type `i2c` once. Save the `# I2C` line. Leave power to the motor and servos disconnected. On a STOP message or reboot, save the last stage and disconnect USB.

### How to read the IMU

Each `# RAW` line is a snapshot of the most recent sensor read. The firmware evaluates every usable reading even with printing paused. Stored failure snapshots capture events too brief to see in the live stream. The old Fix 3 log has no saved failure samples that Fix 10 can retrieve.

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

### Barometer and magnetometer

The dashboard subscribes with the native USB command `dash` and refreshes that subscription every two seconds. The auxiliary task tries to read both chips while a dashboard is watching. It uses bounded open-drain transfers and can fall back to the ESP32 peripheral at 100 kHz. It retries after five seconds if data are missing. The ICM-42688-P uses separate SPI lines.

The terminal command `i2c` runs a separate one-shot ID check. Its results appear on the plain status line, which can still show SKIP when the dashboard has live readings. PCB2 grounds pin 5 on U5. The expected address is 0x76. The probe checks 0x77 as well. For probe points see the [bench record](docs/fix5-tests.md).

| Result | Interpretation |
|---|---|
| `MAG=40 BAR=50 0x76=50 0x77=NA` | Expected IDs in hexadecimal. A missing response at the unused alternative address is normal. |
| `LOW` | SDA or SCL was low at idle. The firmware skipped the transactions. Record the two idle levels. |
| `NA` | No complete ID read at that address. Check both addresses and the idle levels. |
| `00` or another unexpected number | The probe completed a read but returned an unexpected value. Record the whole line. |

## Terminal reference

On Windows use Python 3 in PowerShell. Run `python MiniR1-Fix10.zip update` from the download directory. Add `--port COM3` to choose a specific port. The examples below use Ubuntu.

Run commands individually. No argument opens the monitor. Use only one terminal connected to the board at a time.

| Action | Purpose |
|---|---|
| `boot` | Enter the ROM downloader without writing. Follow with update --manual-boot or use probe to restart. |
| `update` or `repair` | Recognize original, USB2, Fix 3, Fix 4, Fix 5, Fix 6 and Fix 9 releases, preserve version and region, update only the application. Starts the downloader over USB. |
| `monitor` | Normal boot. Show startup diagnostics and live reports. |
| `check` | Validate the four images offline. |
| `probe` | Check the chip and flash capacity using a RAM helper. Restarts the board automatically. No flash write. |
| `flash` | New install or deliberate change of version or region. Replaces firmware and resets settings including pairing. Uses USB boot. |
| `commands` | Print this reference offline. |
| `guide` | Print full setup and bench test instructions offline. |
| `--help` | Show syntax and options. |
| `restore --backup PATH` | Replace all 8 MiB with an existing same-chip image. Requires its .sha256 file and a USB connection. No backup is created. Use only for deliberate rollback. |

```bash
sg dialout -c 'python3 "$HOME/Downloads/MiniR1-Fix10.zip" monitor'
```

```bash
python3 "$HOME/Downloads/MiniR1-Fix10.zip" check
python3 "$HOME/Downloads/MiniR1-Fix10.zip" commands
python3 "$HOME/Downloads/MiniR1-Fix10.zip" guide
python3 "$HOME/Downloads/MiniR1-Fix10.zip" --help
```

```bash
sg dialout -c 'python3 "$HOME/Downloads/MiniR1-Fix10.zip" probe'
```

For a fresh install only, select 1 for 3.6.3 ISM, 2 for 3.6.3 CE, 3 for 4.1.0 ISM or 4 for 4.1.0 CE. Check transmitter settings first.

```bash
sg dialout -c 'python3 "$HOME/Downloads/MiniR1-Fix10.zip" flash'
```

If several devices are present, append `--port /dev/ttyACM0` inside the single quotes with the actual port. To list available ports and any prior images, use the following commands.

```bash
ls -l /dev/ttyACM*
id -nG
ls -lh "$HOME/elrsFC-backups/"
```

Only to roll back to a known working image, replace ORIGINAL_NAME.bin with the exact previous filename. The crash build should not be restored.

```bash
sg dialout -c 'python3 "$HOME/Downloads/MiniR1-Fix10.zip" restore --backup "$HOME/elrsFC-backups/ORIGINAL_NAME.bin"'
```

To save a text log instead of opening a second monitor, first quit any running monitor. This records a new session in your home directory. It does not back up flash.

```bash
sg dialout -c 'python3 -u "$HOME/Downloads/MiniR1-Fix10.zip" monitor' | tee "$HOME/MiniR1-$(date +%Y%m%d-%H%M%S).log"
```

## Inside the live monitor

Type one command at a time and press Enter. Leave all external power disconnected during recovery. Output commands are separate bench procedures described in the guide.

| Command | Function |
|---|---|
| `help` | Show monitor help. |
| `raw` | Show sensor snapshots at 4 Hz. |
| `normal` | Restore the default 1 Hz snapshot rate. |
| `quiet` | Hide automatic sensor lines. Keep the normal status line. |
| `why` | Print the current calibration counts and recorded samples, including the last cause of a reset. |
| `off` | Request output lock and suppress automatic bench output for this session. Confirm LOCK. |
| `i2c` | ID checks for LIS2MDL and BMP388. Requires outputs off, disarmed and no live RC link. |
| `bind` | Request ELRS pairing when the radio says WAIT. |
| `cal` | Clear calibration history, reset orientation learning and restart still calibration. Requires no saved profile and outputs locked. |
| `nose` | Learn mounting direction with the nose held 30–50° up and wings level. |
| `rev1`, `rev2`, `rev4` | Legacy linkage reversal for the first aileron, elevator or rudder. Flips both pilot and correction signs. Use Servos to change just one. |
| `servo` | Bench output test. The configured throttle port stays at 1000 µs. Requires confirmation with BENCH. |
| `pwm` | Scope-only test. Can generate throttle pulses on the configured throttle port. Remove ESC and motor. Requires BENCH. |
| `savebench` | After successful tests only. SAVE BENCH explicitly allows standalone PWM including throttle on later boots. |
| `forget` | Lock outputs and clear the stored standalone profile. |
| `quit`, `q`, `exit` | Request output lock and close the monitor. Check that the board acknowledged the lock. |

When BIND is displayed, select Bind in the transmitter's ExpressLRS tool. Confirm RC with a rising N and changing CH values. CH5 arms the controller. By default CH6 selects Manual, Gyro or Acro. The Wi-Fi page lets you move the switch to CH6 through CH12, reassign the three positions and select Level. Use standard Hybrid or Wide, 150 Hz LoRa and an ELRS transmitter matching the firmware major version and domain. The four primary channels default to AETR. Verify the assigned order before testing.

## Dashboard and native USB commands

Use Connect USB in the dashboard or a serial terminal at 115200 baud for these additional commands. The interactive monitor also accepts wifi and webcheck. Only native terminals and the dashboard use dash. Avoid logging credentials.

| Native command | Function |
|---|---|
| `config` | Return the staged mapping in a CONFIG line. |
| `set6 <csv>` | Save 72 validated byte values while locked, disarmed and without an RC connection. A STORED line confirms the readback. Prefer Save to board in the GUI. |
| `blackbox` | Request the RAM recording over USB with outputs locked. |
| `logclear` | Discard the RAM ring and resume recording. |
| `dash` | Subscribe to JSON lines at up to 10 Hz for five seconds. |
| `wifi` | Show the network name, shared setup password and URL once the setup AP is ready. |
| `webcheck` | Check the active WPA2 credentials against the build, report DHCP server status and client count, and request the settings through the local HTTP server. An external device must test joining over the air. |

After 60 seconds without an initial connection the board enters setup mode. Only off, why, i2c and the dashboard commands above remain available. Reset with SW2 to return to receiver mode. Do not fly this build.
