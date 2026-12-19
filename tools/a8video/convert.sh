#!/usr/bin/env bash
# Turn a video clip into an .A8V for the A8PicoCart Fu 9000's video player.
#   tools/a8video/convert.sh CLIP.mp4 [--start S] [--end S] [--out NAME.A8V] [--preview] [more a8video.py options]
# First run: makes a Python environment in tools/a8video/.venv (numpy, opencv-python).
# Needs Python 3 (python3 with the venv module: apt install python3-venv). ffmpeg is
# optional, for the clip's sound: apt install ffmpeg / brew install ffmpeg.
set -e
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
venv="$here/.venv"

clip="" out="" args=()
while [ $# -gt 0 ]; do
  case "$1" in
    --out|-o|--output) out="$2"; shift 2 ;;
    --out=*|--output=*) out="${1#*=}"; shift ;;
    -h|--help) sed -n '2,6p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    # a8video.py's options that take a value: the value goes with them (or it would be taken for the clip)
    --start|--end|--standard|--smooth|--audio|--palette|--ffmpeg) args+=("$1" "$2"); shift 2 ;;
    -*)      args+=("$1"); shift ;;
    *)       if [ -z "$clip" ]; then clip="$1"; else args+=("$1"); fi; shift ;;
  esac
done
[ -n "$clip" ] || { echo "usage: convert.sh CLIP.mp4 [--start S] [--end S] [--out NAME.A8V] [--preview]"; exit 1; }
[ -f "$clip" ] || { echo "$clip: no such file"; exit 1; }

vpy() { if [ -x "$venv/bin/python" ]; then echo "$venv/bin/python"; elif [ -x "$venv/Scripts/python.exe" ]; then echo "$venv/Scripts/python.exe"; fi; }
if [ -z "$(vpy)" ]; then
  py=""
  for c in python3 python; do
    if command -v "$c" >/dev/null 2>&1 && "$c" --version 2>&1 | grep -q '^Python 3\.'; then py="$c"; break; fi
  done
  [ -n "$py" ] || { echo "Python 3 is needed (apt install python3 python3-venv, or brew install python)"; exit 1; }
  echo "Making the Python environment in $venv (first run only) ..."
  rm -rf "$venv"
  "$py" -m venv "$venv" || { echo "could not make the venv (on Debian/Ubuntu: apt install python3-venv)"; rm -rf "$venv"; exit 1; }
fi
py="$(vpy)"
# numpy, OpenCV and ffmpeg: a8video.py --check (a file, no `python -c`: COMODO flags inline Python on Windows):
# exit 3 without the packages, else ffmpeg's path
rc=0; ff="$("$py" "$here/a8video.py" --check)" || rc=$?
if [ "$rc" = 3 ]; then
  echo "Installing numpy and opencv-python (first run only) ..."
  "$py" -m pip install --disable-pip-version-check -q numpy opencv-python
  ff="$("$py" "$here/a8video.py" --check)" || ff=""
fi
if [ -z "$ff" ]; then
  echo "ffmpeg not found: the video will be silent. To get the sound: apt install ffmpeg  (macOS: brew install ffmpeg)"
fi

# the output name: the clip's, in capitals, letters and digits, 27 characters at most
if [ -z "$out" ]; then
  stem="$(basename "${clip%.*}" | tr '[:lower:]' '[:upper:]' | sed 's/[^A-Z0-9_-]\{1,\}/ /g; s/  */ /g; s/^[ _-]*//; s/[ _-]*$//' | cut -c1-27 | sed 's/[ _-]*$//')"
  [ -n "$stem" ] || stem=VIDEO
  out="$stem.A8V"
fi
case "$out" in *.[Aa]8[Vv]) ;; *) out="$out.A8V" ;; esac

echo "Converting (about 0.1 second a picture: a minute of 30 fps video takes 2 to 3 minutes; the first run makes the colour table, 15 to 40 seconds) ..."
"$py" "$here/a8video.py" "$clip" -o "$out" "${args[@]}"
echo
echo "Done: $(cd "$(dirname "$out")" && pwd)/$(basename "$out")"
echo "Copy it to the cart's drive (A8-PICOCART), eject the drive, then pick it in the Atari's menu."
