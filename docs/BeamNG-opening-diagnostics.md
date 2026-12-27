# 车门、引擎盖和后备箱不跟随游戏怎么办？

[回到安装手册](START.zh.md) · [在网页上看车辆信号](WORKSHOP.zh.md)

先用一辆原厂车试开关车门。如果只有某辆 MOD 车读不到状态，再检查下面的映射。

模组优先使用此车型配置已保存的映射，然后查找已知控制器键名。需要推断时，只有一个候选且键名明确包含部件、位置与开关含义才会自动使用。多个候选显示 `ambiguous`。普通锁止状态、交互指令、破损或灯光字段不会自动绑定。已有四门、两门和左右分体盖板的解析仍有效。

## 查看当前车辆

车辆停稳后，用 `~` 打开 BeamNG 控制台。在控制台的执行环境选择当前车辆的 Vehicle Lua，输入以下两行。每次重新载入车辆或换车后重新执行第一行。

```lua
cc = require("protocols/carcluster_9291408").openings
cc.status()
```

状态用 `open`、`closed`、`unknown` 表示，后面显示来源键和匹配方法。每次开关测试后可以运行 `cc.packet()` 查看发送端最近一次记录的开口位图和序号。再到 ESP32 的「诊断与测试 → 车辆信号」核对接收结果。 [BeamNG 调试控制台说明](https://documentation.beamng.com/modding/programming/debugging/)

## 给 MOD 车标定

以左前门为例，在所有车门关闭时输入 `cc.start("frontLeft")`。然后只操作这扇门，每次等动作停稳再执行采样。控制台会提示下一步。

| 实际动作 | 输入 |
|---|---|
| 打开左前门 | `cc.sample()` |
| 关闭左前门 | `cc.sample()` |
| 再打开左前门 | `cc.sample()` |
| 再关闭左前门 | `cc.sample()` |

一个候选可用 `cc.save()` 保存。多个候选时核对显示的键名，再用 `cc.save("完整键名")` 选择。正向信号和关闭时为真的反向信号都可通过这套步骤识别。目标也可以是 `frontRight`、`rearLeft`、`rearRight`、`hood` 或 `trunk`。

`cc.cancel()` 放弃当前诊断。`cc.forget("frontLeft")` 只移除当前车型配置的左前门映射，之后恢复自动识别。映射保存在 BeamNG 用户目录的 `settings/carcluster_openings.json`，保存时进行原子写入和读回验证。配置路径与可用的零件选择用于隔离映射。

诊断采样要求同一个二值信号能跟随两次开关变化。只播放动画或没有公开状态的 MOD 车需要对应车型的适配。CCE3 使用车门组有效位，逐项「未知」请在车辆侧核对。CCE4 另有 `openingsKnown` 位图，可分辨每个位置已知还是未知。
