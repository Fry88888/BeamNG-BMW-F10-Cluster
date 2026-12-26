param(
    [Parameter(Mandatory = $true, ParameterSetName = 'Provision')]
    [ValidatePattern('^COM[1-9][0-9]*$')]
    [string] $ProvisionPort,

    [Parameter(Mandatory = $true, ParameterSetName = 'Upload')]
    [System.Net.IPAddress] $Address,

    [switch] $LocalCredential,

    [Parameter(ParameterSetName = 'Upload')]
    [switch] $MigratedLayout
)

. (Join-Path $PSScriptRoot 'Arduino-Local.ps1')

if ($PSCmdlet.ParameterSetName -eq 'Upload') {
    if ($Address.AddressFamily -ne [Net.Sockets.AddressFamily]::InterNetwork) { throw 'OTA requires an IPv4 address.' }
    $otaTool = Join-Path $toolchain 'data/packages/esp32/hardware/esp32/3.3.4/tools/espota.py'
    if (-not (Test-Path -LiteralPath $otaTool -PathType Leaf)) { throw 'The project-local ESP32 OTA utility is missing.' }
    $daily = Join-Path $PSScriptRoot 'firmware-daily'
    $image = Join-Path $daily 'CarCluster.ino.bin'
    $sums = Get-Content -LiteralPath (Join-Path $daily 'SHA256SUMS.txt')
    $entry = @($sums | Where-Object { $_ -match '  CarCluster\.ino\.bin$' })
    if ($entry.Count -ne 1 -or (Get-FileHash -LiteralPath $image -Algorithm SHA256).Hash -ne ($entry[0] -split '\s+')[0]) {
        throw 'Checksum verification failed. Build the Daily firmware first.'
    }

    # The device chooses the inactive slot and enforces its capacity.
    $slot = if ($MigratedLayout) { 0x1E0000 } else { 0x140000 }
    $imageSize = (Get-Item -LiteralPath $image).Length
    if ($imageSize -gt $slot) {
        throw "The image is $imageSize bytes, beyond the selected $slot byte slot. Use -MigratedLayout after verified USB migration."
    }
}

$credentialPath = Join-Path $toolchain 'esp32-ota.dpapi'
if ($LocalCredential -and $PSCmdlet.ParameterSetName -eq 'Provision') {
    if (Test-Path -LiteralPath $credentialPath) {
        $secret = Get-Content -LiteralPath $credentialPath -Raw | ConvertTo-SecureString
    } else {
        $random = [Security.Cryptography.RandomNumberGenerator]::Create()
        try {
            $bytes = New-Object byte[] 24
            $random.GetBytes($bytes)
            $secret = ConvertTo-SecureString ([Convert]::ToBase64String($bytes)) -AsPlainText -Force
        } finally {
            $random.Dispose()
        }
        $secret | ConvertFrom-SecureString | Set-Content -LiteralPath $credentialPath -Encoding ASCII -NoNewline
    }
} elseif ($LocalCredential) {
    if (!(Test-Path -LiteralPath $credentialPath -PathType Leaf)) {
        throw 'No saved OTA credential. Run the USB provisioning command with -LocalCredential first.'
    }
    $secret = Get-Content -LiteralPath $credentialPath -Raw | ConvertTo-SecureString
} else {
    $secret = Read-Host 'ESP32 OTA password (at least 16 characters)' -AsSecureString
}
$password = [System.Net.NetworkCredential]::new('', $secret).Password
if ($password.Length -lt 16) { throw 'Use an OTA password of at least 16 characters.' }

if ($PSCmdlet.ParameterSetName -eq 'Provision') {
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $hash = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($password))).Replace('-', '').ToLowerInvariant()
    } finally {
        $sha.Dispose()
    }
    $serial = [IO.Ports.SerialPort]::new($ProvisionPort, 921600)
    $serial.ReadTimeout = 500
    try {
        $serial.Open()
        $serial.WriteLine('')
        $serial.WriteLine((@{benchOtaHash = $hash} | ConvertTo-Json -Compress))
        $deadline = [DateTime]::UtcNow.AddSeconds(10)
        while ([DateTime]::UtcNow -lt $deadline) {
            try { $line = $serial.ReadLine().Trim() } catch [TimeoutException] { continue }
            if ($line -eq 'OTA CONFIG OK') {
                Write-Host 'OTA credential saved.'
                return
            }
            if ($line -eq 'OTA CONFIG ERROR') { break }
        }
        throw 'ESP32 did not confirm provisioning. Verify the new Daily firmware is running and close the serial monitor.'
    } finally {
        $serial.Dispose()
    }
}

# Pass the password on stdin so it is absent from the Python process arguments.
$OutputEncoding = [Text.UTF8Encoding]::new($false)
$upload = Join-Path $PSScriptRoot 'firmware-extension/upload_ota.py'
$password | & python $upload $otaTool $Address.IPAddressToString $image
if ($LASTEXITCODE -ne 0) { throw "ESP32 OTA update failed (exit code $LASTEXITCODE)." }
