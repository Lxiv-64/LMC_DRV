# Switch the LMC board driver binding between LightBurn WinUSB INF and vendor Lmcv2u INF.
# Usage: powershell -NoProfile -File shim\scripts\switch_drv.ps1 -which winusb|vendor
param(
    [ValidateSet('winusb','vendor')] [string]$which = 'winusb',
    [string]$DevCon = 'C:\Users\LXIV_home\AppData\Roaming\DevCon\devcon.exe',
    [string]$WinUsbInf = 'C:\DPS\LMC_JCZ\LMC_DRV\_analysis\vendor\EzCad2Driver\ezcad2.inf',
    [string]$VendorInf = 'C:\DPS\LMC_JCZ\LMC_DRV\_analysis\vendor\X64AMD_LmcV2u\Lmcv2u.inf',
    [string]$Hwid = 'USB\VID_9588&PID_9899'
)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $DevCon)) { throw "devcon.exe not found: $DevCon" }
$inf = if ($which -eq 'winusb') { $WinUsbInf } else { $VendorInf }
$d = Split-Path -Parent $DevCon
if (-not (Get-Command devcon.exe -ErrorAction SilentlyContinue)) { $env:PATH = $d + ';' + $env:PATH }
& $DevCon update $inf $Hwid
Write-Output ('devcon exit=' + $LASTEXITCODE)
Start-Sleep -Seconds 2
Get-PnpDevice -PresentOnly | Where-Object { $_.InstanceId -match 'VID_9588' } | ForEach-Object {
    $s = (Get-PnpDeviceProperty -InstanceId $_.InstanceId -KeyName 'DEVPKEY_Device_Service').Data
    Write-Output ($_.FriendlyName + ' svc=' + $s)
}
