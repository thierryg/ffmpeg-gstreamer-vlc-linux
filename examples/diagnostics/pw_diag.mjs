#!/usr/bin/env node
// pw_diag.mjs: health report of a PipeWire graph: devices, routes, latency, errors, XRUN.
// Usage: node pw_diag.mjs [--json FILE] [--level debug|info|warn|error]
import { execFile } from 'node:child_process';
import { writeFile } from 'node:fs/promises';
import { parseArgs, promisify } from 'node:util';

const run = promisify(execFile);
const { values: opt } = parseArgs({ options: {
  json: { type: 'string' },
  level: { type: 'string', default: 'info' },
} });
const LEVELS = ['debug', 'info', 'warn', 'error'];
const log = (level, component, message, extra = {}) => {
  if (LEVELS.indexOf(level) >= LEVELS.indexOf(opt.level))
    console.error(JSON.stringify(
      { time: new Date().toISOString(), level, component, message, ...extra }));
};

// BOOK:error
class ToolError extends Error {}
async function tool(file, args, timeout = 5000) {
  try {                       // execFile: no shell, so no quoting problem and no injection
    const env = { ...process.env, LC_ALL: 'C' };
    const { stdout } = await run(file, args, { timeout, maxBuffer: 64 << 20, env });
    return stdout;
  } catch (e) {
    const why = e.code === 'ENOENT' ? 'command not installed'
      : e.killed ? 'timeout' : (e.stderr || e.message).trim();
    throw new ToolError(`${file}: ${why}`, { cause: e });
  }
}
// BOOK:end

// BOOK:analyze
function analyze(objects) {
  const byType = (t) => objects.filter((o) => o.type === `PipeWire:Interface:${t}`);
  const prop = (o, k) => o.info?.props?.[k];
  const links = byType('Link').map((l) => ({
    from: l.info['output-node-id'], to: l.info['input-node-id'],
    state: l.info.state, error: l.info.error }));
  const nodes = byType('Node').filter((n) => prop(n, 'media.class')).map((n) => {
    const f = n.info.params?.Format?.[0];    // the negotiated format; empty when idle
    return { id: n.id, name: prop(n, 'node.name'), class: prop(n, 'media.class'),
             state: n.info.state, error: n.info.error ?? null, api: prop(n, 'device.api') ?? null,
             format: f ? `${f.format ?? f.mediaSubtype} ${f.rate ?? ''} Hz ${f.channels ?? ''} ch`
                       : null,
             latency: prop(n, 'node.latency') ?? null,
             links: links.filter((l) => l.from === n.id || l.to === n.id).length };
  });
  const devices = byType('Device').map((d) => ({
    id: d.id, name: prop(d, 'device.name'), api: prop(d, 'device.api'),
    path: prop(d, 'api.alsa.path') ?? prop(d, 'api.v4l2.path'),
    profile: d.info.params?.Profile?.[0]?.name ?? null,
    profiles: (d.info.params?.EnumProfile ?? [])
      .map((p) => p.name + (p.available === 'no' ? ' (unavailable)' : '')) }));
  return { nodes, devices, links };
}
function problems({ nodes, devices }) {
  const out = [];
  for (const n of nodes) {
    if (n.state === 'error') out.push(`${n.name}: error state: ${n.error}`);
    if (n.class.startsWith('Stream/') && n.links === 0)
      out.push(`${n.name}: stream without a link: no device matches`);
  }
  for (const d of devices)
    if (d.profile === 'off') out.push(`${d.name}: profile "off": the card is disabled`);
  if (!nodes.some((n) => n.class === 'Audio/Source')) out.push('no microphone node');
  return out;
}
// BOOK:end

// BOOK:main
// "pw-top -b" prints blocks of lines. The first block has no measurements: use the last one.
async function timing() {
  const text = await tool('pw-top', ['-b', '-n', '3']);
  const block = text.split(/^S\s+ID/m).at(-1);
  return block.split('\n').slice(1).map((l) => l.trim().split(/\s+/))
    .filter((c) => /^\d+$/.test(c[1]))
    .map(([state, id, quantum, rate, wait, busy, , , errors]) =>
      ({ state, id: +id, quantum: +quantum, rate: +rate, wait, busy, xruns: +errors || 0 }));
}
const report = { host: 'HOST', problems: [] };
try {
  Object.assign(report, analyze(JSON.parse(await tool('pw-dump', []))));
  report.problems = problems(report);
  log('info', 'graph', 'collected',
      { nodes: report.nodes.length, devices: report.devices.length });
} catch (e) {
  log('error', 'pw-dump', e.message);
  report.problems.push(e.message);
}
report.timing = await timing().catch((e) => (log('warn', 'pw-top', e.message), []));
for (const t of report.timing.filter((x) => x.xruns))
  report.problems.push(`node ${t.id}: ${t.xruns} XRUN`);
for (const p of report.problems) log('warn', 'analysis', p);
const text = JSON.stringify(report, null, 2);
if (opt.json) await writeFile(opt.json, text); else console.log(text);
process.exitCode = report.nodes ? 0 : 1;
// BOOK:end
