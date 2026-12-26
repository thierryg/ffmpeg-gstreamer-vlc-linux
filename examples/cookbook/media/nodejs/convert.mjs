#!/usr/bin/env node
/** convert.mjs IN OUT [LIMIT]: H.264 + AAC with progress. Ctrl-C, or LIMIT seconds, cancels. */
import { execFile, spawn } from 'node:child_process';
import { rename, rm } from 'node:fs/promises';
import path from 'node:path';
import { createInterface } from 'node:readline';
import { promisify } from 'node:util';

// BOOK:run
export async function convert(input, out, { signal, progress }) {
  const tmp = path.join(path.dirname(out), `.part-${path.basename(out)}`);
  const p = spawn('ffmpeg', ['-nostdin', '-y', '-v', 'error', '-progress', 'pipe:1', '-i', input,
    '-c:v', 'libx264', '-c:a', 'aac', tmp],
  { stdio: ['ignore', 'pipe', 'pipe'], signal, killSignal: 'SIGINT' });   // default: SIGTERM
  let errors = '';
  p.stderr.on('data', d => { errors = (errors + d).slice(-4096); });       // bounded
  const end = new Promise((resolve, reject) => {
    p.on('error', e => e.name === 'AbortError' || reject(e));               // ENOENT...
    p.on('close', resolve);                                    // after the end of both pipes
  });
  end.catch(() => {});                                       // reported by the await below
  try {
    for await (const line of createInterface({ input: p.stdout })) {
      const [key, value] = line.split('=');
      if (key === 'out_time_us' && value !== 'N/A') progress(Number(value) / 1e6);
    }
    const status = await end;
    signal?.throwIfAborted();
    if (status !== 0) {
      throw new Error(`ffmpeg failed (${status}): ${errors.trim().split('\n').at(-1)}`);
    }
    await rename(tmp, out);
  } finally {
    await rm(tmp, { force: true });
  }
}
// BOOK:end

const [input, out, limit] = process.argv.slice(2);
if (!out) { console.error('usage: convert.mjs IN OUT [LIMIT]'); process.exit(2); }
const stop = new AbortController();
process.on('SIGINT', () => stop.abort()).on('SIGTERM', () => stop.abort());
if (limit) setTimeout(() => stop.abort(), limit * 1000).unref();
const total = await promisify(execFile)('ffprobe', ['-v', 'error', '-show_entries',
  'format=duration', '-of', 'csv=p=0', input]).then(r => Number(r.stdout), () => 0);
try {
  await convert(input, out, { signal: stop.signal,
    progress: t => total
      && process.stderr.write(`\r${(100 * t / total).toFixed(0).padStart(3)} %`) });
  console.error('\rdone ');
} catch (e) {
  console.error(stop.signal.aborted ? '\rcanceled' : `\r${e.message}`);
  process.exitCode = stop.signal.aborted ? 130 : 1;
}
