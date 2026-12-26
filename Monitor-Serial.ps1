param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^COM[1-9][0-9]*$')]
    [string] $Port
)

. (Join-Path $PSScriptRoot 'Arduino-Local.ps1')

& $arduinoCli.FullName monitor --port $Port --config baudrate=921600,dtr=off,rts=off
if ($LASTEXITCODE -ne 0) {
    throw "Serial monitor exited with code $LASTEXITCODE."
}
