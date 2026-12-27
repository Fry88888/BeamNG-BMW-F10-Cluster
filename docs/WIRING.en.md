# Wiring the 9291408-01 on a bench

[Home](../README.en.md) · [简体中文](../hardware-wiring.md) · [Flash and set up Wi-Fi](START.en.md)

> Standalone bench only. Disconnect both 12 V and USB before wiring, moving jumpers or measuring resistance. Never apply 12 V to the ESP32 or CAN module. Stop if you cannot confirm the pin numbers, supply voltage, polarity or logic levels.

## Identify the parts

The reference cluster is a Johnson Controls **9291408-01**, marked 260 km/h and 8,000 rpm. Its label also reads `2339297-06` and `258115 11`. These are markings on the same unit. The reference board is a 30-pin USB-C ESP32 with 4 MB flash and a CH340 serial interface. The MCP2515 crystal is marked **8.000** (8 MHz).

## ESP32 to MCP2515

Use GPIO numbers rather than counting header positions. Check the transceiver marking and the board schematic. A TJA1050 needs 4.75–5.25 V. If the module exposes 5 V SPI signals directly, use suitable 3.3 V/5 V level translation for the signal directions below, including INT. Do not connect 5 V outputs directly to ESP32 inputs or run the entire TJA1050 board at 3.3 V.

| Module | ESP32 | Direction |
| --- | --- | --- |
| CS | GPIO5 | ESP32 → module |
| SCK | GPIO18 | ESP32 → module |
| SI | GPIO23 | ESP32 → module |
| SO | GPIO19 | Module → ESP32 |
| INT | GPIO2 | Module → ESP32 |
| GND | GND | Common reference |

Use a suitable module supply. Only draw 5 V from VIN if the board documentation confirms the voltage and available current under USB power. Temporarily disconnect INT from GPIO2 for flashing as described in [setup](START.en.md). See [Espressif’s boot mode guide](https://docs.espressif.com/projects/esptool/en/latest/esp32/advanced-topics/boot-mode-selection.html).

## Cluster connector

Check the molded numbers on the connector before applying power. The wire-entry side and the mating face appear reversed. This list from [CarCluster’s BMW F wiring guide](https://github.com/r00li/CarCluster/blob/main/Misc/README_WIRING_BMW_F.md) is a pin reference, not a drawing of the connector.

| Cluster pin | Connection |
| --- | --- |
| 1, 2 | Fused +12 V |
| 7, 8 | Return directly to the 12 V supply negative |
| 11 | +12 V wake |
| 6 | CAN-H |
| 12 | CAN-L |
| 4, 5 | Optional outside temperature sensor. Leave open for initial checks |

Use a short-circuit-protected supply, a suitable fuse at the source and secured, insulated terminals. Avoid loose jumper leads for the 12 V connections. Join the ESP32 and module grounds to the cluster supply negative as a common reference. The cluster return current must have its own path to the supply.

With power disconnected, check each end for existing termination before changing the module jumper. Two 120 Ω terminators, one at each end, give about 60 Ω across CAN-H and CAN-L together. Verify ground continuity before power-up.

[CarCluster jumper wiring](https://github.com/r00li/CarCluster/blob/main/Misc/README_WIRING_JUMPERS.md) · [MCP2515 datasheet](https://ww1.microchip.com/downloads/aemDocuments/documents/APID/ProductDocuments/DataSheets/MCP2515-Family-Data-Sheet-DS20001801K.pdf) · [TJA1050 datasheet](https://www.nxp.com/docs/en/data-sheet/TJA1050.pdf) · [ESP32 datasheet](https://documentation.espressif.com/esp32_datasheet_en.pdf)
