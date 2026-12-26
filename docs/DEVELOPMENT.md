# 从源码构建 · Build from source

[中文首页](../README.md) · [English](../README.en.md)

在 Windows PowerShell 中从仓库根目录执行。安装 Git、tar 和 Python 3。把 Arduino CLI 1.2.0 的 arduino-cli.exe 放在 `.toolchain/ide/` 下。脚本使用项目内的板包目录，不会自动使用系统 IDE 的板包。

Run from the repository root in Windows PowerShell with Git, tar and Python 3 available. Place Arduino CLI 1.2.0 under `.toolchain/ide/`. The scripts use project-local packages. Start with an empty CarCluster directory or an existing Git clone containing the pinned revision.

~~~powershell
git clone https://github.com/r00li/CarCluster.git CarCluster
git -C CarCluster checkout --detach (Get-Content CarCluster.commit -Raw).Trim()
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
