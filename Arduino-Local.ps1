$ErrorActionPreference = 'Stop'

$toolchain = Join-Path $PSScriptRoot '.toolchain'
$ide = Join-Path $toolchain 'ide'
$arduinoCli = Get-ChildItem -LiteralPath $ide -Filter arduino-cli.exe -File -Recurse |
    Select-Object -First 1
if (-not $arduinoCli) {
    throw 'The project-local Arduino IDE and CLI are missing. See README.md.'
}

$env:ARDUINO_DIRECTORIES_DATA = Join-Path $toolchain 'data'
$env:ARDUINO_DIRECTORIES_DOWNLOADS = Join-Path $toolchain 'downloads'
$env:ARDUINO_DIRECTORIES_USER = Join-Path $toolchain 'sketchbook'
$env:ARDUINO_BUILD_CACHE_PATH = Join-Path $toolchain 'build-cache'
$env:ARDUINO_BOARD_MANAGER_ADDITIONAL_URLS = 'https://espressif.github.io/arduino-esp32/package_esp32_index.json'

# min_spiffs keeps the NVS partition at the same offset/size (0x9000 / 0x5000) as
# "default", so switching schemes over serial preserves every saved configuration.
# Resulting slots: app0 0x10000..0x1EFFFF (1 966 080 B), app1 0x1F0000..0x3CFFFF.
$partitionScheme = 'min_spiffs'
$board = "esp32:esp32:esp32:FlashSize=4M,PartitionScheme=$partitionScheme"
$sketch = Join-Path $PSScriptRoot 'CarCluster\CarCluster'
$firmware = Join-Path $PSScriptRoot 'firmware'
