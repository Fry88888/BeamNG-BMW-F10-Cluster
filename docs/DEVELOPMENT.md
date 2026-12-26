# 从源码构建 · Build from source

[中文首页](../README.md) · [English](../README.en.md)

在 Windows PowerShell 中从仓库根目录执行。安装 Git、tar 和 Python 3。把 Arduino CLI 1.2.0 的 arduino-cli.exe 放在 `.toolchain/ide/` 下。脚本使用项目内的板包目录，不会自动使用系统 IDE 的板包。

Run from the repository root in Windows PowerShell with Git, tar and Python 3 available. Place Arduino CLI 1.2.0 under `.toolchain/ide/`. The scripts use project-local packages. Start with an empty CarCluster directory or an existing Git clone containing the pinned revision.

~~~powershell
if (!(Test-Path .\CarCluster)) {
    git clone https://github.com/r00li/CarCluster.git CarCluster
}
$revision = (Get-Content CarCluster.commit -Raw).Trim()
git -C CarCluster cat-file -e "$revision^{commit}"
if ($LASTEXITCODE -ne 0) { throw "Missing upstream revision $revision" }
. .\Arduino-Local.ps1
& $arduinoCli.FullName core update-index
& $arduinoCli.FullName core install esp32:esp32@3.3.4
.\Build-Firmware.ps1 -Variant Daily
~~~

Daily 输出在 `firmware-daily/`。脚本使用 git archive 导出固定提交，再通过 prepare.py 嵌入网页与扩展。不要在已生成的目录重复应用补丁。

The Daily output goes to `firmware-daily/`. The script exports the pinned Git revision and embeds the web assets and extensions. The generated sketch in the player pack is a build snapshot. Edit the maintenance sources here instead.

## 仅打包模组 · Package mods without installing

~~~powershell
.\Install-BeamNG-Mod.ps1 -PackageOnly
.\Install-BeamNG-Mod.ps1 -PackageOnly -Protocol CCE4
~~~

输出在 `beamng-mod/`。这次整理仅做文件核对，未从干净环境复编。 These instructions have not been verified with a clean build for this release.

## 源码地图 · Where to make changes

| 位置 / Location | 用途 / Purpose |
| --- | --- |
| [prepare.py](../firmware-extension/prepare.py) | 把维护源应用到导出的上游副本。Applies patches to the exported upstream tree. |
| [web/](../firmware-extension/web) | 控制台的 HTML、样式和脚本。The build embeds these assets into the sketch. |
| [Lua sender](../beamng-mod/lua/vehicle/protocols/carcluster_9291408.lua) | 采集游戏信号，打包扩展数据。Reads vehicle signals and creates CCE packets. |
| [BenchProtocol.h](../firmware-extension/BenchProtocol.h) | 接收端字段定义。Keep byte offsets aligned with the [protocol table](CCE-protocol.md) and sender. |
| [tools/](../tools) | 测试、配置与诊断工具。Some checks require local fixtures or hardware. |

## 编译失败时 · Troubleshooting

- **找不到 CLI / Missing CLI** — 确认 `.toolchain/ide/` 内有 arduino-cli.exe。Run the dot-source command again in each new PowerShell session.
- **上游提交不存在 / Missing upstream revision** — 脚本需要完整 Git 对象，下载的源码 ZIP 没有 Git 历史。Use a full upstream clone and check the pinned revision. The build reads it with git archive, so switching your working branch is unnecessary.
- **分区表缺失 / Missing partition CSV** — 在加载 Arduino-Local.ps1 的同一窗口运行 `& $arduinoCli.FullName core list`。Confirm ESP32 core 3.3.4 is installed in the project-local data directory.
- **镜像大小 / Image size** — 超过槽位 80% 会触发提醒。An image larger than the app partition cannot be used. Check the size against the selected partition table before considering an update.

## 验证边界 · Verification scope

构建成功后，在 firmware-daily 目录对照 SHA256SUMS.txt 核对本次生成的镜像。不同路径、工具链和构建时间可能改变二进制结果。发布附件的哈希只适用于原始下载文件。

The release hashes identify the published downloads. A local rebuild can differ. The full bench_tests.py suite reads private historical files such as logs/BMW-9291408-01-lamp-tests.json, which are excluded from this repository. The [lamp table](FEATURES.md) summarizes observations and is not a machine-readable fixture.
