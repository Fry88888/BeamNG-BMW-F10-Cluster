
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$raw = [IO.File]::ReadAllText((Join-Path $root 'Update-Firmware.ps1'))
$call = '$password | & python $upload $otaTool $Address.IPAddressToString $image'
if (-not $raw.Contains($call)) { throw 'OTA mock point changed. No script executed.' }
$raw = $raw.Replace('$PSScriptRoot', "'" + $root.Replace("'", "''") + "'")
$raw = $raw.Replace($call, 'Invoke-MockUpload $password $Address.IPAddressToString $image')
if ($raw.Contains('& python')) { throw 'Unexpected native upload path.' }
$script = [ScriptBlock]::Create($raw)
$state = @{ Uploaded = 0; Prompted = 0 }
function Read-Host([string]$Prompt, [switch]$AsSecureString) {
    $state.Prompted++
    return (ConvertTo-SecureString 'test-only-ota-password' -AsPlainText -Force)
}
function Invoke-MockUpload([string]$Secret, [string]$Address, [string]$Image) {
    if ($Secret -ne 'test-only-ota-password' -or $Address -ne '192.0.2.1' -or $Image -notlike '*firmware-daily*') {
        throw 'Unexpected simulated OTA call.'
    }
    $state.Uploaded++
    $global:LASTEXITCODE = 0
}
try {
    & $script -Address 192.0.2.1
    throw 'Expected legacy size gate to reject the current image.'
} catch {
    if ($_ -notmatch 'beyond the selected') { throw }
}
if ($state.Uploaded -or $state.Prompted) { throw 'Rejected upload accessed a credential or client.' }
& $script -Address 192.0.2.1 -MigratedLayout
if ($state.Uploaded -ne 1 -or $state.Prompted -ne 1) { throw 'Migrated upload did not reach mock.' }
Write-Output 'PASS: oversized legacy OTA rejected; migrated layout accepts verified image'

