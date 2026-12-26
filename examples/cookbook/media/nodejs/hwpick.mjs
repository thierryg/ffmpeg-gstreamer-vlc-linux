#!/usr/bin/env node
/** hwpick.mjs OUT [ENCODER...]: tries the encoders together, then uses the best one. */
import { execFile } from 'node:child_process';
import { promisify } from 'node:util';

const run = promisify(execFile);

// BOOK:try
function command(name, frames, ...out) {
  const vaapi = name.endsWith('_vaapi');
  return ['-nostdin', '-y', '-v', 'error',
    ...(vaapi ? ['-vaapi_device', process.env.VAAPI_DEVICE ?? '/dev/dri/renderD128'] : []),
    '-f', 'lavfi', '-i', 'testsrc2=size=1280x720:rate=30', '-frames:v', String(frames),
    '-vf', vaapi ? 'format=nv12,hwupload' : 'format=nv12',      // surfaces of the GPU
    '-c:v', name, '-b:v', '2M', ...out];
}

/** Returns the first name whose test encoding works, and prints the reason for the others. */
export async function pick(names) {
  const results = await Promise.allSettled(names.map(name =>
    run('ffmpeg', command(name, 5, '-f', 'null', '-'), { timeout: 15_000 })));   // no hang
  results.forEach(({ reason }, i) => {
    const text = !reason ? 'OK'
      : `${reason.code ?? reason.signal}: ${reason.stderr?.split('\n')[0]}`;
    console.log(names[i].padEnd(12), text.slice(0, 110));
  });
  return names[results.findIndex(r => r.status === 'fulfilled')];
}
// BOOK:end

const [out, ...names] = process.argv.slice(2);
if (!out) { console.error('usage: hwpick.mjs OUT [ENCODER...]'); process.exit(2); }
const best = await pick(names.length ? names
  : ['h264_nvenc', 'h264_vaapi', 'h264_qsv', 'libx264']);
if (best) {
  console.log('selected', best);
  await run('ffmpeg', command(best, 90, out));
} else process.exitCode = 1;
