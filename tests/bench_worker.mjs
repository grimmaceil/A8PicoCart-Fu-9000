// The bench's far end: tests/bench.py starts one on each bench machine per run, under that
// machine's node, and feeds it jobs. Node's standard library only.
//   In, a JSON line a job: {id, argv, cwd, env}. argv runs with no shell ("node" as argv[0] is
//   this node); cwd is relative to the cart's copy here (this file's ../); env adds to ours.
//   Out, a JSON line a result: {id, rc, out, ms}. out: stdout and stderr together as they came,
//   the first 1 MB (the rest dropped, with a note); rc: the exit status, or the signal's name.
//   At stdin's end the running jobs finish, then it exits.
import { spawn } from 'child_process';
import { createInterface } from 'readline';
import { fileURLToPath } from 'url';

const root = fileURLToPath(new URL('..', import.meta.url)), CAP = 1 << 20;
createInterface({ input: process.stdin }).on('line', (line) => {
	const { id, argv, cwd, env } = JSON.parse(line), t0 = Date.now(), bufs = [];
	let n = 0;
	const take = (b) => { if (n < CAP) bufs.push(b.subarray(0, CAP - n)); n += b.length; };
	const p = spawn(argv[0] === 'node' ? process.execPath : argv[0], argv.slice(1), { cwd: root + cwd, env: { ...process.env, ...env } });
	p.stdout.on('data', take);
	p.stderr.on('data', take);
	p.on('error', (e) => take(Buffer.from(e.message + '\n')));	// (no start: 'close' follows, rc < 0)
	p.on('close', (rc, sig) => process.stdout.write(JSON.stringify({ id, rc: rc ?? sig, ms: Date.now() - t0,
		out: Buffer.concat(bufs).toString() + (n > CAP ? `\n[bench_worker: ${n - CAP} more bytes dropped]\n` : '') }) + '\n'));
});
