# BMW F10 × BeamNG.drive

[简体中文](README.md) · English · [Windows setup](docs/START.en.md) · [Wiring](docs/WIRING.en.md)

Drive a BMW F10 instrument cluster from BeamNG.drive. An ESP32 on your desk receives telemetry over Wi-Fi and sends it to the cluster over CAN. Shift up in the game and watch the tach needle drop while the speedometer keeps climbing.

<a href="https://fry88888.github.io/BeamNG-BMW-F10-Cluster/"><img src="docs/assets/demo-en.svg" width="225" alt="Try the dashboard online"></a> <a href="https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip"><img src="docs/assets/en.svg" width="225" alt="Download the Windows player pack"></a>

[![Panorama dashboard in Comfort mode](docs/assets/comfort.png)](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/)

*Dashboard screenshot with simulated inputs.* [Try it in your browser](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/). Select **Sport+**, then drag the speed slider. Speed stays where you set it while RPM keeps changing. Click **手动** beside speed to release it. The online demo simulates the six controls and themes only. Bench shows and device settings require an ESP32.

## Check the part number first

The reference bench pairs a **Johnson Controls 9291408-01** cluster (260 km/h, 8,000 rpm) with a **4 MB ESP32** and an **8 MHz MCP2515**. Check the rear label and the crystal on your CAN board. Other F10 variants may differ in pinout, lamps or LCD messages. [Wiring and power requirements](docs/WIRING.en.md)

> Use a standalone bench only. Never connect it to a road vehicle. The firmware includes a shared example key. Keep the dashboard on a trusted LAN.

## What to download

- **First installation** — Get the [Windows player pack](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip). Extract it and follow the [setup guide](docs/START.en.md). Flashing replaces the partition table and firmware. Both mods are included. The installer selects CCE4.
- **Mod update** — With compatible firmware already installed, exit the game and remove the old mod. Copy **one** archive into your active user folder’s `mods` directory without extracting it. Choose [CCE4](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408-cce4.zip) for redline and detailed fault signals or [CCE3](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408.zip) for the basic extension.

[Daily 2026-12-18 release and checksums](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/tag/daily-2026-12-18) · [Build from source](docs/DEVELOPMENT.md)

## What follows the car?

Daily reads the basic gauges from OutGauge. Extra signals depend on the mod and the vehicle.

- **Dials and LCD** — Speed, RPM, fuel and oil temperature, plus coolant on the LCD. Show P/R/N/D/S/M with gear numbers when available, or hide the gear. Modes include Traction, Comfort, Sport, Sport+, DSC OFF and Eco Pro.
- **Ignition and lights** — Distinguish ignition on, running, coasting with the engine off and power off. Enable standby, a wake-up check and fading day/night backlighting. Track position lights, low/high beams, fog lights, indicators, hazards and handbrake. On signal loss, speed and RPM drop to zero and the backlight fades.
- **Driver aids** — See ABS, ESC and TCS intervention, DSC off, cruise status and set speed. Set a shift cue at a fixed RPM or 95% of a petrol or diesel engine’s redline. Assign a lamp for a physical cue. Auto Hold can follow the car or simulate a hold at a stop with the brake applied.
- **Vehicle status** — Check four doors, hood, trunk and punctures at each wheel. CCE4 reports powertrain, transmission and redline. Enable seven experimental alerts individually for engine, lubrication/oil temperature, charging, coolant, brakes/overheating, steering and DSC. Missing fault signals are marked unknown.

## What can I do on the ESP32 dashboard?

Open `/bench` on the ESP32 and choose **仪表演示 → 模拟驾驶** to see startup, shifts, braking and shutdown without launching the game.

- **[Mix manual and live inputs](docs/WORKSHOP.en.md)** — Pin speed, RPM, oil temperature, fuel, gear or mode individually, take over all six or release them together. Panorama has four color schemes, optional animation and resettable speed, RPM and oil temperature peaks.
- **Calibrate and assign lamps** — Tune scales, corrections, smoothing, refresh rate and RPM encoding. Calibrate empty, half and full on each fuel sender. Remap 17 signal sources and add up to 12 speed or RPM rules for steady or flashing lights.
- **[Bench shows](docs/SHOW.en.md)** — Run a lamp check, classic/synchronized/staggered sweep, three-point check, 14-second drive or up to 10 seconds of replay. Drive the needles from local audio in stereo or mirror mode. Try the classic Christmas tree, music-reactive lights or built-in choreography.
- **Manual checks** — Toggle lamps and import or export test results. Airbag, seat belt and ACC messages are manual tests only. Try BC button presses, language and units, left-indicator A/B and cruise lamp tests, or clearing a transmission message. Muting indicators hides the arrows too. Experiments include the EfficientDynamics coasting display, startup warning suppression and six keep-alive frames.
- **Diagnostics and maintenance** — Compare live inputs, overrides and output targets. Inspect CAN errors and fuel replies. Set up Wi-Fi, save and transfer settings, back up and restore over USB, update over Wi-Fi or roll back.

**[Bench results and limits](docs/FEATURES.en.md)** — One 9291408-01 responded to game input, displayed coolant temperature and underwent static fuel checks. In one test the needle stayed at full when the input dropped to half. Of 42 historical lamp checks, 34 produced a lamp or LCD response, six produced none and two went unrecorded. Door and wheel graphics, the cruise lamp, Chinese LCD text and new fault mappings still need physical checks. No numerical tire pressures, game clock or outside temperature sync.

Built on [r00li/CarCluster](https://github.com/r00li/CarCluster). Thanks to r00li for the cluster drivers. [GPLv3](LICENSE) · [Third-party licenses and credits](THIRD_PARTY_NOTICES.md)
