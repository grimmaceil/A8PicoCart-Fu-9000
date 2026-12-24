# run.ps1 step ...   a step: "MHz-label|vco div1 vsel pads flashdiv delay ms". From the cart's own firmware, the USB loader or the test
# itself; every answer goes to results.txt at once; a hang: the loader comes back by itself and the test is loaded again
param([string[]]$Steps, [switch]$Reload)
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
		Copy-Item "$d\margin.uf2" "$($r.DriveLetter):\margin.uf2"
		for ($i = 0; $i -lt 40; $i++) { Start-Sleep -Milliseconds 400; $f = Find-Port; if ($f -and -not $f.Cart) { break }; $f = $null }
		if (-not $f) { Say 'the test did not come up'; return $null }
	}
	$p = Open-Port $f.Port; $p.ReadTimeout = 4000; Start-Sleep -Milliseconds 300; $p.Write("`n?`n"); do { $l = $p.ReadLine().Trim() } while ($l -notmatch '^margin2'); [void](Say $l); $p
}
if ($Reload) { $f = Find-Port; if ($f -and -not $f.Cart) { $p = Open-Port $f.Port; $p.Write("`nq`n"); Start-Sleep -Milliseconds 300; try { $p.Close() } catch {}; for ($i = 0; $i -lt 30; $i++) { Start-Sleep -Milliseconds 500; $f = Find-Port; if ($f -and $f.Cart) { break } }; Start-Sleep 2 } }
$p = Start-Margin; if (-not $p) { exit 1 }
foreach ($s in $Steps) {
	$name, $a = $s.Split('|'); $p.ReadTimeout = [int]($a.Split(' ')[6]) + 3000
	try { $p.Write("$a`n"); Say "$name : $($p.ReadLine().Trim())" }
	catch { $e = $_.Exception.InnerException.GetType().Name; try { $p.Close() } catch {}; $how = 'nothing on USB'; for ($i = 0; $i -lt 30; $i++) { if (Find-Loader) { $how = 'hung (the watchdog)'; break }; $g = Find-Port; if ($g -and $g.Cart) { $how = 'RESET ITSELF (the cart firmware came up)'; break }; Start-Sleep -Milliseconds 400 }; Say "$name : HUNG $e, $how"; $p = Start-Margin; if (-not $p) { exit 2 } }
}
try { $p.Close() } catch {}
