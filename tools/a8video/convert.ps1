<#
.SYNOPSIS
  Turn a video clip into an .A8V for the A8PicoCart Fu 9000's video player.
.EXAMPLE
  .\tools\a8video\convert.ps1 CLIP.mp4
  .\tools\a8video\convert.ps1 CLIP.mp4 -Start 5 -End 20 -Out MYCLIP.A8V -Preview
  .\tools\a8video\convert.ps1 CLIP.mp4 -Grey        (black and white: the cleanest picture)
  .\tools\a8video\convert.ps1 CLIP.mp4 -Standard pal (for a PAL Atari: its colours, sound rate, 25 a second)
.NOTES
  First run: makes a Python environment in tools\a8video\.venv and installs
  numpy and opencv-python into it. Needs Python 3 (python.org or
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
$venv = Join-Path $here '.venv'
$py = Join-Path $venv 'Scripts\python.exe'

if (-not (Test-Path -LiteralPath $Clip)) { Write-Host "$Clip : no such file"; exit 1 }
$Clip = (Resolve-Path -LiteralPath $Clip).Path

# Python 3 and the venv
if (-not (Test-Path $py)) {
  $sys = $null
  foreach ($c in @('py -3', 'python', 'python3')) {
    $parts = $c.Split(' ')
    $exe = Get-Command $parts[0] -ErrorAction SilentlyContinue
    if (-not $exe) { continue }
    $v = & $exe.Source @($parts | Select-Object -Skip 1) -c "import sys; print(sys.version_info[0])" 2>$null
    if ($LASTEXITCODE -eq 0 -and $v -eq '3') { $sys = @($exe.Source) + @($parts | Select-Object -Skip 1); break }
  }
  if (-not $sys) {
    Write-Host 'Python 3 is needed: https://www.python.org/downloads/ (or: winget install Python.Python.3.12)'
    exit 1
  }
  Write-Host "Making the Python environment in $venv (first run only) ..."
  & $sys[0] @($sys | Select-Object -Skip 1) -m venv $venv
  if ($LASTEXITCODE -ne 0) { Write-Host "could not make the venv"; exit 1 }
}
& $py -c "import numpy, cv2" 2>$null
if ($LASTEXITCODE -ne 0) {
  Write-Host 'Installing numpy and opencv-python (first run only) ...'
  & $py -m pip install --disable-pip-version-check -q numpy opencv-python
  if ($LASTEXITCODE -ne 0) { Write-Host "pip could not install numpy and opencv-python"; exit 1 }
}

# ffmpeg: the converter looks on PATH, in $A8V_FFMPEG and in winget's install
$ff = & $py -c "import sys; sys.path.insert(0, r'$here'); import audio; print(audio.find_ffmpeg() or '')"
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

$args2 = @((Join-Path $here 'a8video.py'), $Clip, '-o', $Out)
if ($PSBoundParameters.ContainsKey('Start')) { $args2 += @('--start', $Start) }
if ($PSBoundParameters.ContainsKey('End')) { $args2 += @('--end', $End) }
if ($Preview) { $args2 += '--preview' }
if ($Grey) { $args2 += '--grey' }
if ($PSBoundParameters.ContainsKey('Smooth')) { $args2 += @('--smooth', $Smooth) }
if ($Standard) { $args2 += @('--standard', $Standard.ToLower()) }   # (ValidateSet takes PAL too; a8video.py only pal)
if ($Rest) { $args2 += $Rest }
Write-Host 'Converting (about 1 to 1.5 seconds a picture: a minute of 30 fps video takes 30 to 45 minutes) ...'
& $py @args2
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$full = (Resolve-Path -LiteralPath $Out).Path
Write-Host ''
Write-Host "Done: $full"
Write-Host "Copy it to the cart's drive (A8-PICOCART), eject the drive, then pick it in the Atari's menu."
