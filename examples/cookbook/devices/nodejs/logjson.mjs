#!/usr/bin/env node
/** logjson.mjs: runs ffmpeg and gst-launch, and gives one JSON stream.
 *    JOB=id logjson.mjs FILE */
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { createInterface } from 'node:readline';

// BOOK:log
const job = process.env.JOB ?? '-';
const LEVEL = { error: 'ERROR', fatal: 'ERROR', panic: 'ERROR', warn: 'WARN', warning: 'WARN' };

/** JavaScript has one thread: no lock is necessary, and lines are never mixed. */
const emit = (source, component, level, msg) => process.stdout.write(JSON.stringify({
  ts: (performance.timeOrigin + performance.now()) / 1000,   // microseconds
  level: LEVEL[level.toLowerCase()] ?? 'INFO', source, component, job, msg }) + '\n');

const parsers = {
  ffmpeg: /^(?:\[(?<component>[^\]]+?) @ [^\]]+\] )*\[(?<level>\w+)\] (?<msg>.*)/,
  gst: /^\d+:\d\d:\d\d\.\d+ +\d+ +\S+ +(?<level>\w+) +(?<component>\S+) +\S+ ?(?<msg>.*)/,
};

async function follow(source, command, args, env = {}) {
  const child = spawn(command, args, { stdio: ['ignore', 'ignore', 'pipe'],
    env: { ...process.env, ...env } });
  const closed = once(child, 'close');             // before the loop: no lost event
  for await (const line of createInterface({ input: child.stderr })) {
    const m = line.match(parsers[source])?.groups;
    if (m) emit(source, m.component ?? 'main', m.level, m.msg);
  }
  const [code, signal] = await closed;
  emit('app', 'main', 'info', `${source} finished: ${signal ?? code}`);
}
// BOOK:end

const file = process.argv[2];
emit('app', 'main', 'info', 'start');
await Promise.all([
  follow('ffmpeg', 'ffmpeg', ['-hide_banner', '-nostdin', '-loglevel', 'repeat+level+warning',
    '-i', file, '-f', 'null', '-']),
  follow('gst', 'gst-launch-1.0', ['-q', 'filesrc', `location=${file}`, '!', 'qtdemux', '!',
    'h264parse', '!', 'avdec_h264',
    '!', 'fakesink', 'sync=false'], { GST_DEBUG: '2', GST_DEBUG_NO_COLOR: '1' }),
]);
