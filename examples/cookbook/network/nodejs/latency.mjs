#!/usr/bin/env node
/** One-way delay and clock offset with four time stamps (same contract as latency.c).
 *    latency.mjs serve PORT | latency.mjs probe HOST PORT COUNT */
import dgram from 'node:dgram';
import { once } from 'node:events';
import { setTimeout as sleep } from 'node:timers/promises';

const skew = BigInt(Math.round((+process.env.CLOCK_SKEW_MS || 0) * 1e6));
// Date.now() counts milliseconds. Take the wall clock one time, then add the monotonic clock.
const base =
  BigInt(Math.round((performance.timeOrigin + performance.now()) * 1e3)) * 1000n -
  process.hrtime.bigint() +
  skew;
const now = () => base + process.hrtime.bigint(); // BigInt: 2^53 ns is 104 days

// BOOK:probe
async function probe(host, port, count) {
  const s = dgram.createSocket('udp4');
  s.connect(port, host);
  await once(s, 'connect');
  const samples = [];
  s.on('message', b => {
    // t4 includes the wait in the event loop
    const t4 = now(),
      [t1, t2, t3] = [8, 16, 24].map(i => b.readBigInt64BE(i));
    samples.push({
      rtt: t4 - t1 - (t3 - t2),
      offset: (t2 - t1 + (t3 - t4)) / 2n,
      forward: t2 - t1,
    });
  });
  for (let i = 0; i < count; i++) {
    const b = Buffer.alloc(32);
    b.write('LAT1');
    b.writeUInt32BE(i, 4);
    b.writeBigInt64BE(now(), 8);
    s.send(b);
    await sleep(5);
  }
  await sleep(200);
  s.close();
  if (!samples.length) throw new Error('no answer');
  const best = samples.reduce((a, b) => (b.rtt < a.rtt ? b : a));
  const ms = t => (Number(t) / 1e6).toFixed(3);
  const f = samples.map(x => x.forward - best.offset).sort((a, b) => Number(a - b));
  const p = q => ms(f[Math.floor(((f.length - 1) * q) / 100)]);
  console.log(`answers ${f.length}/${count}, rtt min ${ms(best.rtt)} ms, `
    + `clock offset ${ms(best.offset)} ms`);
  console.log(`one-way p50 ${p(50)} ms, p95 ${p(95)} ms, p99 ${p(99)} ms, max ${p(100)} ms`);
}
// BOOK:end

function serve(port) {
  const s = dgram.createSocket('udp4');
  s.on('message', (b, from) => {
    const t2 = now();
    if (b.length !== 32 || b.toString('latin1', 0, 4) !== 'LAT1') return;
    b.writeBigInt64BE(t2, 16);
    b.writeBigInt64BE(now(), 24);
    s.send(b, from.port, from.address);
  });
  s.bind(port);
}

const [mode, ...a] = process.argv.slice(2);
if (mode === 'serve' && a.length === 1) serve(+a[0]);
else if (mode === 'probe' && a.length === 3) await probe(a[0], +a[1], +a[2]);
else {
  console.error('usage: latency.mjs serve PORT | probe HOST PORT COUNT');
  process.exitCode = 2;
}
