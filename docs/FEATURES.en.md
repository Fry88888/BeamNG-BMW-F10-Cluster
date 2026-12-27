# What the F10 cluster can show

[Home](../README.en.md) · [简体中文](FEATURES.md) · [Repeat a lamp test](WORKSHOP.en.md)

The following observations apply to one Johnson Controls **9291408-01**. A lamp that responds to a manual command still needs a matching signal from the vehicle in BeamNG.drive to light up automatically.

## Gauges and gears

- OutGauge supplies speed and RPM. Adjust the two scales separately. More smoothing softens needle movement but also adds lag.
- Fuel follows the remaining fraction. You can adjust the empty, half and full values on each side independently. The small temperature gauge shows **oil**. The LCD can separately show coolant temperature.
- The cluster supports P, R, N, D, S and manual gears. D9, S9, M9 and M10 display as 8 on this output. The gear in the game is unaffected.
- The drive mode can come from the game or the dashboard. Select Comfort, Sport, Sport+ or Eco Pro to change the Panorama theme. Outside temperature and the clock are not synchronized from the game.

## Vehicle signals

CCE4 can distinguish unavailable signals from known states for individual doors and tires. A general door message may appear even when the vehicle reports a particular door. A puncture flag does not provide a numerical tire pressure.

In the experimental fault settings, a charging warning with ignition on and a combustion engine stopped can be expected. It does not prove battery failure. A shared oil warning can also represent high oil temperature. Use the diagnostics view to check which inputs the vehicle actually supplies.

Muting the physical indicators also hides both arrows. The optional simulated Auto Hold changes the display only. The shift reminder does not change gears.

## Lamp checks on 7 December 2026

Of 42 manual checks, **34 produced a visible response**. CC numbers identify BMW Check Control messages. Similar labels may have different outcomes, so match the actual test command.

- **Lamp only (11).** Position lights, high beam, front and rear fog lights, left and right indicators, handbrake, DSC, check engine, Auto Hold (57) and green parking indicator (58).
- **Lamp and LCD (10).** Brake stability/ABS, brake fluid, restraint system, driver airbag, DSC OFF, brake warning (24), DSC intervention (35), red parking indicator (48), steering (70) and parking brake fault (210).
- **LCD only (13).** Door open, oil pressure, charging, coolant, tire pressure, preheat, Auto Hold warning (53), distance warning (69), ACC off (85), seat belt (91), urgent tire pressure (139), ACC fault (176) and traction control (184).
- **No response (6).** Combined brake/ABS, standalone seat belt lamp, cruise warning, engine warning (30), brake pads (72) and start/stop icon.
- **Unrecorded (2).** Brief power-on lamps and cluster menu 02 System Test.

For example, the standalone seat belt lamp stayed dark, but CC 91 put a message on the LCD. Check both places before marking a test as unresponsive.
