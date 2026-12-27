# Five things to try on the F10 bench

[Home](../README.en.md) · [Windows setup](START.en.md) · [中文](WORKSHOP.zh.md) · [Lamp results](FEATURES.en.md) · [Music and replay](SHOW.en.md)

Use the ESP32 dashboard at `/bench`. The offline preview cannot move the physical needles. Screenshots below use the project UI with test inputs. Save a photo of your settings before you change them.

## Hold one needle steady

With the game sending data, change just 油量 % (fuel) to 50. Look for 手动 1 / 6. Accelerate in the game. Speed and RPM follow the car while fuel stays at half. Tap 手动 next to fuel to release it. The top button 全部跟随游戏 releases all six channels.

| Sport+ with simulated game input | Eco Pro with only drive mode pinned |
| --- | --- |
| ![Sport+](assets/sport-plus.png) | ![Eco Pro](assets/eco-pro.png) |

The mode strip controls only drive mode. Select 游戏联动 there to release the mode while leaving other manual overrides in place.

## 1. Check three points in 12 seconds

Stop any lamp test or other demo. Under 仪表演示, choose 三点校表. Each position lasts four seconds. A short phone recording makes it easier to read all four needles.

![Sweep and three-point controls](assets/demo-panel.png)

| Elapsed | Speed | RPM | Fuel | Oil with a 170 °C maximum |
| --- | ---: | ---: | ---: | ---: |
| 0–4 s | 40 km/h | 1500 | 25% | 96 °C |
| 4–8 s | 80 km/h | 3000 | 50% | 133 °C |
| 8–12 s | 120 km/h | 4500 | 75% | 170 °C |

The firmware caps speed and RPM at your configured limits. Oil moves in three steps from 60 °C to your configured maximum. This exercise does not save corrections. Readings of 42, 84 and 126 suggest a consistent scale error. If only the last reading is low, check the range before changing the entire scale.

## 2. Adjust the midpoint of the fuel gauge

![Left and right calibration fields](assets/fuel-panel.png)

Open 仪表设置 → 油表标定. Record both sets of empty, half and full values and the selected message format. The empty value of 9500 shown here was extrapolated for one bench.

Hold fuel at 0%, 50% and 100% in turn. Wait for the needle to settle. If the ends are correct, change just one midpoint at a time and keep it between its endpoints. Save with 保存油表标定, repeat the three readings, and restore your original setting if the error increases. Select 全部跟随游戏 when finished.

## 3. Make a lamp flash at 6000 rpm

Under 自动灯光与触发点 select 添加触发点. Choose RPM, 6000, 小灯, blink and 800 ms. Save with 保存灯光设置. Stop demos and lamp tests, and make sure the game is not already lighting the same lamp.

![Example RPM trigger](assets/rpm-rule.png)

Raise the indicated RPM from 5900 to 6100. Once active, this rule stays active at 5980 and releases at 5950. This prevents chatter. Speed rules use a 2 km/h gap. To remove a rule, click 删除 and save again.

For a different shift point in each car, remove the fixed rule and check 按红线提示换挡 under 仪表设置. Click 保存驾驶联动 and inspect the threshold under 车辆信号.

**Want a light on the cluster too?** Under 自动灯光与触发点, find 换挡提示. Change 不联动 (unassigned) to a lamp you have tested on your cluster and click 保存灯光设置. With no target assigned, the shift cue appears only on the dashboard.

![Driving options](assets/drive-options.png)

A valid 7000 rpm redline gives a 6650 rpm cue. Unsupported powertrains, missing redlines or a cue beyond the dial range use the configured fixed fallback. Zero disables that fallback. The cue does not change gears.

## 4. Check a door signal

Open 诊断与测试 → 车辆信号. In this example, the front left door is open (开), the front right is closed (关) and the left rear is unknown (未知).

![Vehicle inputs showing open, closed and unknown states](assets/vehicle-inputs.png)

Open and close one door. If the text follows both actions, the board received the signal. Check the corresponding linkage setting, then look for a general warning on the LCD. Some clusters cannot show the exact door. If the signal stays unknown, try a four-door car with working doors before adjusting any cluster settings.

## 5. Record an actual lamp test

Leave driving mode. Open 诊断与测试 → 逐项灯光测试. Select high beams (远光), then 测试选中的灯. Each test lasts 12 seconds. Click 结束本项 to end early.

Inspect the individual lamp and the LCD separately. Record what appeared, add a note, then click 保存并继续. Use 下一个未记录 to resume and 导出结果 JSON to keep a copy. Our seatbelt lamp did not respond independently, while CC 91 appeared on the LCD. Your cluster may behave differently.
