#!/usr/bin/env python3
"""No personal paths in the repository: every tracked text file is checked for
a user's home folder (C:\\Users\\..., /mnt/c/Users/..., /c/Users/..., /home/...),
a network share (\\\\server\\share) and e-mail addresses other than GitHub's
noreply ones; and no game file is tracked at all (.nes, .fds, .nsf, .gb, .gbc, .gbs, .a26,
.sms: ROMs never in the repository). Run by run_tests.sh; exits 1 and lists the lines if it finds any.

  python3 tests/check_private.py [repo]
"""
import os
import re
import subprocess
import sys

REPO = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), '..'))
SKIP = re.compile(r'\.(uf2|png|jpg|jpeg|gif|bin|rom|car|atr|xfd|atx|cas|a8v|img|svg|pdf|zip|stl|step|gbr|drl|kicad_\w+)$'
                  r'|(^|/)(rom|vplayer)\.h$|package-lock\.json$|(^|/)fatfs/'
                  r'|(^|/)tests/check_private\.py$', re.I)	# (its own patterns)
PATTERNS = [
    (re.compile(r'\b[A-Za-z]:[\\/]+Users[\\/]+[^\\/\s`\'"]+', re.I), 'a Windows home folder'),
    (re.compile(r'/mnt/[a-z]/Users/[^/\s`\'"]+', re.I), 'a Windows home folder seen from WSL'),
    (re.compile(r'(?<![\w.])/c/Users/[^/\s`\'"]+', re.I), 'a Windows home folder seen from Git Bash'),
    (re.compile(r'(?<![\w.])/home/(?!runner\b)[a-z_][\w-]*/', re.I), 'a Linux home folder'),
    (re.compile(r'[\w.+-]+@(?!users\.noreply\.github\.com|anthropic\.com|alumni\.caltech\.edu|gzip\.org)[\w-]+\.[\w.]+'), 'an e-mail address'),
]
# network shares, only in prose and scripts (C sources hold escaped strings
# such as "\\hit\n" that look like one)
SHARES = [
    (re.compile(r'(?<!\w)\\\\\\?[A-Za-z][\w.-]{2,}\\+[\w$]', re.I), 'a network share'),
    (re.compile(r'(?<![\w.:])//[a-z][\w-]*/(media|share|mnt|home)/', re.I), 'a network share'),
]
PROSE = re.compile(r'\.(md|txt|py|sh|ps1|bat|cff|ya?ml|json|in)$', re.I)


def tracked():
    try:
        r = subprocess.run(['git', '-C', REPO, 'ls-files'], capture_output=True, text=True)
    except OSError:
        return None
    if r.returncode != 0:
        return None
    return [f for f in r.stdout.split('\n') if f]


files = tracked()
if files is None:
    # e.g. WSL's git in a worktree made by Windows' git: it can't read the
    # worktree's .git file. Untracked scratch would give false alarms, so
    # the check is left to a git that can list the tracked files
    print('check_private: SKIPPED (git can\'t list the tracked files here; run it with the git that made this checkout)')
    sys.exit(0)

found = [f'{f}: a game file (ROMs never in the repository)' for f in files if re.search(r'\.(nes|fds|nsfe?|gb[cs]?|a26|sms|sid|sap|spc|mp3)$', f, re.I)]
for f in files:
    if SKIP.search(f):
        continue
    try:
        text = open(os.path.join(REPO, f), encoding='utf-8', errors='replace').read()
    except OSError:
        continue
    pats = PATTERNS + (SHARES if PROSE.search(f) else [])
    for n, line in enumerate(text.split('\n'), 1):
        for pat, what in pats:
            m = pat.search(line)
            if m:
                found.append(f'{f}:{n}: {what}: {m.group(0)}')
if found:
    print('check_private: FAIL, personal paths, addresses or game files in the repository:')
    print('\n'.join(found))
    sys.exit(1)
print(f'check_private: PASS (no personal paths, addresses or game files in the tracked files)')
