#!/usr/bin/env node
/** RTP sender and receiver with the statistics of RFC 3550 (same contract as rtp.c).
 *    rtp.mjs send HOST PORT PACKETS | rtp.mjs recv PORT [CLOCK_RATE] */
import dgram from 'node:dgram';
import { setTimeout as sleep } from 'node:timers/promises';

const seconds = () => Number(process.hrtime.bigint()) / 1e9; // monotonic; Date is not

function receive(port, rate = 48000) {
  const s = dgram.createSocket({ type: 'udp4', recvBufferSize: 1 << 20 });
  let first = 0,
    high = 0,
    received = 0,
    reordered = 0,
    jitter = 0,
    transit = 0;
  const finish = () => {
    s.close();
    const expected = high - first + 1,
      lost = expected - received;
    if (!received) {
      console.error('no packet');
      process.exitCode = 1;
      return;
    }
    console.log(
      `received ${received}, lost ${lost} (${((100 * lost) / expected).toFixed(2)} %), ` +
        `reordered ${reordered}, jitter ${((jitter / rate) * 1000).toFixed(2)} ms`,
    );
  };
  let timer = setTimeout(finish, 10_000);
  // BOOK:recv
  s.on('message', p => {
    const at = seconds() * rate; // includes the delay of the event loop
    if (p.length < 12 || p[0] >> 6 !== 2 || (p[1] >= 192 && p[1] < 224)) return; // RTCP
    const seq = p.readUInt16BE(2),
      ts = p.readUInt32BE(4);
    if (++received === 1) {
      first = high = seq;
    } else {
      const step = ((seq - high) << 16) >> 16; // 16-bit signed difference
      if (step > 0) high += step;
      else reordered++;
      const d = Math.abs(at - ts - transit) % 2 ** 32;
      jitter += (Math.min(d, 2 ** 32 - d) - jitter) / 16;
    }
    transit = at - ts;
    clearTimeout(timer);
    timer = setTimeout(finish, 1000);
  });
  // BOOK:end
  s.bind(port);
}

async function send(host, port, packets) {
  const s = dgram.createSocket('udp4');
  const start = performance.now();
  for (let i = 0; i < packets; i++) {
    const p = Buffer.alloc(12 + 960);
    p.writeUInt16BE(0x8060, 0); // version 2, payload type 96
    p.writeUInt16BE((65500 + i) & 0xffff, 2);
    p.writeUInt32BE(i * 480, 4);
    p.writeUInt32BE(0xc0de, 8);
    for (let k = 0; k < 480; k++) {
      p.writeInt16BE(
        Math.trunc(8000 * Math.sin((2 * Math.PI * 1000 * (i * 480 + k)) / 48000)),
        12 + 2 * k,
      );
    }
    await sleep(Math.max(0, start + i * 10 - performance.now()));
    await new Promise(done => {
      s.send(p, port, host, done);
    }); // close() would drop it
  }
  s.close();
}

const [mode, ...a] = process.argv.slice(2);
if (mode === 'send' && a.length === 3) await send(a[0], +a[1], +a[2]);
else if (mode === 'recv' && a.length) receive(+a[0], a[1] && +a[1]);
else {
  console.error('usage: rtp.mjs send HOST PORT PACKETS | recv PORT [RATE]');
  process.exitCode = 2;
}
