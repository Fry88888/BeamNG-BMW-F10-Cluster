param(
    [ValidateSet('Daily', 'Diagnostic', 'Original')]
    [string] $Variant = 'Daily'
)

. (Join-Path $PSScriptRoot 'Arduino-Local.ps1')

$commit = (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'CarCluster.commit') -Raw).Trim()
$archive = Join-Path $toolchain "build-source-$Variant.tar"
$buildSource = Join-Path $toolchain "build-source-$Variant"
& git -C (Join-Path $PSScriptRoot 'CarCluster') archive --format=tar "--output=$archive" $commit CarCluster
if ($LASTEXITCODE -ne 0) {
    throw "Could not export CarCluster at $commit."
}
# Keep a clean, stable sketch path for Arduino's incremental compiler.
# Quarantine the previous generated tree so a removed .cpp cannot be compiled.
if (Test-Path -LiteralPath $buildSource) {
    $resolved = (Resolve-Path -LiteralPath $buildSource).Path
    if ($resolved -ne [IO.Path]::GetFullPath($buildSource) -or
        (Get-Item -LiteralPath $resolved).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected build path: $resolved"
    }
    $previous = Join-Path $toolchain ("previous-$Variant-" + [guid]::NewGuid().ToString('N'))
    Move-Item -LiteralPath $resolved -Destination $previous
}
New-Item -ItemType Directory -Force -Path $buildSource | Out-Null
& "$env:SystemRoot\System32\tar.exe" -xf $archive -C $buildSource
if ($LASTEXITCODE -ne 0) {
    throw "Could not unpack the pinned upstream sketch into $buildSource."
}
Remove-Item -LiteralPath $archive -Force
$configuredSketch = Join-Path $buildSource 'CarCluster'
$ino = Join-Path $configuredSketch 'CarCluster.ino'
$defaultRpm = '(?m)^#define MAXIMUM_RPM 0(?=\r?$)'
$source = [IO.File]::ReadAllText($ino)
if ([regex]::Matches($source, $defaultRpm).Count -ne 1) {
    throw 'The expected upstream MAXIMUM_RPM definition was not found.'
}
[IO.File]::WriteAllText($ino, [regex]::Replace($source, $defaultRpm, '#define MAXIMUM_RPM 8000'))

$prepare = Join-Path $PSScriptRoot 'firmware-extension\prepare.py'
$prepareOptions = @()
if ($Variant -ne 'Daily') { $prepareOptions += '--common-only' }
& python $prepare $configuredSketch @prepareOptions
if ($LASTEXITCODE -ne 0) { throw "Could not prepare the $Variant sketch." }

if ($Variant -eq 'Daily') {
    $firmware = Join-Path $PSScriptRoot 'firmware-daily'
}
elseif ($Variant -eq 'Diagnostic') {
    # Diagnostic adds a once-per-second CAN status line to the Original sketch.
    $diagnostic = @'
void logCanDiagnostics() {
  static unsigned long lastReport = 0;
  const unsigned long now = millis();
  if (now - lastReport < 1000) return;
  lastReport = now;
  const uint8_t flags = CAN.getError();
  Serial.printf("CAN-DIAG ms=%lu TEC=%u REC=%u EFLG=0x%02X BUS_OFF=%u IGN=%u SPEED=%d RPM=%d\n",
                now, static_cast<unsigned int>(CAN.errorCountTX()),
                static_cast<unsigned int>(CAN.errorCountRX()), static_cast<unsigned int>(flags),
                static_cast<unsigned int>((flags & MCP_EFLG_TXBO) != 0),
                static_cast<unsigned int>(game.ignition), static_cast<int>(game.speed),
                static_cast<int>(game.rpm));
}

void loop() {
  logCanDiagnostics();

'@
    $text = [IO.File]::ReadAllText($ino)
    $needle = "void loop() {`r`n"
    if (-not $text.Contains($needle)) { $needle = "void loop() {`n" }
    if ([regex]::Matches($text, [regex]::Escape($needle)).Count -ne 1) {
        throw 'Could not find the upstream loop() entry point for the diagnostic build.'
    }
    [IO.File]::WriteAllText($ino, $text.Replace($needle, $diagnostic.Replace("`r`n", "`n")))
    $firmware = Join-Path $PSScriptRoot 'firmware-diagnostic'
}
else {
    $firmware = Join-Path $PSScriptRoot 'firmware'
}

# Match the migrated board's DIO / 40 MHz flash parameters on OTA as well.
if ($Variant -eq 'Daily') { $board += ',FlashMode=dio,FlashFreq=40' }
& $arduinoCli.FullName compile --warnings all --fqbn $board --output-dir $firmware $configuredSketch
if ($LASTEXITCODE -ne 0) {
    throw "CarCluster compilation failed (exit code $LASTEXITCODE)."
}

Get-ChildItem -LiteralPath $firmware -Filter '*.bin' -File | Get-FileHash -Algorithm SHA256 | ForEach-Object {
    '{0}  {1}' -f $_.Hash.ToLowerInvariant(), (Split-Path $_.Path -Leaf)
} | Set-Content -Encoding ascii -LiteralPath (Join-Path $firmware 'SHA256SUMS.txt')

# Report a warning above 80% occupancy. The hard limit is the OTA slot size.
$partitionCsv = Join-Path $toolchain 'data\packages\esp32\hardware\esp32\3.3.4\tools\partitions'
$csv = Join-Path $partitionCsv "$partitionScheme.csv"
if (-not (Test-Path -LiteralPath $csv -PathType Leaf)) {
    throw "Missing partition table definition: $csv"
}
$appRow = Get-Content -LiteralPath $csv | Where-Object { $_ -match '^\s*app0\s*,' } | Select-Object -First 1
if (-not $appRow) { throw "No app0 entry in $csv" }
$appSize = [Convert]::ToInt64(($appRow -split ',')[4].Trim(), 16)
$image = Join-Path $firmware 'CarCluster.ino.bin'
if (-not (Test-Path -LiteralPath $image -PathType Leaf)) {
    throw "Missing application image: $image"
}
$imageSize = (Get-Item -LiteralPath $image).Length
$usage = $imageSize / $appSize
$summary = '{0}: {1} B / {2} B = {3:N2}% of the {4} app slot, headroom {5} B' -f `
    $Variant, $imageSize, $appSize, ($usage * 100), $partitionScheme, ($appSize - $imageSize)
Write-Output $summary
if ($usage -gt 0.80) {
    Write-Warning "Application image exceeds the 80% budget: $summary"
}
if ($imageSize -gt $appSize) {
    throw "Application image does not fit the $partitionScheme app slot: $summary"
}
