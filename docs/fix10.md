# Mini R1 Fix 10 · Servo Test

This bench tool lets you move mapped control surfaces from the USB dashboard while a 5 V BEC powers the servo rail. Both motors on a twin are excluded. The Wi-Fi page and demo cannot run a physical test. There is no throttle enable in the test.

## Prepare the bench

1. Use USB alone for firmware installation, mapping and configuration. Keep the antenna attached. Run **MiniR1-USB.exe** or open **MiniR1-USB.html** in Chrome or Edge on a PC. Use **Connect USB**. Check that the footer reports Fix 10. Close other serial monitors.
2. Review the **running map** in **PCB & preflight**. Confirm all motor headers and every surface against the actual plugs. Apply changes in **Servos**, save, then restart with external power disconnected. The on-board map is authoritative. Do not test with a draft, a pending save, HIL active or standalone output permission enabled.
3. Unplug power before rewiring. Remove the propeller, disconnect the motor wires from the ESC and insulate the ends individually. Secure the airframe, keep fingers clear and unload the linkages for the first direction check. Use a single regulated **5.0 V** BEC with enough current for the board and all servo peaks. Check its voltage and polarity before connecting it. Do not use a 6 V or high-voltage servo setting.
4. Use a two-wire power lead or a breakout for the BEC. Connect positive to **J3 pin 2** and ground to **J3 pin 3**. Leave **pin 1** open and insulate the disconnected ESC signal conductor. The ESC may power the BEC throughout this test. For a different motor header, use its pins 2 and 3 instead. The positive and ground rails are common to J1–J8 and J14. Do not add another supply to that rail. Confirm the servo lead polarity for each device.
5. The design routes the two supplies through separate Schottky diodes D3 and D4 to the logic input. This is not galvanic isolation. Confirm the build and diode orientation before relying on this path. Backfeed, servo surge current and voltage sag under load have not been measured on the assembled board. If in doubt, verify the USB power path with a breakout before attaching a PC.
6. With the outputs locked, connect USB for data and power the BEC. Remain at the bench with a way to remove servo power immediately. Avoid any firmware update, save or reset with actuators powered. If the board resets, the lock is not confirmed, a servo buzzes or binds, or the USB link drops, remove BEC power and investigate before resuming.

## Run the test

The screen below shows the packaged console with simulated USB readings. The pulse values show commands, not measured servo position.

![Servo test on simulated USB](Fix10-Servo-Test.png)

### Individual surfaces

- Switch off the transmitter. Start the board level and still. Wait for 500 IMU samples. Choose **Servo Test → USB sliders**. If Wi-Fi setup has already started, remove servo power, press SW2, reconnect and begin during the 60-second startup window. Starting the test keeps automatic Wi-Fi off for the rest of that boot.
- Read the motor header list. Check the safety box only after verifying the bench, then select **Enable servo test**. All mapped surfaces receive their configured center. Starting can move a servo immediately. No motor pulses are sent.
- Begin at **25%**. Test each slider in both directions. **Min** and **Max** use the selected fraction of the configured travel on each side of the trimmed center. After checking clearances, stop the test before selecting 50% or 100%. At 100% you can test the configured endpoints. Direct commands act on physical outputs independently of stick reversal and aileron differential.
- **Center** returns one output to its trimmed center. **Center all** cancels the sweep and returns all assigned surfaces to center. **Sweep** cycles one surface at a time with a 4, 8 or 12 second period. A cycle runs from center to positive travel, through center to negative travel, then back. End sweep or move a slider to cancel it. The blue marker tracks the command reported by the board.
- All surface changes after initial centering are limited to four microseconds per control tick. A slider can move ahead of the pulse indication.

### Live ELRS

Stop any slider test first. Connect a matched transmitter with centered sticks, Manual selected, CH5 low and the throttle at its configured idle endpoint. Select **Live ELRS**. Confirm the same physical precautions and enable the test. Keep the switches and throttle in these positions. Do not arm.

After a one-second check the normal Manual surface mixer follows roll, pitch, yaw and an assigned flap input. This includes endpoint scaling, trims, pilot reversals, differential and elevon or V-tail mixing. This mode uses the full configured travel. Verify it with sliders before using the transmitter. Changing the mode, raising CH5, moving throttle above idle or losing valid RC data stops the test. Switching on a transmitter while a slider test is active also ends that test.

## Stop and restart

**Stop** or **Esc** disables the shared output buffer. It does not turn off the BEC. A powered digital servo may continue holding a position after loss of pulses. For mechanical work disconnect all power. Leaving the tab, hiding the page or losing focus requests a stop. If USB commands stop arriving, the board expires the session in 400 ms from its last accepted heartbeat, subject to task scheduling. A session expires after two minutes even with a healthy link. No test resumes automatically.

Once a test starts the board disconnects the motor pins from the PWM peripheral, drives them low and checks the pin levels before enabling the buffer. It keeps both motor outputs disabled after stopping and blocks the normal PWM, configuration and HIL commands until reset. You may start another servo test after fresh confirmation. Disconnect BEC power before restarting. The test latch is volatile and clears on reboot. A test does not save any PWM permission.

## Implementation and verification

The USB commands carry a board-issued session number, an echoed telemetry timestamp and bounded surface fractions. The controller rejects a stale timestamp, repeated heartbeat, nonzero motor or inactive role, out-of-range travel or invalid command. Live mode takes surface values from the radio. A browser heartbeat can never supply a motor demand. A separate watchdog supervises the output gate.

[Bench results](fix10-tests.md) · [Connector and signal reference](engineering.md) · [Other console features](fix9.md)
