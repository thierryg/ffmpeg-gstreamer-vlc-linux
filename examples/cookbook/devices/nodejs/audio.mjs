#!/usr/bin/env node
/** audio.mjs: the PCM devices of ALSA. The text of /proc/asound and of aplay is parsed: no
 *  native module. One JSON line for each direction. */
import { spawnSync } from 'node:child_process';
import { existsSync, readFileSync } from 'node:fs';

// BOOK:audio
/** aplay prints the limits BEFORE it applies the options. 255 channels is refused by almost all
 *  cards: the program stops there, and nothing is played or recorded. */
function limits(name, direction) {
  const args = ['-D', name, '--dump-hw-params', '-c', '255', '-t', 'raw'];
  const [cmd, file] = direction === 'CAPTURE' ? ['arecord', '/dev/null'] : ['aplay', '/dev/zero'];
  const { stderr } = spawnSync(cmd, [...args, '-d', '1', file], {
    encoding: 'utf8', timeout: 5000, env: { ...process.env, LC_ALL: 'C' },    // stable text
  });
  const field = k => stderr.match(new RegExp(`^${k}: *(.*)$`, 'm'))?.[1] ?? '';
  const range = k => {                                          // "[8000 192000]" or "48000"
    const n = field(k).match(/\d+/g)?.map(Number) ?? [];
    return n.length === 1 ? [n[0], n[0]] : n;
  };
  const formats = field('FORMAT').trim().split(/\s+/).filter(Boolean);
  return formats.length ? { channels: range('CHANNELS'), rates: range('RATE'), formats } : null;
}

// BOOK:end
/** Lines such as "00-01: Loopback PCM : Loopback PCM : playback 8 : capture 8". */
export function* pcms() {
  if (!existsSync('/proc/asound/pcm')) return;                  // no sound subsystem
  const cards = Object.fromEntries([...readFileSync('/proc/asound/cards', 'utf8')
    .matchAll(/^ *(\d+) \[.*?\]: .*? - (.*)$/gm)].map(m => [+m[1], m[2]]));
  const list = readFileSync('/proc/asound/pcm', 'utf8').split('\n').filter(Boolean);
  for (const line of list) {
    const [c, d] = line.split(':')[0].split('-').map(Number);
    for (const direction of ['PLAYBACK', 'CAPTURE']) {
      if (!line.includes(`: ${direction.toLowerCase()} `)) continue;
      const r = limits(`hw:${c},${d}`, direction);
      if (r) yield { pcm: `hw:${c},${d}`, card: cards[c], direction, ...r };
    }
  }
}

for (const p of pcms()) console.log(JSON.stringify(p));
