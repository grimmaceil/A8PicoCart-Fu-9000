# The cart's suites on the bench

The user, 2026-12-12, on the test bench they built for their diagnostics
repository ("can you work better with it?"), then about Altirra ("would
that save time?"). Approved ("ok"): a portable node on the bench machines
(done), the bus simulation spread across the bench, and Altirra on its
Windows machine. This note is that design.

## Why

The cart has two long suites:
- **the bus simulation**: `tests/sim/run_all.sh`, about 445 runs of node and rp2040js;
- **the Altirra suite**: `tests/altirra/run_all.py`, a case at a time, each in an Altirra of its own.

Both run one job at a time on the user's notebook, so agents leave the
full runs to the end, and the Altirra windows beep on the user's desktop.
The user's rule in the other repository fits this one: **the suites run
on the bench, never all on the notebook.**

**Success:** either suite in a few minutes on the bench, with the same
result per run as on the notebook, started with one command.

## What is known (2026-12-12)

- **The bus simulation's output doesn't depend on the machine.**
  - Its randomness is a seeded generator (`bus_sim.mjs`: `seed = 12345`).
  - One run (`ras td=148 sled`) gave byte-identical output on a Linux bench machine and on the notebook (node 24.14.1, rp2040js 1.4.3 on both).
- **It reads four files outside `tests/sim`:** `rom.h`, `banner.h` and `bigcart.h` from the firmware's source, and `version.inc`. The firmware and its `.elf.map` are arguments.
- **Altirra runs from an ssh session on the bench's Windows machine,** with no desktop: one case gave two runs, both PASS, in 11 s.
  - Every `run_all.py` invocation works in its own temporary folder (`tempfile.mkdtemp`), so several can run at once.
- **Each bench machine has a portable node 24.14.1 and rp2040js 1.4.3** in its bench folder, with nothing installed system-wide.
- **The Windows machine also has** Altirra 4.40, the user's OS ROM dumps, MADS and Python 3.12.

## How

1. **`tests/bench.py`**, the driver. It runs on the notebook, uses Python's standard library only, and talks ssh.
   - **The hosts file.** It reads `.superpowers/bench-hosts.json`, which is outside git: the cart's `.gitignore` gets `/.superpowers/`, and no machine names go in the repo. Each host has:
     - name, ssh host, root (its copy of the cart), node, slots;
     - a Windows host with Altirra adds python, altirra, mads, osdir (its OS ROMs, outside the synced tree) and altirra_slots;
   - **Sync.** Before a run it copies `source/`, `tests/` (without `node_modules` or the OS ROMs) and `build/rom/` to every host, and the firmware under test (its UF2 and `.elf.map`) to `fw/`. The host's old copy is replaced, so files deleted here are deleted there.
   - **Hosts that don't answer** are left out, with a line saying so.
2. **`tests/bench_worker.mjs`**, the far end. It runs under each host's node and uses node's standard library only.
   - Jobs come as JSON lines on stdin: an id, an argv and a cwd relative to the host's root. Each runs with no shell, its stdout and stderr together.
   - Each result goes back as a JSON line: the id, the exit status, the output and the milliseconds.
   - One worker runs on each host per suite run. The driver never has more jobs out on a host than its slots.
3. **The suites as job lists.**
   - **sim:** `BENCH_LIST=1 bash tests/sim/run_all.sh fw/fw.uf2` prints each run's command line instead of running it (`run()`, `runu()`), with paths relative to `tests/sim`. Each line is one job. Exit 0 means as expected: `bus_sim.mjs` judges its own expect-pass or expect-fail.
   - **altirra:** `run_all.py --part K/N` runs every N-th case. Every case, in `run_all.py` and in the modules it calls, goes through one `want(name)` that counts it; the `--only` filter goes through the same function. `--list` prints the case names and runs nothing. That gives N jobs, on the Windows hosts' Altirra slots.
4. **The longest first.** Each job's last time is kept in `build/bench-times.json`, and the longest start first, so a run ends with short jobs.
5. **What the user sees:**
   - a line per job as it ends; an unexpected one with its output in full;
   - every job's output in `build/bench/<suite>/<n>.txt`;
   - at the end the totals in each suite's own words (`N unexpected result(s)`, `N failure(s)`), the time, and each host's job count.
   - The exit status is the number of unexpected results.
   - The commands: `python tests/bench.py sim --uf2 FILE`, `python tests/bench.py altirra`, `python tests/bench.py all --uf2 FILE`.

## Not in it

- **No broker shared with the diagnostics repo's bench.** Changed 2026-12-12 (the user: "a shared log entry for run start and eta ... a dispatcher would be excessive"; "They should log when done too"): both benches are started from the notebook and log START (with an eta) and END in `~/.atari-bench/runs.log`; a run waits while another, of either repository, is open and not stale. That replaces the first design's `busy` check and the hosts' `bench.lock` files (tests/README.md, "The bench", has the format).
- **No `--verify`.** The one byte-identical run above, and every run's own pass or fail, carry the result. A difference between a bench run and a notebook run would be a finding to report, not something to hide.
- **The notebook is no bench host.** Single runs while working stay on it, as before.
- **The BIGRAND `bcrun` passes** are single long jobs. They can go through the same worker later, with no change to the design.

## Checks

- `run_all.sh` in list mode prints one line per run, and as many as the script runs.
- `run_all.py --list` names every case once, and the `--part K/N` lists of K = 0..N-1 together are that list, with none twice.
- **One run of each suite on the bench, against the notebook's or the bench's serial baseline of the same firmware:**
  - every job has the same result;
  - the same unexpected ones (today the two stale `tapetest` runs);
  - the time.
- `python tests/check_private.py .` passes.

## Docs

- `tests/README.md`: "The bench", the commands and the hosts file's form, with no machine details.
- `docs/400-800-PORT.md`, "Build, flash and test": one line pointing there.
- The machines' details go in the assistant's memory only.
