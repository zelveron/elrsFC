# elrsFC · Mini R1 · Fix 10

> **PCB2 R1 hardware notice.** One board emitted smoke on USB power. The cause is unresolved. Disconnect any board that overheats or emits smoke and keep it out of service. Read the [inspection drawing](hardware/PCB2/MiniR1-PCB2-Inspection.pdf) before building or troubleshooting this revision.

The Mini R1 runs a 2.4 GHz ExpressLRS receiver and a 250 Hz fixed-wing control loop on one ESP32-S3. Fix 10 adds a [USB Servo Test tab](docs/fix10.md) with a firmware-enforced motor lock, physical header controls, endpoint and sweep checks, and a disarmed live ELRS mixer. Start at 25% travel. The other 16 tabs retain the [previous console features](docs/fix9.md).

**Navigation is advisory on the board.** An M80Q can supply position over J9 and a QMC5883L or IST8310 can supply magnetic data over J12. Follow the [wiring and voltage checks](docs/fix9.md#axisflying-m80q-and-external-compass) first. Return to home, waypoint tracking and landing are virtual exercises only. Actual link loss inhibits the physical output buffer.

> **Bench firmware only.** Remove the propeller and keep the radio antenna fitted. Use USB alone for updates and configuration. Follow the [servo power and isolation procedure](docs/fix10.md) before applying a regulated 5 V BEC for a surface test. Control tuning, RF range, physical PWM, link-loss behavior at the actuators and flight stability require independent validation.

[Open the USB dashboard file](dashboard/index.html) · [Offline installer](dist/MiniR1-Fix10.zip) · [Checksums](dist/SHA256SUMS) · [USB commands](COMMANDS.md) · [Wiring and builds](docs/engineering.md) · [Verification](docs/fix10-tests.md)

![Fix 10 Servo Test with a simulated device](docs/Fix10-Servo-Test.png)

## Use the USB dashboard

1. Close other serial monitors or previews using the board. On Windows, copy just [MiniR1-USB.exe](dist/MiniR1-USB.exe) and double-click it. This unsigned launcher opens the embedded console in installed Edge or Chrome. It works offline without Python, a local server or a fixed COM number. You can also open [MiniR1-USB.html](dist/MiniR1-USB.html) directly in desktop Chrome or Edge. In the installer ZIP, extract and open `dashboard/index.html`.
2. Select **Connect USB** and choose the Espressif USB Serial/JTAG device. The dashboard waits for a Mini R1 status line. **Try demo** uses simulated data, with writes disabled.
3. Leave the board flat and still. The IMU needs 500 successive acceptable samples. During CAL, the horizon shows approximate sensor tilt from acceleration. The flight controller ignores this preview. After calibration it shows filtered roll and pitch. Yaw is an angular rate in degrees per second.
4. Use **System** to inspect rejected samples, bus IDs, radio quality and stored permissions. For a new mounting direction, hold the nose up 30–50° with wings level and use **Learn nose**. Confirm that right wing down gives positive roll and nose up gives positive pitch. Keep the output gate locked.

The dashboard shows the raw sensor counts and scaled values, calibration, rates, pressure, sensor temperature, relative barometric altitude, magnetic field, receiver data, selected mode and calculated outputs. The barometer uses the first valid pressure sample as its reference. The onboard magnetometer is uncalibrated. The external compass has its own calibration. GPS track, relative yaw and magnetic heading are separate quantities. The board does not measure battery voltage, airspeed or actual servo position.

**Earlier versions.** Legacy streams can be viewed with limited functionality. Use matching Fix 10 firmware to save the new settings. To update from the dashboard extract the full kit and start [Open-MiniR1.cmd](Open-MiniR1.cmd) on Windows. The standalone viewer has no updater service.

**Rebuilding the portable console.** From the repository root in PowerShell on Windows, run `.\dashboard\build-usb.ps1` and then `node tests/usb-desktop.js` with Playwright and Chromium installed. Set CHROME_BIN to test an existing Chrome binary. The build embeds the offline page using the .NET Framework compiler. The launcher unpacks the page to `%TEMP%\elrsFC\MiniR1-USB.html`. Run the EXE with `--check` to verify extraction and browser discovery without opening a window or touching any serial port.

## Configure with Wi-Fi

1. Boot or reset with the transmitter off. If no ELRS connection has occurred by 60 seconds from boot, the receiver stops its RF service, disables the servo buffer and starts a WPA2 access point. This also works during initial binding. After an established link, subsequent RF loss cannot trigger automatic Wi-Fi for that boot.
2. This build uses the shared, case-sensitive password `zelveronELRS` on every Mini R1. The first setup session replaces any previously generated key. Forget the old network on your phone or PC before reconnecting. To confirm the active SSID and password, use **System → Show Wi-Fi key** over USB or the `wifi` terminal command. Anyone with access to the firmware or source has this password. Only use setup mode where you trust nearby users.
3. Join the displayed `MiniR1-XXXXXX` network from a phone or PC. Stay connected if the device reports no internet. Open [http://192.168.4.1/](http://192.168.4.1/) and choose **Servos**. The page lives in firmware and needs no internet. Anyone with the key can change the configuration while in setup mode.
4. Choose channels, physical ports, signs and control settings. Select **Save to board** and check the readback message. Settings apply on reset. A save revokes the stored standalone bench profile, including its mounting and legacy reversal data. The running map remains unchanged. The Wi-Fi page displays saved settings, while USB and mixer telemetry describe the active map.
5. Switch the transmitter on with CH5 low, throttle at its configured idle endpoint, and the mode switch at Manual. Tap SW2 or use **Restart board** in the USB dashboard. Reconnect USB and check the resulting map, calibration, orientation and directions before any output test. A fresh board normally reports BIND. Use the transmitter's ExpressLRS Bind command before the 60-second timeout.

## Setup wizard and USB saves

Keep the propeller and actuator power disconnected and leave outputs locked. In **Receiver**, use **Detect sticks** with a live matched ELRS link, CH5 low and throttle idle. Capture the starting positions, then move one requested primary stick by more than 240 µs for at least three frames and return it. **Setup wizard** also accepts manual selections. The preview uses the draft mix and a proportional Gyro response. It cannot prove mechanical direction. Check pilot and stabilization separately.

Use **Aircraft** to select the nose axis or capture the result of **System → Learn nose**. Draft changes apply to the editor and wizard. The dashboard continues to show the running map. Use **Save locally** for named browser profiles, or export a JSON file for another machine. Profiles contain settings only.

Turn the transmitter off and wait for SAFE, LOCK and no link. In either console, choose **Save to board**. The firmware validates the 72 settings, revokes stored standalone output permission, writes the settings and reads them back. A USB save inhibits outputs for this boot. Restart with the transmitter off, then reconnect to verify the map. A save does not enable physical outputs. Only the separate Servo Test page can request temporary surface signals in the USB GUI. A link loss after a previous connection cannot start the setup AP. USB saves remain available in WAIT or BIND.

## Airframes

- Conventional uses aileron, elevator, throttle and rudder with optional mirrored aileron and flap.
- Flying wing replaces elevator and aileron with two elevons. Each combines half roll and half pitch. The second elevon has the opposite pitch term before its output direction sign. A separate rudder is optional.
- V-tail uses the elevator and rudder headers for pitch plus or minus yaw with half weight on each term. Review mounting and signs before testing.
- Twin motor assigns left and right throttle to roles 3 and 5. A separate servo output remains available for flaps. Verify both motor assignments with propulsion disconnected.
- Flaps use a spare output with a CH6–12 input distinct from the mode channel. An expired flap channel returns to center. Differential reduces negative aileron travel. It does not apply to elevons.

## Channel routing

| Function | Default receiver source | Default servo header | Configuration |
|---|---|---|---|
| Aileron | CH1 | J1 | Independent pilot and FC directions |
| Elevator | CH2 | J2 | Independent pilot and FC directions |
| Throttle | CH3 | J3 | Input reversal also changes the arming idle test. The low-output command remains 1000 µs. |
| Rudder | CH4 | J4 | Independent pilot and FC directions |
| Second aileron | Same as roll | Off | Choose a spare port. Both signs initially mirror the first aileron. |
| Arm | CH5 | Internal | Low disarms. High requires a new low dwell and deliberate rising edge. |
| Three-position switch | CH6 | Internal | Choose CH6–CH12 and assign low, middle and high independently. |

Aileron, elevator, throttle and rudder use each of CH1–CH4 once, in any order. Every active output needs a unique J1–J8 header. Unused pins remain low. Use standard 2.4 GHz LoRa at 150 Hz and Hybrid or Wide switches for initial tests. CH5 carries the dedicated arm bit. Auxiliary values rotate between packets and have a separate freshness check. Full Res and team racing are outside the supported FC configuration. See [ExpressLRS switch modes](https://www.expresslrs.org/software/switch-config/).

**Example.** Your right stick correctly raises the right aileron, but tilting the right wing down in Level produces more right roll. Keep **Pilot** as it is. Reverse **FC correction** on that surface and repeat both checks. For an independently wired left servo, assign Aileron 2 to its own header and check both directions there as well. A wrong feedback sign can destabilize the aircraft.

In the mixer, Pilot Δ and FC Δ show signed contributions before clamping. Surface travel defaults to 1500 ±350 µs. Subtrim is ±100 µs. Each side accepts 100–500 µs in 5 µs steps, with a separate 10–100% scale. All endpoints must remain within 1000–2000 µs. Throttle shows the amount above 1000 µs and is limited to 1000–2000 µs. Mixed is the calculated request. Pin cmd reflects the output gate and servo-test throttle clamp. It cannot measure the electrical waveform. LOCK inhibits U6, so there is no commanded pulse. ARM can appear during a locked calculation test.

## Mode behavior

| Mode | Default switch position | Effect |
|---|---|---|
| Manual | Low | Direct surface commands with deadband and travel limits |
| Gyro | Middle | Adds body-rate damping on roll, pitch and yaw. No self-leveling. |
| Acro | High | Body-rate PID with filtered derivative on measured rate and bounded integral. Defaults use P only. Full-stick targets default to 150, 100 and 90 °/s. Center requests zero rotation. |
| Level | Assign in place of Gyro or Acro | Roll and pitch angle targets with rate damping. Defaults are ±25° and ±15°. Rudder stays manual. |
| Angle hold | Assign in place of Gyro or Acro | Captures bank and pitch independently on stick release within the configured limits. |

Choose three different modes including Manual. To calculate armed outputs, first hold Manual, CH5 low and throttle idle continuously for one second until READY. Then raise CH5. Assisted modes require a configured or learned nose. While already armed with valid controls, an IMU fault, missing mounting direction in assist or a Level excursion past 80° bank or 65° pitch falls back to Manual. A healthy Manual selection clears the latch. A fresh arm requires a healthy IMU. Lost link, invalid arm input, stale mode slot or primary packet age at the configured limit (60–150 ms, default 150) inhibits the gate and clears arming. Physical response to a missing pulse depends on the connected equipment. Never assume that a disabled buffer stops an ESC.

**Tuning** exposes independent Acro rate P, I and D settings per axis. Error is normalized by target rate. P uses percent, I uses percent per second with integral limited to 0.3, D uses milliseconds on the filtered measurement derivative with a 0.4 limit. Each reset or mode change clears the integrator. Gains are provisional. The real control loop has no stall protection, mission guidance or airspeed compensation.

## Blackbox and transmitter telemetry

Use **Blackbox → Start recording** for up to 18,000 incoming frames. Export and import JSON or replay in place. The on-board RAM ring holds 160 compressed samples at approximately 10 Hz and freezes on a detected link loss or watchdog trip. Read it over locked USB before removing power. It includes attitude, measured and requested rates, primary channels, arm and mode channel, output commands, mode, gate and status. It omits raw sensor and pilot/FC breakdowns. Restarting the logger discards RAM samples.

Enable **Aircraft → ELRS downlink** for CRSF flight mode, mounted attitude and valid relative barometric altitude with vertical speed. Gyro yaw is relative and drifts. Use CRSF receiver protocol, standard matched packets, telemetry enabled on the radio, then discover sensors in EdgeTX. Receiver shows the frame queue count. Test actual reception separately. A valid fresh GPS fix with course enables the optional GPS frame. No battery reading is synthesized.

## Installation and commissioning

On Windows with Python 3 installed, extract the package and double-click [Update-MiniR1.cmd](Update-MiniR1.cmd) to use automatic USB boot. Close all serial monitors and the USB dashboard first.

To use the terminal, check the package before connecting a board. The second command automatically enters the bootloader over native USB and updates only a recognized earlier application, preserving the bootloader, partition table, receiver configuration and data partition. Use `python3` on Linux.

```sh
python MiniR1-Fix10.zip check
python MiniR1-Fix10.zip update
```

Close the dashboard or monitor first. Confirm the bench setup, then check the selected image and type R1 when prompted. The installer checks whether the exact build is present before writing. It restarts the receiver over USB after a verified update or a match. No button presses are needed on a working USB connection.

**Boot separately.** With the transmitter off and SAFE and LOCK displayed, choose **System → Enter bootloader** in the desktop dashboard. Alternatively run `python MiniR1-Fix10.zip boot`. Once in the downloader, use `python MiniR1-Fix10.zip update --manual-boot` to connect without resetting it again. Use `python MiniR1-Fix10.zip probe` to return to normal operation without writing. If automatic boot fails, hold SW1, tap SW2 and release SW1 before using `--manual-boot`. The desktop **Restart board** button also exits Wi-Fi setup when USB is connected and the receiver is locked.

A blank board or intentional version change uses `flash`, which replaces settings. The four included builds are 3.6.3 ISM, 3.6.3 EU CE/LBT, 4.1.0 ISM and 4.1.0 EU CE/LBT. Match your transmitter's major version and region. Keep power connected through verification. No automatic backup is made. Use `quit` to release the monitor before opening the dashboard.

Use [Servo Test](docs/fix10.md) to check physical travel in the GUI. It isolates the motor pins for the rest of the boot and requires a current USB session. Keep the ESC signal lead isolated and the motor disconnected. The older terminal commands have different behavior and permissions. In particular, the legacy terminal command `servo` sends a 1000 microsecond idle pulse on throttle roles. Do not use those commands for this BEC test.

![Mini R1 board and connector map](docs/board.svg)


## PCB2 manufacturing files

### R1B silkscreen revision

[Complete JLCPCB package](hardware/PCB2/MiniR1-PCB2-R1B-JLCPCB.zip) · [Assembly guide (PDF)](hardware/PCB2/R1B/MiniR1-PCB2-R1B-Assembly.pdf) · [Order notes](hardware/PCB2/R1B/READ-FIRST.txt)

R1B adds pin 1 and polarity marks, antenna orientation and component labels. Only the front and back silkscreens changed. The copper, drills, masks, paste, board outline, BOM and placement data match R1. The cause of the reported overheating remains unresolved.

1. Extract the complete package. Use the [Gerber ZIP](hardware/PCB2/R1B/Upload/MiniR1-PCB2-R1B-Gerbers.zip), [BOM](hardware/PCB2/R1B/Upload/MiniR1-PCB2-R1B-BOM.csv) and [CPL](hardware/PCB2/R1B/Upload/MiniR1-PCB2-R1B-CPL.csv) in the `Upload` folder for a new revision.
2. Confirm epoxy-filled, copper-capped vias with JLCPCB. The [via review](hardware/PCB2/R1B/Verification/Via-review.csv) identifies 109 drill locations that intersect solder-mask openings.
3. Select **Confirm Parts Placement**. Compare the final DFM drawing with the assembly guide before approval. All 126 ordered parts mount on top. Leave U2 unpopulated for separate installation.

See the [verification files and rebuild script](hardware/PCB2/R1B/Verification/) and [SHA-256 checksums](hardware/PCB2/R1B/SHA256SUMS.txt).

### Original R1 files and reference drawings

The [Mini R1 hardware folder](hardware/PCB2/) contains the original JLCPCB exports for the four-layer ELRS Mini R1 board.

| File | Contents |
|---|---|
| [Gerbers and drill files](hardware/PCB2/JLCPCB_Gerbers_R1.zip) | Copper, solder mask, top paste, silkscreen, board outline, plated and non-plated drills, and the KiCad job file |
| [Bill of materials](hardware/PCB2/JLCPCB_BOM.csv) | 46 BOM entries covering 126 components, with LCSC part numbers |
| [Pick and place](hardware/PCB2/JLCPCB_CPL.csv) | 126 top-side placements with positions in millimeters and rotations in degrees |
| [Seven-sheet schematic](hardware/PCB2/MiniR1-PCB2-Schematic.pdf) | Component locator, sensors, power, controller, external ports, radio and servo outputs |
| [KiCad schematic and pin list](hardware/PCB2/MiniR1-PCB2-KiCad.zip) | Extract the folder and open `MiniR1-PCB2.kicad_sch` in KiCad 10 |
| [Sensor and reset inspection drawing](hardware/PCB2/MiniR1-PCB2-Inspection.pdf) | U4 and U5 solder mask, pad spacing, via locations and R40 reset wiring |
| [Enclosure and print guide](hardware/PCB2/case/) | Original lid, CAD, printable models and [V2 base with tighter fit](hardware/PCB2/case/Fit2/) |

The schematic is an inspection copy reconstructed from the PCB2 manufacturing files. Its KiCad netlist matches all 431 distinct component pads in the Gerber data. Actual solder joints, via filling and electrical performance require separate verification. The drawing identifies areas to inspect, including the gap between U4 pads 8 and 9. The source of the smoke has not been confirmed.

**U2 requires separate assembly.** The Gerbers include the 14-pad U2 footprint on the underside. Both assembly CSVs omit U2. Fit the Ebyte E28-2G4M12S separately and connect its own 2.4 GHz antenna. See the [radio wiring](docs/engineering.md#recovered-wiring).

## Development

Both ExpressLRS trees use the same controller and embedded web page. Follow the [build instructions](docs/engineering.md#rebuilding) after changing either. The [test record](docs/fix10-tests.md) separates host checks, measurements on a Mini R1 and remaining commissioning work. The source is distributed under the [GPL](LICENSE) with the bundled components' own licenses.
