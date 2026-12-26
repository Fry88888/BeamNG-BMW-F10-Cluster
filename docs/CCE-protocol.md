# CarCluster 扩展遥测协议（CCE1 / CCE2 / CCE3 / CCE4）

本文件是 `beamng-mod/lua/vehicle/protocols/carcluster_9291408.lua` 与
`firmware-extension/BenchProtocol.h` 的共同依据。两侧的字段偏移由编译期
`static_assert` 和 `tools/bench_tests.py` 双重校验，改协议必须同时改三处。

## 1. 传输方式

| 项 | 值 |
|---|---|
| 承载 | UDP，与 BeamNG 官方 OutGauge 同一个 IP 与端口（本机 `:1102`） |
| 发送方 | BeamNG 用户协议模组 `carcluster_9291408.lua`，默认 30 Hz |
| 接收方 | ESP32 `AsyncUDP` 单入口 `benchReceiveOutGauge()` |
| 分流依据 | 前 4 字节 magic + **精确长度**；长度不匹配一律丢弃 |
| 字节序 | 小端（ESP32 与 BeamNG 均为小端，协议显式规定，不依赖编译器） |
| 对齐 | 结构内无填充（`#pragma pack(1)` 校验），多字节字段均落在偶地址 |

接收端支持 CCE1（12 B）、CCE2（14 B）、CCE3（20 B）、CCE4（40 B）。默认包为 CCE3，适配旧固件。通过打包参数显式选用单个自包含版本，二者均与独立的 OutGauge 配合。未实现伴随包或自动协商，避免扩展信息与不同车辆的 CCE3 拼接。旧固件遇到 CCE4 会丢弃它，保留 OutGauge。

~~~powershell
.\Install-BeamNG-Mod.ps1 -PackageOnly
.\Install-BeamNG-Mod.ps1 -PackageOnly -Protocol CCE4
~~~

第二条命令在项目内额外生成 `beamng-mod/carcluster_9291408-cce4.zip`。要安装某一版，完全退出游戏后去掉该命令的 `-PackageOnly`，两者在游戏中使用同一目标文件名，不能手工并存。回退运行默认安装。

## 2. 包结构

### CCE1（12 字节，历史版本）

| 偏移 | 类型 | 字段 | 说明 |
|---|---|---|---|
| 0 | char[4] | magic | `"CCE1"` |
| 4 | u16 | flags | 见 §3 |
| 6 | u8 | openings | 仅低 4 位（四门） |
| 7 | u8 | gear | ASCII `P/R/N/D/S/M`，0 = 未知 |
| 8 | u16 | cruiseKmh | 0–300 |
| 10 | u8 | gearNumber | 0–9 |
| 11 | u8 | reserved | 必须为 0，否则整包丢弃 |

### CCE2（14 字节，历史版本）

| 偏移 | 类型 | 字段 |
|---|---|---|
| 0 | char[4] | magic `"CCE2"` |
| 4 | u16 | flags |
| 6 | u8 | openings（四门） |
| 7 | u8 | gear |
| 8 | u16 | cruiseKmh |
| 10 | u8 | gearNumber |
| 11 | u8 | ignitionLevel（0–3，0xFF 未知） |
| 12 | u8 | engineRunning（0/1，0xFF 未知） |
| 13 | u8 | tyres（bit0 FL、1 FR、2 RL、3 RR） |

### CCE3（20 字节，默认兼容版）

| 偏移 | 类型 | 字段 | 说明 |
|---|---|---|---|
| 0 | char[4] | magic | `"CCE3"` |
| 4 | u16 | flags | 与 CCE2 完全相同的位定义，另加 bit13–15 的驾驶模式码 |
| 6 | u8 | openings | bit0 FL、1 FR、2 RL、3 RR、4 引擎盖、5 后备箱；其余位必须为 0 |
| 7 | u8 | gear | ASCII 字母，0 = 未知 |
| 8 | u16 | cruiseKmh | 0–300 |
| 10 | u8 | gearNumber | 0–9 |
| 11 | u8 | ignitionLevel | 0–3 或 0xFF |
| 12 | u8 | engineRunning | 0/1 或 0xFF |
| 13 | u8 | tyres | 同 CCE2 |
| 14 | u16 | valid | 见下 |
| 16 | u8 | damage | 见下，高位必须为 0 |
| 17 | u8 | outsideTempRaw | `摄氏 × 2 + 80`，`0xFF` = 不可用 |
| 18 | u16 | seq | 每次发送 +1，回绕 65535 |

`valid` 位：

| 位 | 名称 | 含义 |
|---|---|---|
| 0 | FLAGS | 灯光/介入状态有效 |
| 1 | DOORS | 车门位图有效（至少一个车门信号有可识别的开／关值） |
| 2 | GEAR | 挡位与挡号有效 |
| 3 | CRUISE | 巡航目标速度有效，启用另见 flags |
| 4 | IGNITION | 点火等级有效 |
| 5 | ENGINE | 发动机运转标志有效 |
| 6 | TYRES | 四轮爆胎状态有效 |
| 7 | DAMAGE | 损伤位有效（本版不置位） |
| 8 | TEMP | 车外温度有效 |
| 9 | HOOD | 引擎盖状态有效 |
| 10 | TRUNK | 后备箱状态有效 |

`damage` 位（预留，本版 Lua 一律送 0 且不置 DAMAGE 位）：
bit0 发动机过热、bit1 传动系、bit2 燃油系统、bit3 蓄电池。

### CCE4（40 字节，可选实验版）

除了 magic 改成 ASCII `CCE4`，偏移 0–19 沿用 CCE3，保留 `validMask=0x07FF` 和 `damage` 高位限制。默认模组继续置 damage 为零。每帧携带下述完整尾部，版本之间不会拼接数据。

| 偏移 | 类型 | 字段 | 约束 |
|---|---|---|---|
|20|u32|session|非零临时会话标识|
|24|u32|profile|车型、配置文件名、排序零件的 32 位散列，0 未知，不含路径明文|
|28|u16|redline|500–20000 rpm，0 未知，仅供独立启用的换挡提示|
|30|u16|flagsKnown|低 13 位分别对应 flags 信号，模式码另用 0 表示未知|
|32|u8|powertrain|0 未知，1 汽油，2 柴油，3 纯电，4 混合|
|33|u8|transmission|0 未知，1 自动含 DCT/CVT，2 手动含序列式|
|34|u8|openingsKnown|低六位对应 openings，任一门已知即置 DOORS，门盖分别对应|
|35|u8|tyresKnown|低四位对应 tyres，四位全知才置 TYRES，部分已知仍可诊断|
|36|u8|faultsKnown|低七位依次为发动机、润滑或油温异常、蓄电池、冷却液过热、制动故障或热衰减、转向、稳定系统故障|
|37|u8|faults|对应故障实际值|
|38|u8|stabilityKnown|bit0 表示 DSC 是否禁用有明确来源|
|39|u8|stability|bit0 表示 DSC 已禁用，介入与故障另记|

各掩码保留位置零，状态置位须有相应已知位。组和逐位标识冲突、非法枚举、非零越界红线、无会话或长度出错均丢弃整包。未知、否、是分别表示为 (known,value) 的 (0,0)、(1,0)、(1,1)。本版每个动态字段和车型信息均随包刷新，1 秒失效。profile 仅用于识别配置，不能当作唯一会话或认证。

### 为什么油门/刹车不在这套协议里

BeamNG 官方 OutGauge 结构本身就带 `throttle`（偏移 48）、`brake`（52）、
`clutch`（56），本机固件已直接解析这三个字段（见
[官方协议](https://www.documentation.beamng.com/modding/protocols/)）。把它们再塞进
CCE3 只会重复传输同一份数据，因此 CCE3 不包含踏板字段。

## 3. flags 位定义（CCE2/CCE3/CCE4）

| 位 | 含义 | 来源键（Lua） |
|---|---|---|
| 0 | 小灯 | `lowbeam` |
| 1 | 前雾灯 | `fog` |
| 2 | 后雾灯 | `rearFog` |
| 3 | 发动机故障灯 | `checkengine` |
| 4 | 左转向输入 | `signal_left_input` |
| 5 | 右转向输入 | `signal_right_input` |
| 6 | 双闪 | `hazard` |
| 7 | 巡航启用 | `cruiseControl.getConfiguration().isEnabled` / `cruiseControlActive` |
| 8 | 稳定控制介入 | `escActive` / `isYCBrakeActive` |
| 9 | 牵引力控制介入 | `tcsActive` / `isTCBrakeActive` |
| 10 | Auto Hold | `autoHoldActive` |
| 11 | 转向杆数据可用 | 左右转向键都存在时置位 |
| 12 | ABS 介入 | `absActive` / `abs_active` / `isABSBrakeActive` |
| 13–15 | BMW 驾驶模式码（0 表示未上报） | `driveModes` 控制器，见下 |

### 驾驶模式（bit13–15）

仪表用 `0x3A7` 的 CRC 后载荷 byte3（完整 CAN 数据 data[4]）决定液晶显示哪个模式，合法值只有
`1 Traction、2 Comfort、4 Sport、5 Sport+、6 DSC off、7 Eco pro`。模组把这 3 位
打包进 `flags`，因此默认 CCE3 包长仍是 20 字节：旧模组把这 3 位留 0，旧固件只测单独的灯位、
会直接忽略它们，两侧都向后兼容。`3` 没有任何液晶渲染，发送端不会产生，接收端
读到它时按“未上报”处理，不整包丢弃。

| Lua 判定顺序 | 命中条件（模式键或 `name`，忽略大小写） | 代码 |
|---|---|---|
| 1 | 含 `sport` 且含 `+` 或 `plus` | 5 |
| 2 | 含 `sport` | 4 |
| 3 | 含 `eco` | 7 |
| 4 | 含 `comfort`／`normal`／`default` | 2 |
| 5 | 含 `traction`／`snow`／`rain`／`winter` | 1 |
| 6 | `off`、`drift`、`track`、`race` 等未确认模式 | 0，不能推断 DSC 已关闭 |
| — | 其他，或车辆没有 `driveModes` 控制器 | 0（不上报） |

仅同一有效会话内允许短时保持模式。会话切换或完整断流后回退 Comfort，手动锁定优先。驾驶模式帧
`0x3A7` 在模式变化时立即发送，之后每 500 ms 重发一次作为保活。

## 4. 有效性、超时与回退

| 数据 | 来源和有效条件 | 失效后 |
|---|---|---|
| 速度、转速、温度、燃油、踏板、基础灯光 | OutGauge，92／96 字节，`beam` 标识，消费的浮点值为有限值 | 2 s 无有效包后车速和转速归零，背光在 2.5 s 内渐暗 |
| 挡位、点火、附加灯光 | CCE3 按对应有效位应用；CCE1／CCE2 使用各自支持的字段 | 1 s 无已接受扩展包后回退到 OutGauge |
| 车门 | 任一车门状态可用时设置 CCE3 DOORS。不存在或未上报的位置保持 0 | 左前门随原版输出复位。已点亮的实验门位进入 CC 清除队列 |
| 引擎盖、后备箱、各轮、全局胎压 | 对应有效位和网页开关都成立。CCE3 的 TYRES 要求 FL／FR／RL／RR 都可识别 | 已点亮的实验项进入同一 CC 清除队列 |
| 巡航 | FLAGS 的巡航位报告启用，CRUISE 标识有可用目标速度。目标仅用于诊断，实验灯另行开关 | 回退到未激活 |
| Auto Hold | FLAGS bit10 或用户选择的静止踩刹车模拟 | 自动状态释放 |
| 车外温度 | 仅保留协议字段，实体热敏电阻负责测温 | 不进行软件控制或 CAN 发送 |
| 驾驶模式 | `flags` bit13–15 非 0 时覆盖；手动控制优先 | 换车或断流后清除，未报告时回退 Comfort |

CCE3 的 DOORS 只有一个组有效位。两门车型和只报告部分车门的车辆仍可发送已知的开门位。后门未上报时没有开门请求，切换车辆可清除上一辆车的后门显示。机盖和尾门各自使用有效位，支持普通单锁、左右分体、掀背尾门、皮卡尾板和已识别的双开尾门。仅锁止而无开门含义的控制器不作为开口输入。

自动解析和 MOD 车标定见 [BeamNG 开口诊断](BeamNG-opening-diagnostics.md)。

有效位仅在包有效期内生效。OutGauge 在线是驾驶联动的前提。手动覆盖和单灯测试优先。

## 5. 序号与会话

CCE3 和 CCE4 序号按 16 位回绕。当前流内，只有模 65536 的差值在 1…32767 的报文能刷新状态和超时时间。相同或倒序序号丢弃。CCE3 在 1 s 无已接受包后允许任意起始序号重新建立会话。CCE3 没有车辆 ID 或发送端启动标识，连续运行时只能依赖新快照、有效位和超时处理换车，不能精确辨别发送端重启与计数回绕。OutGauge 的时间字段由 BeamNG 填 0，其包没有可用的排序依据。

CCE4 的会话由 Vehicle Lua 模块初始化、reset、座位表或车辆配置切换时更新，含对象与时间产生的本地扰动，序号在会话内递增。同会话在超时后继续拒绝重复与倒序包，直至中断 1092 秒（按 30 Hz 估算的半序列窗口）。接收端拒绝会话内配置漂移，记住最近 16 个退役会话，丢弃旧车迟到包。活跃流可升版，降版需等待最后接受包满 1 秒。重连采用新一代快照。标识碰撞、未观察到的重置和超过历史窗口的极迟报文不能完全排除。OutGauge 无共享帧号，无法保证交接瞬间与首个扩展包的原子配对。建议先以诊断方式核验。

已收包看版本、包龄、有效位和原始字段。已采用看固件最终目标、控制来源及实验开关。实物效果必须以独立台架或游戏录屏为准。缺少逐位信息的旧协议只能报告组有效，不能证明每一个位置已关闭。

## 6. 测试向量

由 `tools/cce_vectors.py` 生成，`tools/bench_tests.py` 逐条校验：

```
cce4_partial          len=40  43 43 45 34 A1 80 21 53 82 00 04 03 01 05 3F 06 00 FF D2 04 78 56 34 12 34 12 AD DE F4 1A FF 1F 01 01 33 05 0F 09 01 00
cce1_minimal          len=12  43 43 45 31 80 0C 05 44 00 00 00 00
cce2_doors_and_tyres  len=14  43 43 45 32 80 0C 09 44 78 00 03 02 01 02
cce3_full             len=20  43 43 45 33 8A 0C 21 53 82 00 04 03 01 05 FF 07 01 6E D2 04
cce3_doors_only       len=20  43 43 45 33 8A 0C 03 53 82 00 04 03 01 05 07 00 01 FF D2 04
cce3_sport_mode       len=20  43 43 45 33 80 8C 00 44 00 00 00 FF FF 00 01 00 00 6E 07 00
cce3_reserved_mode    len=20  43 43 45 33 80 6C 00 44 00 00 00 FF FF 00 01 00 00 6E 08 00
```

`cce3_full` 解读：flags `0x0C8A`（前雾灯 + 发动机故障 + 巡航 + Auto Hold + 转向杆可用），开门位
`0x21`（左前门 + 后备箱），挡位 `S`（0x53），巡航 130 km/h，挡号 4，点火 3，发动机 1，
爆胎 `0x05`（左前 + 左后），`valid=0x07FF`（全字段可信），`damage=0x01`，温度
`0x6E` = 15 °C，序号 1234，驾驶模式 0（未上报）。

`cce3_sport_mode` 的 flags 是 `0x8C80`，即 `0x0C80` 加上 `4 << 13`：Sport 会被发送为
`0x3A7` data[4] = 4。`cce3_reserved_mode` 故意带 `3 << 13`，解析器必须仍接受这个包，
并把驾驶模式读成 0。

异常包（必须被丢弃，不改变任何输出）：长度与 magic 不匹配、magic 未知、开门位含
bit6/7、挡位不是合法字母、巡航 > 300、挡号 > 9、点火 > 3 且 ≠ 0xFF、`engineRunning`
> 1 且 ≠ 0xFF、`tyres` 高位非零、`valid` 含 ≥ bit11、`damage` 高位非零。

## 7. 回退

| 想回到 | 操作 |
|---|---|
| 只用 OutGauge（无扩展） | 删除 `mods/carcluster_9291408.zip` |
| CCE2 模组 | 重新安装旧 zip，固件无需改动 |
| 旧固件和旧分区 | `Migrate-Partition.ps1 -Port COMx -Baseline`，再装回 CCE2 模组 |


## 8. 车型与信号采样基线

2026-12-14 只读核对本机 Steam 安装目录 `steamapps/common/BeamNG.drive` 下的游戏 Lua 和 `content/vehicles/*.zip`。本机 Bin64/BeamNG.drive.x64.exe 与历史实机记录版本均为 0.40.6.0.312033，`logs/beamng-community-live-reload.log` 仅能证实 OutGauge 与 CCE1 同端口。下表是本机车型配置静态样本和**预期**输入，无新游戏运行或台架实测。回归使用合成的 Vehicle Lua 表，车型名和配置仅用于区分测试场景。

| 原始资料 | 可核对部件 | 对应离线预期 |
|---|---|---|
|bastion.zip / base_v6_A.pc|bastion_engine_v6、8A、FL/FR/RL/RR|汽油、自动；仅信号存在的门可置已知|
|bastion.zip / sport_gt_M.pc|bastion_engine_v8_large、6M|同车型变更发动机与配置应改变 profile|
|vivace.zip / ardente_190d_M.pc|vivace_engine_i4_2.0_diesel、6M_diesel、L/R|柴油手动，后门未知|
|vivace.zip / ardente_ev.pc|前舱盖替代引擎、L/R|仅确认电机时标纯电，红线留空|
|bx.zip / 200bx_base_M.pc|bx_engine_i4_2.0、5M、L/R|两门手动，未知挡号为 0|
|合成 MOD、混动|缺失字段、非法二值、重复轮位；同时出现两种发动机|缺失不当作正常，纯电和混动不套用燃油车故障推断|

路径相对 `lua/vehicle/`，以下为数据来源和界限。

- `protocols.lua` 的 init/reset、fillStruct 与 30 Hz 上限配合，`main.lua` 在切换座位时更新 playerInfo.seatedPlayers。`controller/driveModes.lua` 提供当前键和数据。`controller/esc.lua` 的 getCurrentConfigData().escEnabled 可明确区分禁用和介入，控制器缺失时不推断。`controller/drivingDynamics/supervisors/yawControl.lua` 的 isEnabled 与 `controller/drivingDynamics/CMU.lua` 的 systemStateDegraded 仅记入采样，不能据此判断整个 DSC 系统已经关闭或故障。
- `powertrain.lua` 提供 getDevices()，读取设备 type。`powertrain/combustionEngine.lua` 公开 requiredEnergyType、maxRPM。`controller/vehicleController/vehicleController.lua` 提供 gear、gearIndex、maxrpm（rpm）、engineRunning、checkengine。车型元数据取自这些实际设备和读数，配置文件名只参与标识计算。`extensions/cruiseControl.lua` 提供 isEnabled、targetSpeed（m/s），目标不存在时不置 CRUISE。
- `wheels.lua` 的轮位 name 和 isTireDeflated 可逐轮识别。`powertrain/combustionEngineThermals.lua` 明确设置 engine.coolantOverheating。`damageTracker.lua` 对不存在的键也返回 false，因此无法证实温控能力时仅采信肯定的过热报告。
- `protocols/outgauge.lua` 的 oilPressure 固定为 0，电瓶灯只是 engineRunning == 0。`electrics.lua` 的 oil 为油温达到 130 °C。两者均不作为 CCE4 油压或电瓶损坏的证据。`lowOilPressure`、`batteryFault`、`brakeFault`、`steeringFault`、`escFault` 和 `escDisabled` 仅作 MOD 明示信号约定，未验证车型保持未知，须人工确认其语义。上述明示信号只接受布尔或数字 0/1。不会根据碰撞强度、制动或车速制造故障。
- 2026-12-14 修订沿用 40 字节布局。机油位还接收 engine 组 starvedOfOil、oilLevelCritical、oilOverheating。共用 CC 212，实体文案可能仅显示机油压力。制动位合并 wheels 组 brakeOverHeat 加轮名的热衰减值（大于 0 且不超过 1）和 brake 加轮名的损坏标记，映射 CC 24。缺字段返回的 false 不证明该轮提供热衰减读数。
- 旧 ESC 控制器无可用状态时读取 drivingDynamics/supervisors/yawControl 的 getConfig().isEnabled，关闭映射 CC 36。汽油或柴油车在明确点火等级 2 且发动机停转时，勾选蓄电池会显示 CC 213，不会改写故障位。

在车辆 Lua 控制台依次执行 `cc = require("protocols/carcluster_9291408").openings` 与 `cc.inspect("normal")`，分别在触发后、修复后再调用 `cc.inspect("active")`、`cc.inspect("repaired")`。保留对应模型配置、模组版、时间、原始键名、类型、单位、读数和已知位，开口来源另用 `cc.status()`。先确认信号，再单独启用并验证候选映射。建议增加同一配置连续重载、换发动机和快速切车各十次，核对会话及警告清除。
