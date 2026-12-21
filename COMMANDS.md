# Mini R1 Fix 4 commands

Keep the antenna connected. Use USB power only. Disconnect the flight battery, ESC, motor and servos. Remove the propeller. These commands assume the ZIP is in ~/Downloads on Ubuntu and your account belongs to dialout. The ZIP runs directly. No extraction or sudo is needed.

## Upgrade from Fix 3

If a monitor is open, type `quit` there first. In the Ubuntu terminal, run the command below. The firmware revision number and the ExpressLRS version are independent. The installer keeps your current ELRS version and domain. Fix 4 starts with a separate bench profile and does not import older PWM permissions, orientation or reversals. No action in Fix 4 creates a flash backup.

```bash
sg dialout -c 'python3 "$HOME/Downloads/MiniR1-Fix4.zip" repair'
```

1. At ENTER BOOT MODE NOW, hold upper SW1 and connect USB, then release SW1. If already plugged in, hold SW1, tap lower SW2 and release SW1. USB-C faces down with the components facing you.
2. Press Enter. On the Fix 3 option 1 installation look for `Matched Fix3 3-ISM ELF ffde94017f6c1513`. The installer selects the same ELRS version and region.
3. Type `R1` and press Enter. Keep the USB cable connected. The installer verifies the written bytes and opens the monitor.
4. If asked, press only SW2 once. Keep the board still and level. Look for `LIVE`, `fix=4 hdr=OK cfg=BUILTIN`, `LOCK`, then `IMU=47/OK` with `cal=500`. A radio ID of 0000 or FFFF, RF_FAIL, a STOP message or a repeated reset requires investigation. Keep propulsion disconnected.
5. The monitor starts automatically. Type `why` before `cal`. If a command is denied, leave the output lock in place.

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

## Ubuntu terminal reference

Run commands individually. No argument opens the monitor. Use only one terminal connected to the board at a time.

| Action | Purpose |
|---|---|
| `repair` | Recognize original, USB2 and Fix 3 releases, preserve version and region, update only the application. Requires BOOT when prompted. |
| `monitor` | Normal boot. Show startup diagnostics and live reports. |
| `check` | Validate the four images offline. |
| `probe` | Check the chip and flash capacity using a RAM helper. Requires BOOT. No flash write. Tap SW2 to exit. |
| `flash` | New install or deliberate change of version or region. Replaces firmware and resets settings including pairing. Requires BOOT. |
| `commands` | Print this reference offline. |
| `guide` | Print full setup and bench test instructions offline. |
| `--help` | Show syntax and options. |
| `restore --backup PATH` | Replace all 8 MiB with an existing same-chip image. Requires its .sha256 file and BOOT. No backup is created. Use only for deliberate rollback. |

```bash
sg dialout -c 'python3 "$HOME/Downloads/MiniR1-Fix4.zip" monitor'
```

```bash
python3 "$HOME/Downloads/MiniR1-Fix4.zip" check
python3 "$HOME/Downloads/MiniR1-Fix4.zip" commands
python3 "$HOME/Downloads/MiniR1-Fix4.zip" guide
python3 "$HOME/Downloads/MiniR1-Fix4.zip" --help
```

```bash
sg dialout -c 'python3 "$HOME/Downloads/MiniR1-Fix4.zip" probe'
```

For a fresh install only, select 1 for 3.6.3 ISM, 2 for 3.6.3 CE, 3 for 4.1.0 ISM or 4 for 4.1.0 CE. Check transmitter settings first.

```bash
sg dialout -c 'python3 "$HOME/Downloads/MiniR1-Fix4.zip" flash'
```

If several devices are present, append `--port /dev/ttyACM0` inside the single quotes with the actual port. To list available ports and any prior images, use the following commands.

```bash
ls -l /dev/ttyACM*
id -nG
ls -lh "$HOME/elrsFC-backups/"
```

Only to roll back to a known working image, replace ORIGINAL_NAME.bin with the exact previous filename. The crash build should not be restored.

```bash
sg dialout -c 'python3 "$HOME/Downloads/MiniR1-Fix4.zip" restore --backup "$HOME/elrsFC-backups/ORIGINAL_NAME.bin"'
```

To save a text log instead of opening a second monitor, first quit any running monitor. This records a new session in your home directory. It does not back up flash.

```bash
sg dialout -c 'python3 -u "$HOME/Downloads/MiniR1-Fix4.zip" monitor' | tee "$HOME/MiniR1-$(date +%Y%m%d-%H%M%S).log"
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
| `rev1`, `rev2`, `rev4` | Toggle aileron, elevator or rudder direction individually. |
| `servo` | Bench output test. J3 stays at 1000 µs. Requires confirmation with BENCH. |
| `pwm` | Scope-only test. Can generate throttle pulses on J3. Remove ESC and motor. Requires BENCH. |
| `savebench` | After successful tests only. SAVE BENCH explicitly allows standalone PWM including throttle on later boots. |
| `forget` | Lock outputs and clear the Fix 4 standalone profile. |
| `quit`, `q`, `exit` | Request output lock and close the monitor. Check that the board acknowledged the lock. |

When BIND is displayed, choose Bind in SYS → Tools → ExpressLRS on the transmitter. Confirm RC with a rising N and changing CH values. The CH5 switch controls arming. CH6 selects manual or self-level. The bench controller accepts standard Hybrid or Wide modes. Use 150 Hz LoRa, AETR and a 2.4 GHz ELRS transmitter matching the firmware major version and domain. Do not fly this build.
