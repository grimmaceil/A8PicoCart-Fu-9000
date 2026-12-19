<#
.SYNOPSIS
  Turn a video clip into an .A8V for the A8PicoCart Fu 9000's video player.
.EXAMPLE
  .\tools\a8video\convert.ps1 CLIP.mp4
  .\tools\a8video\convert.ps1 CLIP.mp4 -Start 5 -End 20 -Out MYCLIP.A8V -Preview
  .\tools\a8video\convert.ps1 CLIP.mp4 -Grey        (black and white, 16 greys at twice the rows: the sharpest picture)
  .\tools\a8video\convert.ps1 CLIP.mp4 -Standard pal (for a PAL Atari: its colours, sound rate, 25 a second)
.NOTES
  First run: installs numpy and opencv-python for your user (pip --user) if
  they aren't there. No .venv on Windows: COMODO's VirusScope flags PowerShell
  starting a venv's own python.exe as a trojan (measured 2026-12-18; the
  system Python, bash or a .bat starting the venv were not flagged). Needs Python 3 (python.org or
  "winget install Python.Python.3.12"). ffmpeg is optional, for the clip's
  sound: "winget install Gyan.FFmpeg". Other options go to a8video.py as they
  are (-Smooth N for the colour smoothing, default 1, 0 = off; --audio SOUND.wav, --palette ALTIRRA.pal, --ffmpeg PATH:
  these after the clip, or PowerShell takes the first for the clip).
#>
param(
  [Parameter(Mandatory = $true, Position = 0)][string]$Clip,
  [double]$Start,
  [double]$End,
  [string]$Out,
  [switch]$Preview,
  [switch]$Grey,
  [double]$Smooth,
  [ValidateSet('ntsc', 'pal')][string]$Standard,
  [Parameter(ValueFromRemainingArguments = $true)][string[]]$Rest
)
$ErrorActionPreference = 'Continue'   # (Windows PowerShell 5.1 turns a native command's stderr into errors under 'Stop')
$here = Split-Path -Parent $MyInvocation.MyCommand.Path

if (-not (Test-Path -LiteralPath $Clip)) { Write-Host "$Clip : no such file"; exit 1 }
$Clip = (Resolve-Path -LiteralPath $Clip).Path

# Python 3: the first of py -3, python, python3 that says it is 3.x ($py: the command, $pa: its first arguments)
$py = $null; $pa = @()
foreach ($c in @('py -3', 'python', 'python3')) {
  $parts = $c.Split(' ')
  $exe = Get-Command $parts[0] -ErrorAction SilentlyContinue
  if (-not $exe) { continue }
  $a = @($parts | Select-Object -Skip 1)
  $v = "$(& $exe.Source @a --version 2>&1)"
  if ($LASTEXITCODE -eq 0 -and $v -match '^Python 3\.') { $py = $exe.Source; $pa = $a; break }
}
if (-not $py) {
  Write-Host 'Python 3 is needed: https://www.python.org/downloads/ (or: winget install Python.Python.3.12)'
  exit 1
}
# numpy, OpenCV and ffmpeg (on PATH, in $A8V_FFMPEG or winget's install): a8video.py --check, a file and no
# `python -c` (COMODO flags PowerShell running inline Python): exit 3 without the packages, else ffmpeg's path
$a8v = Join-Path $here 'a8video.py'
$ff = & $py @pa $a8v --check
if ($LASTEXITCODE -eq 3) {
  Write-Host 'Installing numpy and opencv-python for your user (first run only) ...'
  & $py @pa -m pip install --user --disable-pip-version-check -q numpy opencv-python
  if ($LASTEXITCODE -ne 0) { Write-Host "pip could not install numpy and opencv-python"; exit 1 }
  $ff = & $py @pa $a8v --check
}
if (-not $ff) {
  Write-Host 'ffmpeg not found: the video will be silent. To get the sound: winget install Gyan.FFmpeg'
  Write-Host '(then run this again; no need to restart if you open a new terminal)'
}

# the output name: the clip's, in capitals, letters and digits, 27 characters at most
if (-not $Out) {
  $stem = [IO.Path]::GetFileNameWithoutExtension($Clip).ToUpper() -replace '[^A-Z0-9_-]+', ' '
  $stem = ($stem -replace ' +', ' ').Trim(' _-')
  if (-not $stem) { $stem = 'VIDEO' }
  if ($stem.Length -gt 27) { $stem = $stem.Substring(0, 27).TrimEnd(' _-') }
  $Out = "$stem.A8V"
}
if (-not $Out.ToUpper().EndsWith('.A8V')) { $Out += '.A8V' }

$args2 = $pa + @($a8v, $Clip, '-o', $Out)
if ($PSBoundParameters.ContainsKey('Start')) { $args2 += @('--start', $Start) }
if ($PSBoundParameters.ContainsKey('End')) { $args2 += @('--end', $End) }
if ($Preview) { $args2 += '--preview' }
if ($Grey) { $args2 += '--grey' }
if ($PSBoundParameters.ContainsKey('Smooth')) { $args2 += @('--smooth', $Smooth) }
if ($Standard) { $args2 += @('--standard', $Standard.ToLower()) }   # (ValidateSet takes PAL too; a8video.py only pal)
if ($Rest) { $args2 += $Rest }
Write-Host 'Converting (about 0.1 second a picture: a minute of 30 fps video takes 2 to 3 minutes; the first run makes the colour table, 15 to 40 seconds) ...'
& $py @args2
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$full = (Resolve-Path -LiteralPath $Out).Path
Write-Host ''
Write-Host "Done: $full"
Write-Host "Copy it to the cart's drive (A8-PICOCART), eject the drive, then pick it in the Atari's menu."
