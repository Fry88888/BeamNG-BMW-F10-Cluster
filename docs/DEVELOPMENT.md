# Build from source · 从源码构建

[中文首页](../README.md) · [English](../README.en.md) · [CCE protocol](CCE-protocol.md) · [Show API](SHOW-API.md)

只想把仪表接到游戏？用 [Windows 完整包](START.zh.md)。下面的步骤供修改源码时使用，都从仓库根目录的 PowerShell 执行。

For prebuilt firmware, use the [Windows guide](START.en.md). Run the commands below from the repository root in PowerShell. None of these commands flash a board.

## 只改模组 / Package the mod

只需 Python 3 和 PowerShell。两条命令独立运行，按需选一条。加上 `-PackageOnly` 不会向游戏目录安装文件。

With Python 3 and PowerShell available, choose one command. Both leave the game directory untouched.

~~~powershell
# CCE4 → beamng-mod/carcluster_9291408-cce4.zip
.\Install-BeamNG-Mod.ps1 -PackageOnly -Protocol CCE4

# CCE3 → beamng-mod/carcluster_9291408.zip
.\Install-BeamNG-Mod.ps1 -PackageOnly
~~~

源码脚本默认 CCE3。玩家包里的安装器默认 CCE4。请按[来源与文件名](START.zh.md#mod)核对，游戏中只保留一份。
The script defaults to CCE3. The Windows pack installs CCE4. Check [the filename mapping](START.en.md#mod) before switching.

## 编译 Daily / Build Daily firmware

安装 Git、tar 和 Python 3。将 Arduino CLI 1.2.0 的 `arduino-cli.exe` 放在 `.toolchain/ide/` 下。板包和缓存保存在项目内，系统 Arduino IDE 的板包不会自动被复用。

Install Git, tar and Python 3. Place Arduino CLI 1.2.0 under `.toolchain/ide/`. The PowerShell setup uses project-local packages and caches. Use the same shell for the entire block.

~~~powershell
New-Item -ItemType Directory -Force -Path .toolchain/data,.toolchain/downloads,.toolchain/sketchbook | Out-Null
if (!(Test-Path .\CarCluster)) {
    git clone https://github.com/r00li/CarCluster.git CarCluster
}
$revision = (Get-Content CarCluster.commit -Raw).Trim()
git -C CarCluster cat-file -e "$revision^{commit}"
if ($LASTEXITCODE -ne 0) { throw "Missing upstream revision $revision" }
. .\Arduino-Local.ps1
& $arduinoCli.FullName core update-index
if ($LASTEXITCODE) { throw "Board index failed" }
& $arduinoCli.FullName core install esp32:esp32@3.3.4
if ($LASTEXITCODE) { throw "ESP32 core install failed" }
.\Build-Firmware.ps1 -Variant Daily
~~~

检查 `firmware-daily/` 里的镜像和 `SHA256SUMS.txt`。构建目标为 ESP32 4 MB、min_spiffs、DIO、40 MHz。脚本按 [CarCluster.commit](../CarCluster.commit) 导出固定的上游源码，再运行 [prepare.py](../firmware-extension/prepare.py)。请编辑仓库中的维护源，下一次构建会重新生成 Arduino 草图。

Look for images and a checksum list under `firmware-daily/`. Daily targets a 4 MB ESP32 with min_spiffs, DIO and 40 MHz flash. The build exports the pinned Git revision and generates a fresh sketch. Edit the maintained source here, not the generated sketch in the player pack.

## 改动入口 / Source map

- **网页 / Dashboard** — [web/](../firmware-extension/web) 的资源在构建时嵌入固件。Rebuild the firmware to embed changes to dashboard scripts or styles.
- **游戏信号 / Telemetry** — [Lua sender](../beamng-mod/lua/vehicle/protocols/carcluster_9291408.lua) → [packet layout](CCE-protocol.md) → [ESP32 decoder](../firmware-extension/BenchProtocol.h). 改字段时同步更新两端与[测试向量](../tools/cce_vectors.py)。Keep both ends and the test vectors in sync.
- **仪表 / Bench** — [BenchFeatures.cpp](../firmware-extension/BenchFeatures.cpp) 处理混合联动、触发规则和演示。See the [show API and tests](SHOW-API.md) for timing and audio work.

## 编译失败时 · Troubleshooting

- **找不到 CLI / Missing CLI** — 确认 `.toolchain/ide/` 内有 arduino-cli.exe。Run the dot-source command again in each new PowerShell session.
- **上游提交不存在 / Missing upstream revision** — 脚本需要完整 Git 对象，下载的源码 ZIP 没有 Git 历史。Use a full upstream clone and check the pinned revision. The build reads it with git archive, so switching your working branch is unnecessary.
- **分区表缺失 / Missing partition CSV** — 在加载 Arduino-Local.ps1 的同一窗口运行 `& $arduinoCli.FullName core list`。Confirm ESP32 core 3.3.4 is installed in the project-local data directory.
- **镜像大小 / Image size** — 超过槽位 80% 会触发提醒。An image larger than the app partition cannot be used. Check the size against the selected partition table before considering an update.

## 验证边界 · Verification scope

完整测试还依赖未随仓库发布的历史灯测 JSON。上述构建步骤未在干净环境复编验证。构建成功后，在 firmware-daily 目录对照 SHA256SUMS.txt 核对本次生成的镜像。不同路径、工具链和构建时间可能改变二进制结果。发布附件的哈希只适用于原始下载文件。

The build steps have not been verified in a clean environment. The release hashes identify the published downloads. A local rebuild can differ. The full bench_tests.py suite also requires historical lamp-test JSON that is not distributed with the source. The [lamp table](FEATURES.md) summarizes observations and is not a machine-readable fixture.
