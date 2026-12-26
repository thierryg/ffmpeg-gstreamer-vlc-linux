#!/usr/bin/env node
// hotplug_pipewire.mjs: follow the PipeWire graph through "pw-dump --monitor" (no native module).
// Usage: node hotplug_pipewire.mjs [SECONDS]
import { spawn } from 'node:child_process';

// BOOK:stream
// pw-dump prints one JSON array for the initial state, then one array for each change.
// The arrays are not separated: count the brackets, outside of the strings, to find their ends.
function* arrays(state, chunk) {
  for (const c of chunk) {
    state.text += c;
    if (state.inString) {
      if (state.escaped) state.escaped = false;
      else if (c === '\\') state.escaped = true;
      else if (c === '"') state.inString = false;
    } else if (c === '"') state.inString = true;
    else if (c === '[' || c === '{') state.depth++;
    else if ((c === ']' || c === '}') && --state.depth === 0) {
      yield JSON.parse(state.text);
      state.text = '';
    }
  }
}
// BOOK:end

// BOOK:watch
const nodes = new Map();
const KIND = { 'Audio/Source': 'microphone', 'Audio/Sink': 'output', 'Video/Source': 'camera',
               'Audio/Source/Virtual': 'virtual microphone' };

function update(object, initial) {
  if (object.info === null || object.info === undefined) {        // the object was removed
    const old = nodes.get(object.id);
    if (old) console.log(`removed ${old.kind.padEnd(18)} ${old.name}`);
    nodes.delete(object.id);
    return;
  }
  const p = object.info.props ?? {};
  const kind = KIND[p['media.class']];
  if (object.type !== 'PipeWire:Interface:Node' || !kind) return;
  const known = nodes.get(object.id);
  const now = { kind, name: p['node.name'], state: object.info.state };
  nodes.set(object.id, now);
  if (!known)
    console.log(initial ? 'list   ' : 'added  ', kind.padEnd(18), now.name,
                `"${p['node.description']}"`);
  else if (known.state !== now.state)
    console.log(`state   ${kind.padEnd(18)} ${now.name}: ${known.state} -> ${now.state}`);
}

const child = spawn('pw-dump', ['--monitor', '--no-colors'],
                    { stdio: ['ignore', 'pipe', 'inherit'] });
child.on('error', (e) => { console.error(`cannot run pw-dump: ${e.message}`); process.exit(1); });
child.on('exit', (code) => {
  console.log(`pw-dump ended (${code ?? 'signal'})`);
  process.exit(code ?? 0);
});
const state = { text: '', depth: 0, inString: false, escaped: false };
let first = true;
child.stdout.setEncoding('utf8').on('data', (chunk) => {
  for (const list of arrays(state, chunk)) {
    for (const object of list) update(object, first);
    if (first) console.log('ready');
    first = false;
  }
});
process.on('SIGTERM', () => child.kill('SIGTERM'));
if (process.argv[2]) setTimeout(() => child.kill('SIGTERM'), Number(process.argv[2]) * 1000);
// BOOK:end
