# What the F10 cluster can show

[Home](../README.en.md) · [简体中文](FEATURES.md) · [Repeat a lamp test](WORKSHOP.en.md)

The following observations apply to one Johnson Controls **9291408-01**. A lamp that responds to a manual command still needs a matching signal from the vehicle in BeamNG.drive to light up automatically.

**What did we actually see?** An early bench session confirmed that the cluster followed the game. Across 204 driving samples the ESP32 received speeds up to 64 km/h, RPM up to 6,631, gears 1, 2, D and R, hazards, high beams and the handbrake. Those are input readings. We did not measure needle error at every point. Coolant on the LCD, English menus, L/100 km and the lamp results below were observed on the bench. These observations span several builds. The controls described here are from Daily 2026-12-18.

## Gauges, gears and power

- **Speed and RPM** retain fractional inputs. Set separate limits, correction factors and smoothing (off, 20 or 40 ms). Choose a refresh interval of 40, 33, 25 or 20 ms, or 10 ms for diagnostics. RPM has a compatibility mode and two experimental encodings. More smoothing adds lag.
- **Oil and coolant** use separate channels. Set the oil gauge limit and offset. The 0x2C4 setting selects fuel consumption, coolant temperature or alternating frames for diagnosis. Outside temperature depends on the cluster sensor. Neither outside temperature nor the clock syncs from the game.
- **Fuel** uses the remaining fraction. Set the overall range and calibrate empty, half and full on each side. A vehicle change updates the values sent to the cluster, but the needle may lag. Choose the five-byte F20 format or the unverified six-byte 6WA option.
- **Gears** include P, R, N, D, S and M. Display D/S/M gear numbers when available, or hide the gear. The BMW output caps ninth at eight. The mod only sends numbers 1–9, so higher gears can show just D/S or a blank. Do not rely on the display for ninth or tenth.
- **Drive modes** include Traction, Comfort, Sport, Sport+, DSC OFF and Eco Pro. Follow the vehicle, choose a mode manually or hide it. The four Panorama presets are Comfort, Sport, Sport+ and Eco Pro.
- **Ignition** distinguishes power off, accessory, ready, running and coasting with the engine stopped. RPM returns to zero when the engine stops. Enable standby and wake-up checks separately from the backlight. Choose no startup test, a sweep, or a lamp check and sweep. Automatic checks wait for about four seconds of successful CAN transmission and skip an already moving or running car. The manual self-test refuses to start while moving.

**Static fuel check, 14 December 2026.** On one cluster in F20 mode, 12000 on both sides aligned empty after a power cycle and 1600 aligned full. Moving from full to half left the needle at full despite the new values being sent. After a power cycle, 4600 on both sides read half a needle width low. Only transmission of the final 4550 setting was confirmed. Treat these as observations on one unit.

## Lights and driver aids

- **Lighting** includes position lights, high beams, front and rear fog lights, both indicators, hazards and handbrake. Low beams can bring on the position lights and fade to night brightness. High beams keep both active. Set day and night levels independently.
- **ABS, ESC and TCS** intervention can appear in diagnostics. With valid extension flags the DSC lamp can flash for ESC or TCS intervention. DSC off and DSC faults are separate. A vehicle without a switch signal may leave the state unknown.
- **Openings and tires** cover the four doors, hood, trunk and a puncture flag per wheel. With valid extension data the front left door follows the game by default. Enable the other doors, hood and trunk in groups. Select a global puncture warning, experimental wheel-specific warnings or both. Exact LCD positions are unverified. There are no numerical tire pressures.
- **Auto Hold** can follow an available signal using CC 57 or 58, or simulate a hold after about two seconds stopped with the brake applied. Both green indicators responded to manual commands. The simulation changes only the display.
- **Cruise and shifting** show cruise status, target speed and a shift cue on the dashboard. Enable the experimental cruise lamp separately. A number on the dashboard does not guarantee an LCD readout. Set a fixed shift RPM or use 95% of a valid petrol or diesel redline with a fixed fallback. Assign a lamp if you want a physical cue. The firmware does not shift the car.
- **CCE4 alerts** are individually selectable experiments for engine, lubrication/oil temperature, charging, coolant, brakes/overheating, steering and DSC. Check for a known signal before enabling each. Ignition on with a stopped combustion engine can bring on the charge warning. The optional legacy oil and battery mappings may reflect hot oil or a stopped engine. Neither proves component failure.

## Using the controls

- **Preview** the interface [online](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/) or open `Panorama-preview.html` from the pack. The online version varies speed and RPM automatically. Try the four colors, toggle animation and pin or release any of the six inputs. Shows, lamp tests, device settings and CAN diagnostics need an ESP32.
- **Manual overrides** at `/bench` work individually or together for speed, RPM, oil temperature, fuel, gear and mode. They survive a page refresh. Individual overrides pause during a dropout, show or standby and may resume afterward. Use 全部跟随游戏 to release them or restart the device. The firmware suspends distance increments during shows, full manual control, a speed override, lamp tests and standby. Normal driving adds distance.
- **Trip peaks** capture the highest game speed, RPM and oil temperature. Clear them before a run. The dashboard flags stale readings and links back to the original CarCluster interface. Its targets cannot measure physical needle positions.
- **Lamp mapping** has 17 sources. The first nine are position lights, high beams, front and rear fog lights, left and right indicators, handbrake, DSC/traction control and driver door. The other eight are oil, battery, OutGauge ABS, mod ABS intervention, engine fault, Auto Hold, cruise and shift cue. Reassign or disable each. Both ABS sources and the shift cue start unassigned. Add up to 12 speed or RPM rules with steady light, adjustable blinking and separate release thresholds. [Set up a shift light](WORKSHOP.en.md)
- **[Bench shows](SHOW.en.md)** include three sweep patterns with adjustable duration and amplitude, simulated driving, up to ten seconds of gauge replay, stereo or mirrored music needles, a standalone Christmas tree, music-reactive lights and a built-in 36-second score. The three-point check pauses the needles at known targets. Save corrections yourself. Skip flashing shows if sensitive to flicker.
- **Manual checks** include a BC button click, long press or five clicks, adjustable pulse width, language and unit trials, startup preferences and a transmission message clear test. English and L/100 km worked while distance stayed in miles. Chinese code 11, distance units, BC menu actions and message clearing need confirmation. Muting the indicators hides both arrows. Neither A/B test kept the arrows without the sound. Airbag, seat belt and ACC messages have manual checks but no matching automatic game inputs here.
- **Experiments** include forcing the EfficientDynamics display, a ten-second probe or automatic coasting detection from throttle, brake, speed and RPM. Test the cruise lamp for eight seconds. Startup suppression tries to clear bench-related brake messages. Six optional keep-alive frames cover the gateway handshake, ICM, steering angle, wheel speed, battery and TPMS. Their effects remain unverified. They do not provide real sensor readings.

## Dropouts, diagnostics and maintenance

1. **Check inputs.** The extension requires a live OutGauge stream. CCE4 tracks vehicle sessions and rejects late packets from the previous car. Inspect powertrain, transmission, redline, ignition and individual opening, tire and fault availability. Loss of the extension for about a second falls back to basic inputs. After about two seconds without OutGauge, speed and RPM drop to zero and the backlight fades over roughly 2.5 seconds. CCE1–3 lack some individual states. [Protocol reference](CCE-protocol.md)
2. **Compare outputs.** Inspect game inputs, overrides, final targets, requested, queued and sent warnings, indicator requests and outputs, last CAN transmission, error counters and bus-off status. Fuel sender values and raw return bytes do not establish needle position. The page also shows firmware ID, active slot, response size, latency and free memory.
3. **Maintain the board.** The [Windows guide](START.en.md) covers USB flashing, backup, Wi-Fi setup and LAN access. Tools support a static address over serial, Wi-Fi updates, partition migration, same-board restore and rollback. The [profile tool](../tools/bench_profile.py) exports, validates, imports and reads back JSON including scales, driving options, lamp rules, fuel calibration, language and indicator mute. Keep backups private. The source retains upstream Forza and SimHub inputs. We have not verified this F10 setup with either.

## Lamp checks on 7 December 2026

Of 42 historical checks, **34 produced a visible response**. CC numbers identify BMW Check Control messages. Similar labels may have different outcomes, so match the actual test command.

- **Lamp only (11).** Position lights, high beam, front and rear fog lights, left and right indicators, handbrake, DSC, check engine, Auto Hold (57) and green parking indicator (58).
- **Lamp and LCD (10).** Brake stability/ABS, brake fluid, restraint system, driver airbag, DSC OFF, brake warning (24), DSC fault (35, intervention lamp lit), red parking indicator (48), steering (70) and parking brake fault (210).
- **LCD only (13).** Door open, oil pressure, charging, coolant, tire pressure, preheat, Auto Hold warning (53), distance warning (69), ACC off (85), seat belt (91), urgent tire pressure (139), ACC fault (176) and traction control (184).
- **No response (6).** Combined brake/ABS, standalone seat belt lamp, cruise warning, engine warning (30), brake pads (72) and start/stop icon.
- **Unrecorded (2).** Brief power-on lamps and cluster menu 02 System Test.

For example, the standalone seat belt lamp stayed dark, but CC 91 put a message on the LCD. Check both places before marking a test as unresponsive.

**Why are there more entries now?** The current catalog defines 52 records. Ten beyond the original 42 are unverified. They cover the hood, trunk, right front and both rear doors, right front and both rear wheels, global tire warning and cruise lamp. The left front wheel reuses CC 139, whose earlier LCD response did not establish wheel location. The cruise lamp differs from the unresponsive cruise warning. The selector hides known nonresponders. The two observation-only checks require a person at the cluster. Add notes, resume at the next unrecorded check or import and export JSON.

CC 35 lights the DSC intervention lamp while the LCD reports a fault. During driving the firmware flashes the DSC lamp separately for ESC/TCS intervention. CC 236 produced a lamp and LCD response. The exact yellow ABS symbol still needs identification.

[Firmware and lamp map](../firmware-extension/BenchFeatures.cpp) · [Test catalog](../firmware-extension/web/lamps.js) · [Mod signal sources](../beamng-mod/lua/vehicle/protocols/carcluster_9291408.lua)
