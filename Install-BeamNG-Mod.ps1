param(
    [string] $ModsDirectory = 'D:\software\beamngfile\current\mods',
    # Only rebuild the verified zip, do not touch the game installation.
    [switch] $PackageOnly,
    [ValidateSet('CCE3', 'CCE4')]
    [string] $Protocol = 'CCE3'
)

$ErrorActionPreference = 'Stop'
$source = Join-Path $PSScriptRoot 'beamng-mod'
$archive = Join-Path $PSScriptRoot 'beamng-mod\carcluster_9291408.zip'

if ($Protocol -eq 'CCE4') { $archive = Join-Path $source 'carcluster_9291408-cce4.zip' }

if (-not $PackageOnly -and !(Test-Path -LiteralPath $ModsDirectory -PathType Container)) {
    throw "BeamNG mods directory is missing: $ModsDirectory"
}

# BeamNG indexes mounted ZIPs. Replacing a mounted archive can leave the
# previous file lengths cached and turn the next Lua module load into a partial read.
if (-not $PackageOnly -and (Get-Process -Name 'BeamNG.drive','BeamNG.drive.x64' -ErrorAction SilentlyContinue)) {
    throw 'Close BeamNG.drive before installing the mod. -PackageOnly can run while the game is open.'
}

@'
import sys
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

source, archive, revision = sys.argv[1:]
entries = (
    "lua/vehicle/protocols/carcluster_9291408.lua",
    "lua/vehicle/carcluster_openings.lua",
)
files = {entry: (Path(source) / entry).read_bytes() for entry in entries}
if revision == "CCE4":
    switch = b"local useCCE4 = false"
    if files[entries[0]].count(switch) != 1:
        raise RuntimeError("Missing protocol selection")
    files[entries[0]] = files[entries[0]].replace(switch, b"local useCCE4 = true")
with ZipFile(archive, "w") as package:
    for entry, data in files.items():
        package.writestr(ZipInfo(entry), data, compress_type=ZIP_DEFLATED)
with ZipFile(archive) as package:
    if package.namelist() != list(entries) or any(package.read(entry) != data for entry, data in files.items()):
        raise RuntimeError("Mod archive verification failed")
'@ | python - $source $archive $Protocol

if ($LASTEXITCODE -ne 0) { throw 'Failed to package the BeamNG mod.' }
if ($PackageOnly) {
    Write-Output "Packaged $archive"
    return
}
$target = Join-Path $ModsDirectory 'carcluster_9291408.zip'
Copy-Item -LiteralPath $archive -Destination $target -Force
if ((Get-FileHash -LiteralPath $archive).Hash -ne (Get-FileHash -LiteralPath $target).Hash) {
    throw 'The installed BeamNG mod differs from the verified package.'
}
Write-Output "Installed $target"
