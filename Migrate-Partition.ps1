param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^COM[1-9][0-9]*$')]
    [string] $Port,

    [ValidateSet('Daily', 'Diagnostic', 'Original')]
    [string] $Variant = 'Daily',

    [string] $NvsBackup,
    [switch] $DryRun,
    [switch] $RestoreNvs,
    [switch] $Baseline,
    [string] $RestoreFlash
)

$ErrorActionPreference = 'Stop'
if ($RestoreNvs -and ($Baseline -or -not $NvsBackup)) {
    throw '-RestoreNvs requires -NvsBackup and cannot be combined with -Baseline.'
}
if ($RestoreFlash -and ($Baseline -or $RestoreNvs -or $NvsBackup)) {
    throw '-RestoreFlash takes a full backup file and cannot be combined with other recovery options.'
}
if ($Baseline -and $Variant -ne 'Daily') { throw '-Baseline restores the previous Daily build.' }
. (Join-Path $PSScriptRoot 'Arduino-Local.ps1')

$flashSize = 0x400000
$nvsOffset = 0x9000
$nvsSize = 0x5000
$tableOffset = 0x8000
$tableSize = 0xC00
$esptool = Join-Path $toolchain 'data\packages\esp32\tools\esptool_py\5.1.0\esptool.exe'
$core = Join-Path $toolchain 'data\packages\esp32\hardware\esp32\3.3.4'
$baselineDir = Join-Path $PSScriptRoot 'backup\2026-12-08-baseline'
$variantDir = if ($Variant -eq 'Original') { 'firmware' } else { "firmware-$($Variant.ToLowerInvariant())" }
$firmware = if ($Baseline) { Join-Path $baselineDir 'firmware-daily' } else { Join-Path $PSScriptRoot $variantDir }
if ($Baseline) { $partitionScheme = 'default' }
if (-not $NvsBackup) { $NvsBackup = Join-Path $PSScriptRoot "backup\nvs-$Port-$(Get-Date -Format yyyyMMdd-HHmmss).bin" }
$NvsBackup = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($NvsBackup)
$fullBackup = "$NvsBackup.flash-4MB.bin"

function Invoke-Esptool([string[]] $Command) {
    $arguments = @('--chip', 'esp32', '--port', $Port, '--after', 'no-reset') + $Command
    Write-Host "esptool $($arguments -join ' ')"
    if ($DryRun) { return }
    $output = & $esptool @arguments
    $exit = $LASTEXITCODE
    $output | ForEach-Object { Write-Host $_ }
    if ($exit -ne 0) { throw "esptool exited with code $exit ($($Command[0]))." }
    return ($output -join [Environment]::NewLine)
}

function Assert-Length([string] $Path, [long] $Size) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf) -or (Get-Item -LiteralPath $Path).Length -ne $Size) {
        throw "Expected $Size bytes in $Path"
    }
}

function Read-PartitionTable([byte[]] $Bytes) {
    $rows = [ordered]@{}
    $end = 0x9000
    for ($i = 0; $i + 32 -le $Bytes.Length; $i += 32) {
        $magic = [BitConverter]::ToUInt16($Bytes, $i)
        if ($magic -eq 0xEBEB) {
            $md5 = [Security.Cryptography.MD5]::Create()
            try {
                $expected = [BitConverter]::ToString($md5.ComputeHash($Bytes, 0, $i))
                $stored = [BitConverter]::ToString($Bytes, $i + 16, 16)
            } finally {
                $md5.Dispose()
            }
            if ($expected -ne $stored) { throw 'Partition table MD5 mismatch.' }
            return $rows
        }
        if ($magic -ne 0x50AA) { throw "Invalid partition record at byte $i." }
        $label = [Text.Encoding]::ASCII.GetString($Bytes, $i + 12, 16).TrimEnd([char]0)
        $offset = [BitConverter]::ToUInt32($Bytes, $i + 4)
        $size = [BitConverter]::ToUInt32($Bytes, $i + 8)
        $alignment = if ($Bytes[$i + 2] -eq 0) { 0x10000 } else { 0x1000 }
        if ($offset -lt $end -or $offset % $alignment -or -not $size -or
            $size % 0x1000 -or ([long]$offset + $size) -gt $flashSize -or $rows.Contains($label)) {
            throw "Invalid size, offset or duplicate label for partition $label."
        }
        $rows.Add($label, [pscustomobject]@{ Offset = $offset; Size = $size; Type = $Bytes[$i + 2]; Sub = $Bytes[$i + 3] })
        $end = $offset + $size
    }
    throw 'Partition table lacks an MD5 record.'
}

function Assert-Partition($Rows, [string] $Label, [int] $Offset, [int] $Size, [byte] $Type, [byte] $Sub) {
    $row = $Rows[$Label]
    if (-not $row -or $row.Offset -ne $Offset -or $row.Size -ne $Size -or $row.Type -ne $Type -or $row.Sub -ne $Sub) {
        throw "Unexpected partition $Label"
    }
}

function Assert-NvsLayout($Rows) {
    Assert-Partition $Rows 'nvs' $nvsOffset $nvsSize 1 2
}

function Get-VerifiedImage([string] $Name) {
    $path = Join-Path $firmware $Name
    $entries = @(Get-Content -LiteralPath (Join-Path $firmware 'SHA256SUMS.txt') |
        Where-Object { $_ -match "^[a-fA-F0-9]{64}  $([regex]::Escape($Name))$" })
    if ($entries.Count -ne 1 -or (Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash -ne $entries[0].Substring(0, 64)) {
        throw "Missing or invalid checksum for $path"
    }
    return $path
}

if ($RestoreFlash) {
    $RestoreFlash = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($RestoreFlash)
    Assert-Length $RestoreFlash $flashSize
    $restoreHash = (Get-FileHash -LiteralPath $RestoreFlash).Hash
    if ((Get-Content -LiteralPath "$RestoreFlash.sha256" -Raw).Trim() -ne $restoreHash) {
        throw 'Full backup SHA-256 mismatch.'
    }
    $backupBytes = [IO.File]::ReadAllBytes($RestoreFlash)
    Assert-NvsLayout (Read-PartitionTable ([byte[]]$backupBytes[$tableOffset..($tableOffset + $tableSize - 1)]))
    $write = @('write-flash', '0x0', $RestoreFlash)
} elseif (-not $RestoreNvs) {
    $selector = Join-Path $core 'tools\partitions\boot_app0.bin'
    $images = [ordered]@{
        '0x1000' = (Get-VerifiedImage 'CarCluster.ino.bootloader.bin')
        '0x8000' = (Get-VerifiedImage 'CarCluster.ino.partitions.bin')
        '0xE000' = $selector
        '0x10000' = (Get-VerifiedImage 'CarCluster.ino.bin')
    }
    Assert-Length $images['0x8000'] $tableSize
    Assert-Length $selector 0x2000
    $selectorBytes = [IO.File]::ReadAllBytes($selector)
    $merged = [IO.File]::ReadAllBytes((Get-VerifiedImage 'CarCluster.ino.merged.bin'))
    if ($merged.Length -ne $flashSize -or
        [BitConverter]::ToString($merged, 0xE000, 0x2000) -ne [BitConverter]::ToString($selectorBytes) -or
        [BitConverter]::ToUInt32($selectorBytes, 0) -ne 1 -or
        [BitConverter]::ToUInt32($selectorBytes, 0x1000) -ne 0) {
        throw 'The OTA selector must match the build and select app0 with the second record invalid.'
    }
    $targetBytes = [IO.File]::ReadAllBytes($images['0x8000'])
    $target = Read-PartitionTable $targetBytes
    Assert-NvsLayout $target
    Assert-Partition $target 'otadata' 0xE000 0x2000 1 0
    if ($Baseline) {
        Assert-Partition $target 'app0' 0x10000 0x140000 0 0x10
        Assert-Partition $target 'app1' 0x150000 0x140000 0 0x11
        Assert-Partition $target 'spiffs' 0x290000 0x160000 1 0x82
    } else {
        Assert-Partition $target 'app0' 0x10000 0x1E0000 0 0x10
        Assert-Partition $target 'app1' 0x1F0000 0x1E0000 0 0x11
        Assert-Partition $target 'spiffs' 0x3D0000 0x20000 1 0x82
    }
    Assert-Partition $target 'coredump' 0x3F0000 0x10000 1 3
    if ($target.Count -ne 6) { throw 'Unexpected target partition count.' }
    $appSize = (Get-Item -LiteralPath $images['0x10000']).Length
    if ($appSize -gt $target['app0'].Size -or $appSize -gt $target['app1'].Size -or
        (Get-Item -LiteralPath $images['0x1000']).Length -gt 0x7000) {
        throw 'An image exceeds its flash region.'
    }
    Write-Output "$partitionScheme / $appSize B in an app slot of $($target['app0'].Size) B"
    $write = @('write-flash', '--flash-mode', 'dio', '--flash-freq', '40m', '--flash-size', '4MB')
    foreach ($pair in $images.GetEnumerator()) { $write += $pair.Key, $pair.Value }
} else {
    Assert-Length $NvsBackup $nvsSize
    if ((Get-Content -LiteralPath "$NvsBackup.sha256" -Raw).Trim() -ne (Get-FileHash -LiteralPath $NvsBackup).Hash) {
        throw 'NVS backup SHA-256 mismatch.'
    }
    $write = @('write-flash', '0x9000', $NvsBackup)
}

if ($DryRun) {
    if (-not $RestoreNvs -and -not $RestoreFlash) { Write-Output "Would save verified flash and NVS backups to $fullBackup and $NvsBackup" }
    Invoke-Esptool $write
    return
}

if (-not (Test-Path -LiteralPath $esptool -PathType Leaf)) { throw "esptool not found: $esptool" }
if ($Port -notin [IO.Ports.SerialPort]::GetPortNames()) { throw "$Port is unavailable." }
$probe = Invoke-Esptool @('flash-id')
if ($probe -notmatch '(?im)Detected flash size:\s*4\s*MB\b') { throw 'A 4 MB flash chip is required.' }

if ($RestoreFlash) {
    $flashReadback = Join-Path ([IO.Path]::GetTempPath()) "cc-flash-$([guid]::NewGuid()).bin"
    try {
        Invoke-Esptool $write | Out-Null
        Invoke-Esptool @('read-flash', '0', '0x400000', $flashReadback) | Out-Null
        Assert-Length $flashReadback $flashSize
        if ((Get-FileHash -LiteralPath $flashReadback).Hash -ne $restoreHash) {
            throw 'Full flash readback SHA-256 mismatch.'
        }
        Write-Output 'Full flash restored and verified. Restart the ESP32 manually.'
    } finally {
        Remove-Item -LiteralPath $flashReadback -Force -ErrorAction SilentlyContinue
    }
    return
}

$tableReadback = Join-Path ([IO.Path]::GetTempPath()) "cc-table-$([guid]::NewGuid()).bin"
$nvsReadback = Join-Path ([IO.Path]::GetTempPath()) "cc-nvs-$([guid]::NewGuid()).bin"
try {
    Invoke-Esptool @('read-flash', '0x8000', '0xC00', $tableReadback) | Out-Null
    Assert-Length $tableReadback $tableSize
    $current = Read-PartitionTable ([IO.File]::ReadAllBytes($tableReadback))
    Assert-NvsLayout $current
    if (-not $RestoreNvs) {
        if ((Test-Path -LiteralPath $NvsBackup) -or (Test-Path -LiteralPath $fullBackup) -or
            (Test-Path -LiteralPath "$fullBackup.sha256") -or (Test-Path -LiteralPath "$NvsBackup.sha256")) { throw 'A backup path already exists. Choose a new -NvsBackup.' }
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $NvsBackup) | Out-Null
        Invoke-Esptool @('read-flash', '0', '0x400000', $fullBackup) | Out-Null
        Assert-Length $fullBackup $flashSize
        $original = [IO.File]::ReadAllBytes($fullBackup)
        if ([BitConverter]::ToString($original, $tableOffset, $tableSize) -ne
            [BitConverter]::ToString([IO.File]::ReadAllBytes($tableReadback))) { throw 'Pre-write table reads differ.' }
        [IO.File]::WriteAllBytes($NvsBackup, [byte[]]$original[$nvsOffset..($nvsOffset + $nvsSize - 1)])
        Invoke-Esptool @('read-flash', '0x9000', '0x5000', $nvsReadback) | Out-Null
        Assert-Length $nvsReadback $nvsSize
        if ((Get-FileHash -LiteralPath $NvsBackup).Hash -ne (Get-FileHash -LiteralPath $nvsReadback).Hash) {
            throw 'Pre-write NVS reads differ.'
        }
        (Get-FileHash -LiteralPath $NvsBackup).Hash | Set-Content -Encoding ASCII -LiteralPath "$NvsBackup.sha256"
        (Get-FileHash -LiteralPath $fullBackup).Hash | Set-Content -Encoding ASCII -LiteralPath "$fullBackup.sha256"
        Write-Output "Saved full rollback image $fullBackup and NVS image $NvsBackup"
    }
    Invoke-Esptool $write | Out-Null
    if (-not $RestoreNvs) {
        Invoke-Esptool @('read-flash', '0x8000', '0xC00', $tableReadback) | Out-Null
        Assert-Length $tableReadback $tableSize
        if ([BitConverter]::ToString([IO.File]::ReadAllBytes($tableReadback)) -ne [BitConverter]::ToString($targetBytes)) {
            throw 'The partition table differs from the image after writing.'
        }
    }
    Invoke-Esptool @('read-flash', '0x9000', '0x5000', $nvsReadback) | Out-Null
    Assert-Length $nvsReadback $nvsSize
    if ((Get-FileHash -LiteralPath $nvsBackup).Hash -ne (Get-FileHash -LiteralPath $nvsReadback).Hash) {
        Copy-Item -LiteralPath $nvsReadback -Destination "$nvsBackup.readback-$([guid]::NewGuid()).bin"
        throw 'The NVS SHA-256 differs after writing.'
    }
    Write-Output 'NVS readback verified. Restart the ESP32 manually.'
} finally {
    Remove-Item -LiteralPath $tableReadback, $nvsReadback -Force -ErrorAction SilentlyContinue
}

