# run.ps1 step ...   a step: "MHz-label|vco div1 vsel pads flashdiv delay ms". From the cart's own firmware, the USB loader or the test
# itself; every answer goes to results.txt at once; a hang: the loader comes back by itself and the test is loaded again
# A step with a third part, "|FILE", FILE from games.py: that game in the player of -Uf2 (sms.uf2, gb.uf2, vcs.uf2), its pictures and sound against the PC's
param([string[]]$Steps, [switch]$Reload, [string]$Uf2 = "$(Split-Path $MyInvocation.MyCommand.Path)\margin.uf2")
$d = Split-Path $MyInvocation.MyCommand.Path; $log = "$d\results.txt"
function Say($t) { "$(Get-Date -Format HH:mm:ss) $t" | Tee-Object -FilePath $log -Append }
function Find-Port { $e = Get-CimInstance Win32_PnPEntity -Filter "Name LIKE '%(COM%' AND (DeviceID LIKE '%VID_CAFE%' OR DeviceID LIKE '%VID_2E8A%')" | Select-Object -First 1; if ($e -and $e.Name -match '\((COM\d+)\)') { [pscustomobject]@{ Port = $matches[1]; Cart = $e.DeviceID -match 'VID_CAFE' } } }
function Find-Loader { Get-Volume | Where-Object { $_.FileSystemLabel -eq 'RPI-RP2' -and $_.DriveLetter } | Select-Object -First 1 }
function Open-Port($n) { $p = New-Object System.IO.Ports.SerialPort $n, 115200; $p.DtrEnable = $true; $p.NewLine = "`n"; $p.Open(); $p }
function Start-Margin {
	$f = Find-Port
	if ($f -and $f.Cart) {
		$v = Get-Volume | Where-Object { $_.FileSystemLabel -eq 'A8-PICOCART' -and $_.DriveLetter } | Select-Object -First 1
		if ($v) { (New-Object -ComObject Shell.Application).Namespace(17).ParseName("$($v.DriveLetter):").InvokeVerb('Eject'); Start-Sleep 2 }
		$p = Open-Port $f.Port; $p.Write('B'); Start-Sleep -Milliseconds 300; try { $p.Close() } catch {}; $f = $null
	}
	if (-not $f) {
		for ($i = 0; $i -lt 40 -and -not ($r = Find-Loader); $i++) { Start-Sleep -Milliseconds 400 }
		if (-not $r) { Say 'no Pico on USB'; return $null }
		Copy-Item $Uf2 "$($r.DriveLetter):\margin.uf2"
		for ($i = 0; $i -lt 40; $i++) { Start-Sleep -Milliseconds 400; $f = Find-Port; if ($f -and -not $f.Cart) { break }; $f = $null }
		if (-not $f) { Say 'the test did not come up'; return $null }
	}
	$p = Open-Port $f.Port; $p.ReadTimeout = 4000; Start-Sleep -Milliseconds 300; $p.Write("`n?`n"); do { $l = $p.ReadLine().Trim() } while ($l -notmatch '^margin2'); [void](Say $l); $p
}
if ($Reload) { $f = Find-Port; if ($f -and -not $f.Cart) { $p = Open-Port $f.Port; $p.Write("`nq`n"); Start-Sleep -Milliseconds 300; try { $p.Close() } catch {}; for ($i = 0; $i -lt 30; $i++) { Start-Sleep -Milliseconds 500; $f = Find-Port; if ($f -and $f.Cart) { break } }; Start-Sleep 2 } }
$p = Start-Margin; if (-not $p) { exit 1 }
foreach ($s in $Steps) {
	$name, $a, $g = $s.Split('|'); $p.ReadTimeout = if ($g) { 60000 } else { [int]($a.Split(' ')[6]) + 3000 }
	try {
		if ($g) { $t = [IO.File]::ReadAllText($g); $w = $t.Split("`n")[0].Split(' '); foreach ($l in $t.Split("`n")[1..9999]) { if ($l) { $p.Write("$l`n") } }; $f = $p.ReadLine().Trim(); if ($f -notmatch '^found (\d+) of \1$') { Say "$name : $f"; continue } }
		$p.Write("$a`n"); $r = $p.ReadLine().Trim(); if ($g) { $r = $(if ($r -match "^done ok.*pictures $($w[1]), sound $($w[2]),.* after 0$") { 'SAME ' } else { "WRONG, want $($w[1]) $($w[2]): " }) + $r }; Say "$name : $r"
	}
	catch { $e = $_.Exception.InnerException.GetType().Name; try { $p.Close() } catch {}; $how = 'nothing on USB'; for ($i = 0; $i -lt 30; $i++) { if (Find-Loader) { $how = 'hung (the watchdog)'; break }; $g = Find-Port; if ($g -and $g.Cart) { $how = 'RESET ITSELF (the cart firmware came up)'; break }; Start-Sleep -Milliseconds 400 }; Say "$name : HUNG $e, $how"; $p = Start-Margin; if (-not $p) { exit 2 } }
}
try { $p.Close() } catch {}
