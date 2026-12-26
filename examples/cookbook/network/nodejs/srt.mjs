#!/usr/bin/env node
/** MPEG-TS over SRT: libsrt called with koffi (same contract as srt.c).
 *    srt.mjs listen PORT LATENCY_MS > out.ts | srt.mjs call HOST PORT LATENCY_MS < in.ts */
import koffi from 'koffi';
import { promisify } from 'node:util';
import { setTimeout as sleep } from 'node:timers/promises';

// BOOK:srt
const open = names => {
  for (const n of names) try { return koffi.load(n); } catch { /* next name */ }
  throw new Error('libsrt is not installed');
};
const lib = open(['libsrt-gnutls.so.1.5', 'libsrt-openssl.so.1.5', 'libsrt.so.1.5']);
const f = Object.fromEntries(Object.entries({
  startup: 'int srt_startup()', socket: 'int srt_create_socket()', close: 'int srt_close(int)',
  set: 'int srt_setsockflag(int, int, const void *, int)',
  error: 'const char *srt_getlasterror_str()',
  bind: 'int srt_bind(int, const void *, int)', listen: 'int srt_listen(int, int)',
  connect: 'int srt_connect(int, const void *, int)',
  accept: 'int srt_accept(int, void *, void *)',
  send: 'int srt_sendmsg2(int, const void *, int, void *)',
  recv: 'int srt_recvmsg(int, _Out_ void *, int)',
}).map(([k, v]) => [k, lib.func(v)]));
// Blocking functions run in the thread pool of libuv: the event loop stays free.
const later = Object.fromEntries(
  ['accept', 'connect', 'send', 'recv'].map(k => [k, promisify(f[k].async)]),
);
const check = (r, what) => {
  if (r === -1) throw new Error(`${what}: ${f.error()}`);
  return r;
};

// BOOK:end

function make(latency) {
  const s = check(f.socket(), 'socket'), pass = process.env.SRT_PASS;
  const v = Buffer.alloc(4);
  v.writeInt32LE(latency);
  check(f.set(s, 23, v, 4), 'SRTO_LATENCY');
  if (pass) check(f.set(s, 26, Buffer.from(pass), Buffer.byteLength(pass)), 'SRTO_PASSPHRASE');
  return s;
}
// struct sockaddr_in: family, port, address, padding
const address = (host, port) =>
  Buffer.from([2, 0, port >> 8, port & 255, ...host.split('.').map(Number), ...Buffer.alloc(8)]);

// BOOK:listen
async function listen(port, latency) {
  const s = make(latency), b = Buffer.alloc(1316);
  check(f.bind(s, address('0.0.0.0', port), 16), 'bind');
  check(f.listen(s, 1), 'listen');
  const c = check(await later.accept(s, null, null), 'accept');
  for (let n; (n = await later.recv(c, b, b.length)) > 0;)
    process.stdout.write(Buffer.from(b.subarray(0, n)));
}
// BOOK:end

async function call(host, port, latency) {
  const s = make(latency);
  let rest = Buffer.alloc(0);
  const push = async d => check(await later.send(s, d, d.length, null), 'send');
  check(await later.connect(s, address(host, port), 16), 'connect');
  for await (const data of process.stdin) {
    rest = Buffer.concat([rest, data]);
    for (; rest.length >= 1316; rest = rest.subarray(1316)) await push(rest.subarray(0, 1316));
  }
  if (rest.length) await push(rest);
  await sleep(latency + 200);
  f.close(s);
}

const [mode, ...a] = process.argv.slice(2);
f.startup();
if (mode === 'listen' && a.length === 2) await listen(+a[0], +a[1]);
else if (mode === 'call' && a.length === 3) await call(a[0], +a[1], +a[2]);
else {
  console.error('usage: srt.mjs listen PORT LATENCY | call HOST PORT LATENCY');
  process.exitCode = 2;
}
