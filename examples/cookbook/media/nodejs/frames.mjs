// frames.mjs URI OUT.mkv: negative of the luma plane, between two pipelines. OUT "-": no encoder.
// Two processes and two pipes, not a binding: the arrays of node-gtk are too slow for raw video.
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { pipeline } from 'node:stream/promises';

const [uri, output] = process.argv.slice(2);
if (!output) { console.error('usage: frames.mjs URI OUT.mkv'); process.exit(2); }

// BOOK:loop
// A pipe has no caps and no time stamps: the format is a contract, with a constant frame rate.
const [W, H, FPS] = [1280, 720, 30], SIZE = W * H * 3 / 2;

/** Cuts the byte stream in frames, whatever the size of the chunks. */
async function* frames(stream) {
  let frame = Buffer.allocUnsafe(SIZE), used = 0;
  for await (const chunk of stream) {
    for (let at = 0; at < chunk.length;) {
      const n = chunk.copy(frame, used, at);
      at += n;
      if ((used += n) < SIZE) continue;
      yield frame;
      [frame, used] = [Buffer.allocUnsafe(SIZE), 0];         // the old one is still in the pipe
    }
  }
}

let count = 0;
async function* negative(source) {
  for await (const f of frames(source)) {
    for (let i = 0; i < W * H; i++) f[i] = 255 - f[i];      // I420: the luma plane is first
    count++;
    yield f;
  }
}

// Strings are split in words; arrays hold user data and stay whole. No shell.
const gst = (...parts) => {
  const p = spawn('gst-launch-1.0', ['-q',
    ...parts.flatMap(x => Array.isArray(x) ? x : x.split(' '))],
    { stdio: ['pipe', 'ignore', 'inherit', 'pipe'] });
  p.end = once(p, 'close').then(([status]) => {
    if (status) throw new Error(`status ${status}`);
  });
  p.end.catch(() => {});
  return p;
};
// BOOK:end
const a = gst('uridecodebin3', [`uri=${uri}`], '! videoconvertscale ! videorate !'
  + ` video/x-raw,format=I420,width=${W},height=${H},framerate=${FPS}/1 ! fdsink fd=3`);
const b = gst(`fdsrc blocksize=${SIZE} ! rawvideoparse format=i420 width=${W} height=${H}`,
  `framerate=${FPS}/1`,
  ...(output === '-' ? ['! fakesink']
    : ['! x264enc speed-preset=ultrafast ! h264parse ! matroskamux ! filesink',
      [`location=${output}`]]));
a.stdin.end();
const t = performance.now();
try {
  await pipeline(a.stdio[3], negative, b.stdin);             // back pressure in both directions
  await Promise.all([a.end, b.end]);
  console.log(`${count} frames, ${(count / (performance.now() - t) * 1000).toFixed(0)} frames/s`);
} catch (e) {
  console.error('error:', e.message);
  process.exitCode = 1;
}
