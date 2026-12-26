# BeamNG MOD 车型开口诊断

模组优先使用此车型配置已保存的映射，然后查找已知控制器键名。需要推断时，只有一个候选且键名明确包含部件、位置与开关含义才会自动使用。多个候选显示 `ambiguous`。普通锁止状态、交互指令、破损或灯光字段不会自动绑定。已有四门、两门和左右分体盖板的解析仍有效。

## 查看当前车辆

车辆停稳后，用 `~` 打开 BeamNG 控制台。在控制台的执行环境选择当前车辆的 Vehicle Lua，输入以下两行。每次重新载入车辆或换车后重新执行第一行。

```lua
cc = require("protocols/carcluster_9291408").openings
cc.status()
```

状态用 `open`、`closed`、`unknown` 表示，后面显示来源键和匹配方法。每次开关测试后可以运行 `cc.packet()` 查看游戏侧已构造的 CCE3 快照。在 ESP32 的扩展控制台查看 CCE3 是否在线和开口位图，确认是否收到了这些状态。 [BeamNG 调试控制台说明](https://documentation.beamng.com/modding/programming/debugging/)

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

诊断采样要求同一个二值信号能跟随两次开关变化。只播放动画或没有公开状态的 MOD 车需要对应车型的适配。模块继续使用 CCE3；当前固件只能传递车门组有效位，逐项「未知」保留在车辆诊断里。

