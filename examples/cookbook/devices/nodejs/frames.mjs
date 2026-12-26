#!/usr/bin/env node
/** frames.mjs: video frames in a sealed memfd, passed through a Unix socket (needs native.node).
 *    frames.mjs send SOCKET COUNT FPS  |  frames.mjs recv SOCKET                             */
import { createRequire } from 'node:module';

const native = createRequire(import.meta.url)(process.env.NATIVE ?? './native.node');
const [W, H, SLOTS] = [1920, 1080, 4], SIZE = W * H * 3 / 2, F_SEAL_SHRINK = 2;
const now = () => process.hrtime.bigint();                    // CLOCK_MONOTONIC, nanoseconds

function send(path, count, fps) {
  const s = native.endpoint(path, 1), fd = native.memfd(SLOTS * SIZE);
  const memory = native.map(fd, SLOTS * SIZE, 1);
  native.seal(fd, 1);                                         // after our writable mapping
  const hello = Buffer.from('FRM1'.padEnd(20));
  [W, H, SLOTS, SIZE].forEach((v, i) => hello.writeUInt32LE(v, 4 + 4 * i));
  native.message(s, hello, fd);
  const pause = new Int32Array(new SharedArrayBuffer(4));     // Atomics.wait() is a sleep
  const start = now(), back = Buffer.alloc(4), m = Buffer.alloc(16);
  for (let q = 0; q < count; q++) {
    const slot = q % SLOTS;
    if (q >= SLOTS && native.transfer(s, back, 0) !== 4) return;   // wait for a free slot
    const due = start + BigInt(fps ? Math.round(q * 1e9 / fps) : 0);
    if (due > now()) Atomics.wait(pause, 0, 0, Number(due - now()) / 1e6);
    memory.fill(q & 255, slot * SIZE, (slot + 1) * SIZE);
    m.writeUInt32LE(slot, 0), m.writeUInt32LE(q, 4), m.writeBigUInt64LE(now(), 8);
    native.transfer(s, m, 1);
  }
  // Read the last answers: close() with unread data gives ECONNRESET to the receiver.
  for (let n = Math.min(count, SLOTS); n > 0; n--) native.transfer(s, back, 0);
}

// BOOK:frames
function receive(path) {
  const s = native.endpoint(path, 0), hello = Buffer.alloc(20);
  const fd = native.message(s, hello, -1);
  const slots = hello.readUInt32LE(12), size = hello.readUInt32LE(16);
  if (fd < 0 || hello.toString('latin1', 0, 4) !== 'FRM1'
      || !(native.seal(fd, 0) & F_SEAL_SHRINK))
    throw new Error('bad hello');
  const memory = native.map(fd, slots * size, 0);             // a write would be a SIGSEGV
  const late = [], times = [], m = Buffer.alloc(16);
  let errors = 0;
  while (native.transfer(s, m, 0) === 16) {
    times.push(now());
    late.push(Number(times.at(-1) - m.readBigUInt64LE(8)) / 1e3);
    const at = m.readUInt32LE(0) * size;
    const frame = memory.subarray(at, at + size);  // a view, not a copy
    for (let i = 0; i < size; i += 4096) errors += frame[i] !== m[4];
    native.transfer(s, m.subarray(0, 4), 1);
  }
  return { late, times, errors };
}
// BOOK:end

const [role, path, count, fps] = process.argv.slice(2);
if (role === 'send') send(path, +count, +fps);
else {
  const { late, times, errors } = receive(path), n = late.length;
  late.sort((a, b) => a - b);
  console.log(JSON.stringify({ frames: n, errors, p50_us: Math.round(late[n >> 1]),
    p95_us: Math.round(late[Math.floor(n * .95)]),
    fps: Math.round((n - 1) * 1e9 / Number(times.at(-1) - times[0] + 1n)) }));
}
