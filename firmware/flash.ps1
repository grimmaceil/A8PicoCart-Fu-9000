<#
.SYNOPSIS
  Flash the cart over USB without its BOOTSEL button: the case stays shut. (Windows; the cart must run this firmware already.)
.EXAMPLE
  .\firmware\flash.ps1                    (the newest .uf2 beside this script)
  .\firmware\flash.ps1 a8_pico_cart.uf2
.NOTES
  The cart out of the Atari, on USB. Ejects the A8-PICOCART drive, so that the cart has written its file table, sends
  B to the cart's serial port, which restarts it as the drive RPI-RP2, copies the UF2 there and waits for the cart to
  come back. The files on the cart stay. A cart started with BOOTSEL held (RPI-RP2 there already) only gets the copy.
#>
param([Parameter(Position = 0)][string]$Uf2)
$ErrorActionPreference = 'Stop'
function Get-Drive($label) { (Get-Volume | Where-Object { $_.FileSystemLabel -eq $label -and $_.DriveLetter } | Select-Object -First 1).DriveLetter }
function Wait-Drive($label, $seconds) { for ($i = 0; $i -lt $seconds * 2 -and -not ($d = Get-Drive $label); $i++) { Start-Sleep -Milliseconds 500 }; $d }

if (-not $Uf2) { $Uf2 = (Get-ChildItem -LiteralPath $PSScriptRoot -Filter *.uf2 | Sort-Object LastWriteTime | Select-Object -Last 1).FullName }
if (-not $Uf2 -or -not (Test-Path -LiteralPath $Uf2 -PathType Leaf) -or $Uf2 -notlike '*.uf2') { Write-Host "No .uf2 file: $Uf2"; exit 1 }
Write-Host "Firmware: $(Split-Path -Leaf $Uf2)"

if (-not ($rp = Get-Drive 'RPI-RP2')) {
  # the cart's serial port, by its USB id (usb_descriptors.c)
  $port = @(Get-CimInstance Win32_PnPEntity -Filter "DeviceID LIKE '%VID_CAFE&PID_4003%' AND Name LIKE '%(COM%'")
  if ($port.Count -ne 1) { Write-Host "$($port.Count) carts on USB, one is needed (or hold BOOTSEL while plugging it in)."; exit 1 }
  $com = $port[0].Name -replace '.*\((COM\d+)\).*', '$1'
  for ($i = 0; $i -lt 3 -and ($d = Get-Drive 'A8-PICOCART'); $i++) {   # (Windows refuses the first now and then)
    (New-Object -ComObject Shell.Application).Namespace(17).ParseName("${d}:").InvokeVerb('Eject'); Start-Sleep 2
  }
  if (Get-Drive 'A8-PICOCART') { Write-Host 'The drive A8-PICOCART is in use: close its windows and files, then run this again.'; exit 1 }
  Write-Host "Restarting the cart on $com ..."
  $p = New-Object System.IO.Ports.SerialPort $com, 115200
  $p.DtrEnable = $true; $p.Open(); $p.Write('B'); Start-Sleep -Milliseconds 300
  try { $p.Close() } catch {}   # (the port is gone with the restart)
  if (-not ($rp = Wait-Drive 'RPI-RP2' 20)) { Write-Host 'The drive RPI-RP2 did not come: unplug the cart, hold BOOTSEL, plug it in, run this again.'; exit 1 }
}
Write-Host "Copying to ${rp}: ..."
Copy-Item -LiteralPath $Uf2 -Destination "${rp}:\fw.uf2"
if (-not ($d = Wait-Drive 'A8-PICOCART' 30)) { Write-Host 'Copied, but the drive A8-PICOCART did not come back: unplug the cart and plug it in again.'; exit 1 }
Write-Host "Done: the cart is back as ${d}: Eject it before unplugging."
