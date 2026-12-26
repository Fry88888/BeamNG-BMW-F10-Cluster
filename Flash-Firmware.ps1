param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^COM[1-9][0-9]*$')]
    [string] $Port,

    [ValidateSet('Daily', 'Diagnostic', 'Original')]
    [string] $Variant = 'Daily',

    [string] $NvsBackup,
    [switch] $DryRun
)

$ErrorActionPreference = 'Stop'
# USB uploads also replace the partition table. Use the verified backup path.
& (Join-Path $PSScriptRoot 'Migrate-Partition.ps1') @PSBoundParameters
