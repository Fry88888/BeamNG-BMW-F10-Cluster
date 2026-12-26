# Windows bench setup · Daily 2026-12-18

[Home](../README.en.md) · [中文](START.zh.md) · [Downloads](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/tag/daily-2026-12-18)

## Before you begin

Use a dedicated 4 MB ESP32 board, the 8 MHz MCP2515 variant and a compatible 9291408-01 bench. Check the [wiring reference](../hardware-wiring.md) against your actual parts. Stop if the connector orientation or voltage levels are uncertain. No Arduino IDE or Git is required for the player pack.

**Check the download.** Download SHA256SUMS.txt beside the ZIP. Open PowerShell in the download directory and run the following command. The result must match the line for that filename, ignoring letter case. If it differs, download again before running any installer.

~~~powershell
Get-FileHash .\BMW-F10-Daily-20261218.zip -Algorithm SHA256
~~~

## Install on Windows

1. Download `BMW-F10-Daily-20261218.zip` from **Releases** and extract the entire package into a writable folder. Open `Panorama-preview.html` for a simulated preview. Review the [wiring notes in Chinese](../hardware-wiring.md) and verify your board before connecting power.
2. **Flashing replaces the partition table and firmware.** Use a dedicated board. With power disconnected, temporarily disconnect D2 from INT as described in the package. Connect USB only, close serial monitors and run `1-Flash.cmd`. Check the COM port before typing `FLASH`. Keep the backup. Stop on an unknown partition or error. After success disconnect power, restore the connection and verify the wiring before powering the bench.
3. For first setup, connect to the CarCluster access point using the default credentials in section three of `README.txt`. Open `http://192.168.4.1/` to select a 2.4 GHz network. Join the same trusted LAN and open the [dashboard](http://carcluster.local/bench). If name resolution fails, use the device IP followed by `/bench`. Try manual mode (全部手动), then restore game control (全部跟随游戏).
4. Exit BeamNG.drive. Open the active user folder from the launcher. Run `2-Install-Mod.cmd` and select its `mods` directory, or copy the inner ZIP from the package's `mods` folder there without unpacking it.
5. Enable the mod. Under **Options → Other → Protocols**, enable OutGauge UDP and other protocols. Enter the cluster IP without a URL prefix and use port **1102**. Load a vehicle and check the tachometer.

## Choose one protocol

CCE4 in `mods/` is the package default and adds more fault, redline and reload information. For the basic extension, remove CCE4 and use CCE3 from `optional/`. Never enable both.

If only manual mode works, check game control, the destination IP, UDP port and network isolation. For missing lights or door signals, try another vehicle. Available signals vary by model.

## Check one link at a time

| Symptom | First check | Next check |
| --- | --- | --- |
| No COM port | Use a USB data cable and check Device Manager | Identify the port that appears when the dedicated board connects. Close serial tools |
| Flash fails or partition is unknown | Stop and save the error message | Keep the backup and matching SHA-256 file. Do not force an erase |
| Dashboard will not load | Use the device IP followed by /bench | Check that the computer can reach the board on the same LAN |
| Dashboard updates but the needles do not | Check manual mode and CAN error counters | Disconnect power before reviewing the wiring, oscillator and termination |
| Basic readings only | Keep OutGauge enabled | Check the mod manager, the other protocols setting and that only one CCE version is loaded |
| Lamp works manually but not in game | Inspect the vehicle signals in diagnostics | Try another vehicle. Missing data means unknown, not necessarily off |

## First drive and recovery

1. In manual mode set 60 km/h and 2,000 rpm, then compare both needles. This isolates the display from the game.
2. Switch all channels back to game control. With a vehicle loaded, rev the engine while stationary, then move slowly. Test a turn signal and high beams separately.
3. Check ignition and drive mode last. If a single signal is absent, compare another vehicle before changing the hardware.

Keep the full-flash backup and matching checksum private. A restore overwrites the board. Only use the backup from that exact board. To transfer settings between boards, use the profile tool instead of a flash image. Export the destination settings first.

Try the [illustrated bench exercises](WORKSHOP.en.md) to check the three needle positions or make a lamp flash at 6000 rpm.

### Source and package differences

The packaged mod in mods is CCE4. The standalone build script defaults to CCE3. CCE4 uses 40-byte packets and CCE3 uses 20-byte packets. Both share the same UDP target with OutGauge. The [build guide](DEVELOPMENT.md) gives the explicit commands for each version.
