$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$testRoot = Join-Path ([IO.Path]::GetTempPath()) "cc-flash-test-$([guid]::NewGuid())"
New-Item -ItemType Directory -Path $testRoot | Out-Null
$raw = [IO.File]::ReadAllText((Join-Path $root 'Migrate-Partition.ps1'))
$raw = $raw.Replace('$PSScriptRoot', "'" + $root.Replace("'", "''") + "'")
$native = '$output = & $esptool @arguments'
$checkPort = 'if ($Port -notin [IO.Ports.SerialPort]::GetPortNames()) { throw "$Port is unavailable." }'
if (-not $raw.Contains($native) -or -not $raw.Contains($checkPort)) { throw 'Mock points changed. No script executed.' }
$raw = $raw.Replace($native, '$output = Invoke-Mock $Command; $LASTEXITCODE = 0').Replace($checkPort, '')
if ($raw.Contains('& $esptool') -or $raw.Contains('SerialPort]')) { throw 'Hardware call in test script.' }
$migrate = [ScriptBlock]::Create($raw)
$state = @{ Flash = $null; Writes = 0; Calls = 0; Fault = ''; FullRead = $false; Backup = '' }

function Invoke-Mock([string[]]$Command) {
    $state.Calls++
    switch ($Command[0]) {
        'flash-id' { 'Detected flash size: 4MB' }
        'read-flash' {
            $at = [Convert]::ToInt32($Command[1], 16)
            $count = [Convert]::ToInt32($Command[2], 16)
            if ($count -eq 0x400000 -and $state.Fault -eq 'backup') { throw 'Injected backup failure' }
            [byte[]]$content = New-Object byte[] $count
            [Array]::Copy($state.Flash, $at, $content, 0, $count)
            if ($state.Writes -gt 0 -and $state.Fault -eq 'readback' -and $at -eq 0x9000) {
                $content[0] = $content[0] -bxor 1
            }
            [IO.File]::WriteAllBytes($Command[3], $content)
            if ($count -eq 0x400000) { $state.FullRead = $true }
        }
        'write-flash' {
            if ($state.Writes -eq 0 -and $Command.Count -gt 3 -and
                (-not $state.FullRead -or -not (Test-Path -LiteralPath "$($state.Backup).flash-4MB.bin.sha256"))) {
                throw 'Attempted migration before durable backup'
            }
            $state.Writes++
            $first = if ($Command[1] -eq '--flash-mode') { 7 } else { 1 }
            for ($i = $first; $i -lt $Command.Count; $i += 2) {
                $at = [Convert]::ToInt32($Command[$i], 16)
                $image = [IO.File]::ReadAllBytes($Command[$i + 1])
                [Array]::Copy($image, 0, $state.Flash, $at, $image.Length)
            }
        }
        default { throw "Unexpected command $($Command[0])" }
    }
}

function Initialize-Mock([string]$Name, [string]$Fault = '') {
    $state.Flash = [IO.File]::ReadAllBytes((Join-Path $root 'backup/2026-12-08-baseline/firmware-daily/CarCluster.ino.merged.bin'))
    $state.Flash[0x9000] = 0xAC
    $state.Writes = 0
    $state.Calls = 0
    $state.Fault = $Fault
    $state.FullRead = $false
    $state.Backup = Join-Path $testRoot "$Name.bin"
}

function Expect-Failure([scriptblock]$Action, [string]$Pattern) {
    try { & $Action | Out-Null }
    catch { if ($_ -match $Pattern) { return }; throw }
    throw "Expected failure matching $Pattern"
}

try {
    Initialize-Mock 'dry'
    & $migrate -Port COM99 -DryRun -NvsBackup $state.Backup | Out-Null
    if ($state.Calls -or (Test-Path -LiteralPath $state.Backup)) { throw 'DryRun accessed the mock.' }

    Initialize-Mock 'bad-table'
    $state.Flash[0x80D0] = $state.Flash[0x80D0] -bxor 1
    Expect-Failure { & $migrate -Port COM99 -NvsBackup $state.Backup } 'MD5 mismatch'
    if ($state.Writes) { throw 'Write after bad MD5.' }

    Initialize-Mock 'bad-backup' 'backup'
    Expect-Failure { & $migrate -Port COM99 -NvsBackup $state.Backup } 'Injected backup failure'
    if ($state.Writes) { throw 'Write after failed backup.' }

    Initialize-Mock 'mismatch' 'readback'
    Expect-Failure { & $migrate -Port COM99 -NvsBackup $state.Backup } 'differs after writing'
    if ($state.Writes -ne 1 -or -not (Test-Path -LiteralPath $state.Backup)) { throw 'Readback failure lost the backup.' }

    Initialize-Mock 'normal'
    & $migrate -Port COM99 -NvsBackup $state.Backup | Out-Null
    if ($state.Writes -ne 1 -or $state.Flash[0x9000] -ne 0xAC) { throw 'Migration failed.' }
    $state.Flash[0x9000] = 0
    & $migrate -Port COM99 -RestoreNvs -NvsBackup $state.Backup | Out-Null
    if ($state.Flash[0x9000] -ne 0xAC) { throw 'NVS restore failed.' }
    $state.Flash[0x8000] = 0xFF
    & $migrate -Port COM99 -RestoreFlash "$($state.Backup).flash-4MB.bin" | Out-Null
    if ($state.Flash[0x8000] -ne 0xAA -or $state.Flash[0x9000] -ne 0xAC) { throw 'Full restore failed.' }

    Initialize-Mock 'baseline'
    & $migrate -Port COM99 -Baseline -NvsBackup $state.Backup | Out-Null
    if ($state.Writes -ne 1) { throw 'Baseline restore failed.' }
    Write-Output 'PASS: offline DryRun, partition MD5, backup abort, readback mismatch, NVS restore, full restore and baseline'
} finally {
    $resolved = (Resolve-Path -LiteralPath $testRoot).Path
    if ($resolved -eq $testRoot -and (Split-Path -Leaf $resolved) -match '^cc-flash-test-[a-f0-9-]{36}$') {
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}

