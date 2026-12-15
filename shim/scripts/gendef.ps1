# Regenerate shim\src\LMCMIO.def from a vendor LMCMIO.dll export table.
# Usage: powershell -NoProfile -File shim\scripts\gendef.ps1 -Dll <path> [-Out <path>] [-Objdump <path>]
param(
    [Parameter(Mandatory=$true)] [string]$Dll,
    [string]$Out = '',
    [string]$Objdump = 'c:\msys64\mingw32\bin\objdump.exe'
)
$ErrorActionPreference = 'Stop'
$scripts = Split-Path -Parent $MyInvocation.MyCommand.Path
$shim = Split-Path -Parent $scripts
if (-not $Out) { $Out = Join-Path $shim 'src\LMCMIO.def' }
if (-not (Test-Path -LiteralPath $Dll)) { throw "DLL not found: $Dll" }
if (-not (Test-Path -LiteralPath $Objdump)) { throw "objdump not found: $Objdump" }
$lines = & $Objdump -p $Dll
$names = New-Object System.Collections.Generic.List[string]
foreach ($l in $lines) {
    if ($l -match '\?MIO_[A-Za-z0-9_]+@@[^ \r\n]+') {
        if ($names -notcontains $Matches[0]) { $names.Add($Matches[0]) }
    }
}
$def = New-Object System.Collections.Generic.List[string]
$def.Add('LIBRARY LMCMIO.dll')
$def.Add('EXPORTS')
foreach ($n in $names) {
    if ($n -match '\?MIO_([A-Za-z0-9_]+)@@') {
        $short = $Matches[1]
        $target = 'shim_MIO_' + $short
        if ($n -eq '?MIO_Close@@YAXXZ') { $target = 'shim_MIO_CloseNone' }
        $def.Add($n + ' = ' + $target)
    }
}
$def | Out-File -Encoding ascii $Out
Write-Output ("wrote " + $def.Count + " lines (" + $names.Count + " exports) to " + $Out)
