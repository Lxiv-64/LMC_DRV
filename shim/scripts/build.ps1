# Build LMCMIO.dll (WinUSB shim) + test tools with MinGW-w64 i686 (32-bit).
# Usage:  powershell -NoProfile -File shim\scripts\build.ps1 [-Gcc <path to gcc.exe>]
#           [-VendorSys <x86 Lmcv2u.sys>] [-WithoutFirmware] [-AllowEepromWrites]
param(
    [string]$Gcc = 'c:\msys64\mingw32\bin\gcc.exe',
    [string]$VendorSys = '',
    [switch]$WithoutFirmware,
    [switch]$AllowEepromWrites
)
$ErrorActionPreference = 'Stop'
$scripts = Split-Path -Parent $MyInvocation.MyCommand.Path
$shim    = Split-Path -Parent $scripts
$src     = Join-Path $shim 'src'
$tools   = Join-Path $shim 'tools'
$dist    = Join-Path $shim 'dist'
$out     = Join-Path $shim 'build'
New-Item -ItemType Directory -Force -Path $dist, $out | Out-Null
if (-not (Test-Path -LiteralPath $Gcc)) { throw "gcc not found: $Gcc (need MinGW-w64 i686, e.g. C:\msys64\mingw32)" }
$env:PATH = (Split-Path -Parent $Gcc) + ';' + $env:PATH

# firmware_blob.h is generated locally from the vendor x86 Lmcv2u.sys and is not tracked (proprietary data).
# With -WithoutFirmware the DLL is built without vendor firmware data (loader upload disabled).
$fwHeader = Join-Path $src 'firmware_blob.h'
if ($WithoutFirmware) {
    Write-Output '--- building WITHOUT vendor firmware blob (loader upload disabled) ---'
} elseif (-not (Test-Path -LiteralPath $fwHeader)) {
    Write-Output '--- generating firmware_blob.h from vendor driver ---'
    if ($VendorSys) {
        & (Join-Path $scripts 'extract_fw.ps1') -Sys $VendorSys -Out $fwHeader
    } else {
        & (Join-Path $scripts 'extract_fw.ps1') -Out $fwHeader
    }
    if (-not (Test-Path -LiteralPath $fwHeader)) {
        throw "firmware_blob.h missing. Pass -VendorSys <x86 Lmcv2u.sys> (from the EzCad2 driver package) or copy your locally generated header, or use -WithoutFirmware."
    }
}

$common = @('shim_usb.c','shim_cmds.c','api_cmd.c','api_wrap.c','api_misc.c') | ForEach-Object { Join-Path $src $_ }
$flags  = @('-O2','-Wall','-I'+$src)
if ($WithoutFirmware) { $flags += '-DLMC_WITH_FIRMWARE=0' }
if ($AllowEepromWrites) { $flags += '-DLMC_ALLOW_EEPROM_WRITES=1' }

Write-Output '--- LMCMIO.dll ---'
& $Gcc @flags -shared -o (Join-Path $out 'LMCMIO.dll') @common (Join-Path $src 'LMCMIO.def') -lsetupapi -luser32
if ($LASTEXITCODE -ne 0) { throw "gcc failed for DLL ($LASTEXITCODE)" }
if (-not $WithoutFirmware) {
    Copy-Item -LiteralPath (Join-Path $out 'LMCMIO.dll') -Destination (Join-Path $dist 'LMCMIO.dll') -Force
    Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $dist 'LMCMIO.dll') |
        ForEach-Object { $_.Hash + '  LMCMIO.dll' } |
        Out-File -Encoding ascii (Join-Path $dist 'SHA256SUMS.txt')
} else {
    Write-Output 'note: shim\dist not updated for a no-firmware build (artefact is in shim\build)'
}

Write-Output '--- miotest.exe ---'
& $Gcc @flags -o (Join-Path $out 'miotest.exe') (Join-Path $tools 'miotest.c') @common -lsetupapi -luser32
if ($LASTEXITCODE -ne 0) { throw "gcc failed for miotest.exe ($LASTEXITCODE)" }

Write-Output '--- miotest_dll.exe ---'
& $Gcc @flags -o (Join-Path $out 'miotest_dll.exe') (Join-Path $tools 'miotest_dll.c')
if ($LASTEXITCODE -ne 0) { throw "gcc failed for miotest_dll.exe ($LASTEXITCODE)" }

Get-ChildItem -LiteralPath $out | ForEach-Object { Write-Output ('built: ' + $_.Name + ' (' + $_.Length + ' bytes)') }
