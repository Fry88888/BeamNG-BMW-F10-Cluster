# 9291408-01 台架接线

[首页](README.md) · [English](docs/WIRING.en.md) · [接好后刷写和配网](docs/START.zh.md)

> 只用于独立台架。接线、拔插跳线和测电阻前，断开 12 V 与 USB。不要把 12 V 接到开发板或 CAN 模块。针号、供电或逻辑电平有一项没确认，就先别上电。

## 先认硬件

- **仪表**。测试件铭牌是 Johnson Controls `9291408-01`，同一标签还印有 `2339297-06` 和 `258115 11`。表底为 260 km/h、8,000 rpm。这些是同一块表的标记。
- **开发板**。本项目用 30 针 USB-C ESP32，4 MB Flash，CH340 串口。接线看 GPIO 编号，不按排针位置数。
- **CAN 模块**。MCP2515 晶振标记 `8.000`（8 MHz）。检查收发器型号和电平转换电路，别只看板子的商品名。

## ESP32 与 MCP2515 的信号对应

下表为逻辑信号终点。若这块板的 SPI 排针与 5 V MCP2515 直接相连，请选用适合 SPI 的 3.3 V/5 V 电平转换后再互连。ESP32 的 USB 供电与 CAN 模块的适用 5 V 电源共地。TJA1050 电源范围 4.75–5.25 V。对这类板，整板接 3.3 V 或将 5 V SPI 直接接 ESP32 都不符合器件规格。[CarCluster 跳线参考](https://github.com/r00li/CarCluster/blob/main/Misc/README_WIRING_JUMPERS.md) · [MCP2515 数据手册](https://ww1.microchip.com/downloads/aemDocuments/documents/APID/ProductDocuments/DataSheets/MCP2515-Family-Data-Sheet-DS20001801K.pdf) · [TJA1050 数据手册](https://www.nxp.com/docs/en/data-sheet/TJA1050.pdf) · [ESP32 数据手册](https://documentation.espressif.com/esp32_datasheet_en.pdf)

| CAN 模块 | ESP32 | 信号方向 |
| --- | --- | --- |
| CS | D5 / GPIO5 | ESP32 → 模块 |
| SCK | D18 / GPIO18 | ESP32 → 模块 |
| SI | D23 / GPIO23 | ESP32 → 模块 |
| SO | D19 / GPIO19 | 模块 → ESP32 |
| INT | D2 / GPIO2 | 模块 → ESP32 |
| GND | GND | 共地 |

## BMW F10 上游针号参考

下表来自上游 CarCluster。先核对实物模压针号、供电极性与电压。仪表插座插合面是线束插头插入的那一面。从线束插头的出线面观察时，须按其实际模压编号追线，不能把另一面同一视觉位置当作同一针。表中数字是针号，不代表排列顺序。[CarCluster BMW F 接线文档](https://github.com/r00li/CarCluster/blob/main/Misc/README_WIRING_BMW_F.md)

| 上游仪表针号 | 信号 |
| --- | --- |
| 1、2 | +12 V |
| 7、8 | 12 V 回路地 |
| 11 | +12 V 唤醒 |
| 6 | CAN-H |
| 12 | CAN-L |
| 4、5 | 可选外界温度传感器，首次验收留空 |

仪表电源负极与 CAN 模块地、ESP32 地共参考。12 V 正极只进入仪表供电及唤醒回路。所有连接在断电时完成。台架 12 V 支路使用有短路保护的供电，电源端加合适的串联保险，使用能固定、绝缘并适配针脚的端子。松动的单根杜邦端子不适合仪表的 12 V 供电连接。

下图只说明电源回路和总线，省略 SPI 电平转换。仅当开发板文档确认 VIN 在 USB 供电时能提供模块所需的 5 V 和电流，才采用图示 VIN 接法。

```text
电脑 USB ──USB 线── ESP32
                    VIN ───────── CAN 模块 VCC（USB 5 V）
                    GND ───────── CAN 模块 GND ── 新增共地线 ──● 线束负极接线点
                                                           │
12 V 电源负极 ──────────────────────────────────────────────●── 仪表 7、8
12 V 电源正极 ───────────────────────────────────────────────── 仪表 1、2、11

CAN 模块 H ──────────────────────────────────────────────────── 仪表 6
CAN 模块 L ──────────────────────────────────────────────────── 仪表 12
```

仪表的供电回路直接返回 12 V 电源负极。新增共地线给 CAN 两端提供共同的电压参考。断电后，在 CAN 模块 GND 与仍连接仪表 7/8 的线束负极接线点之间测量，应接近表笔短接读数。

CAN-H 对 CAN-H、CAN-L 对 CAN-L，台架两端各有一个 120 Ω 终端时，断电测两线间应约为 60 Ω。先单独测仪表 H/L 与模块 H/L，核对模块 J1 插拔前后的阻值，确认哪一端已有终端，再确定跳线处理。

刷写时请按[安装手册](docs/START.zh.md)暂时断开 D2–INT。[ESP32 启动模式说明](https://docs.espressif.com/projects/esptool/en/latest/esp32/advanced-topics/boot-mode-selection.html)解释了 GPIO2 对进入下载模式的影响。
