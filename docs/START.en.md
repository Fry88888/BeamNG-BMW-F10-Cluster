# Set up a BMW F10 cluster on Windows

[Home](../README.en.md) · [简体中文](START.zh.md) · [Wiring](WIRING.en.md) · [Daily 2026-12-18](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/tag/daily-2026-12-18)

If your board already runs compatible firmware, [skip to the mod](#mod). No hardware yet? The [browser demo](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/) runs on simulated data and cannot control a cluster.

## 1. Flash the ESP32

Read the [bench wiring guide](WIRING.en.md) first. These steps assume a **4 MB ESP32, an 8 MHz MCP2515 and a 9291408-01 cluster** on a standalone bench. Use a dedicated blank board or a matching board with a known compatible partition layout.

Download [BMW-F10-Daily-20261218.zip](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip). Extract the whole archive to a writable folder. Look for `1-Flash.cmd`, `2-Install-Mod.cmd` and `README.txt`. GitHub’s automatic source archives do not include the installers. The player pack requires no Git, Arduino IDE or Python.

<details>
<summary>Verify the download before flashing</summary>

Open PowerShell in your downloads folder and run this command.

~~~powershell
Get-FileHash .\BMW-F10-Daily-20261218.zip -Algorithm SHA256
~~~

Compare the result with the matching filename in [SHA256SUMS.txt](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/SHA256SUMS.txt). Ignore letter case. If the values differ, download the file again before continuing.

</details>

> **Flashing replaces the partition table and firmware.** Stop if you cannot identify the port or the tool reports an unknown layout. Do not force an erase. Keep the full backup and matching checksum in `backup` private. Restore it only to the original board. Never share configuration exports or OTA passwords.

1. Disconnect both the cluster's 12 V supply and USB. Temporarily disconnect **D2 from INT**. Plug in only the ESP32 USB cable and close serial monitors.
2. Find the new COM port in Windows Device Manager. Run `1-Flash.cmd`. Enter the port, check the target and type `FLASH` in uppercase. The tool checks the files and board, then backs up the board before writing. Leave USB connected throughout.
3. Wait for **刷写完成** (flash complete). Disconnect USB, restore the D2–INT connection with power off and verify wiring and polarity before reconnecting USB and powering the cluster. Save any error text and backups if flashing stops.

## 2. Join Wi-Fi and move the needles

On first setup, join the `CarCluster` hotspot. Section 三 of the bundled `README.txt` lists the default password after 密码. Open `http://192.168.4.1/` and choose a **2.4 GHz** network. A configured board may already have joined your router.

Return your computer or phone to the same trusted LAN. Open the [device dashboard](http://carcluster.local/bench). If that name fails, find the ESP32 in your router's client list and open `http://<device-IP>/bench` with the address substituted. The firmware contains a shared example key. Keep the device off the public internet.

Note the **cluster IP** at the top. Select 全部手动 (manual), set speed to **60 km/h** and RPM to **2000**. Check that both needles respond, then select 全部跟随游戏 (return all channels to game control). Leave the game closed for this check.

<a id="mod"></a>

## 3. Install one mod

Exit BeamNG.drive completely. Use the launcher to locate the **active user folder**. Move any older CarCluster mods out of its `mods` directory and keep a backup.

**With the player pack**, run `2-Install-Mod.cmd` and paste the full path to that existing `mods` directory. This installs CCE4. The installer stops if the destination file already exists.

**For a manual install or update**, pick one ZIP below. The names differ by source. Copy it into the game's `mods` folder without extracting it. Do not copy the outer player pack.

| Version | Inside the player pack | Standalone download |
| --- | --- | --- |
| CCE4 for redline, detailed faults and per-signal availability | `mods/carcluster_9291408.zip` | [carcluster_9291408-cce4.zip](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408-cce4.zip) |
| CCE3 for firmware that only supports the older extension | `optional/carcluster_9291408.zip` | [carcluster_9291408.zip](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408.zip) |

## 4. Point BeamNG.drive at the cluster

1. Launch the game and enable only your chosen version in the mod manager.
2. Under **Options → Other → Protocols**, enable **OutGauge UDP** and **other protocols**. Use the IP you noted in step 2 and port **1102**. Enter only the IP. Leave out the URL prefix and path, and do not use the setup hotspot address.
3. Load a vehicle. Rev the engine at rest, then drive slowly to check the speedometer. Open a door and look at 诊断与测试 → 车辆信号 (Diagnostics → Vehicle signals). Available signals vary by vehicle. You can close the dashboard while driving.

## If something stops working

- **No serial port.** Try a USB data cable and check the board's serial driver in Device Manager. The reference board uses a CH340.
- **Dashboard moves but the cluster stays still.** Look at the CAN error counters under 仪表通信. Disconnect power before checking [power, wake, ground, H/L, crystal and termination](WIRING.en.md).
- **Manual control works, but game input does not.** Select 全部跟随游戏. Check the UDP destination and port, then make sure your router allows devices on the LAN to communicate.
- **Speed works but doors or drive modes do not.** Check the mod and other protocols. Try a second vehicle. Unknown means the board has insufficient data. [Read a signal example](WORKSHOP.en.md).

Next, [check the gauges or configure a shift light](WORKSHOP.en.md), or [use the needles to play along with music](SHOW.en.md). When moving settings between boards, export the destination settings first. See section 五 of the bundled instructions.
