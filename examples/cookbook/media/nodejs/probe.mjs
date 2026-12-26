#!/usr/bin/env node
/** probe.mjs FILE: duration, bit rate, and one line for each stream, with ffprobe. */
// BOOK:probe
import { execFile } from 'node:child_process';
import { promisify } from 'node:util';

const run = promisify(execFile);

export async function probe(file) {
  const { stdout } = await run('ffprobe', ['-v', 'error', '-of', 'json', '-show_format',
    '-show_streams', file], { maxBuffer: 1 << 24, timeout: 30_000 });
  return JSON.parse(stdout);
}

const rate = r => { const [n, d] = r.split('/').map(Number); return (n / (d || 1)).toFixed(2); };

export function describe({ format, streams }) {
  const lines = [`${format.format_name}, ${(+format.duration || 0).toFixed(2)} s, `    // strings!
    + `${Math.floor(format.bit_rate / 1000)} kbit/s`];
  for (const s of streams) {
    let text = `#${s.index} ${s.codec_name}`;
    if (s.codec_type === 'video')
      text += ` ${s.width}x${s.height} ${s.pix_fmt} ${rate(s.avg_frame_rate)} fps`;
    if (s.codec_type === 'audio') text += ` ${s.sample_rate} Hz ${s.channels} channels`;
    lines.push(text);
  }
  return lines.join('\n');
}
// BOOK:end

if (import.meta.url === `file://${process.argv[1]}`) {
  try {
    console.log(describe(await probe(process.argv[2])));
  } catch (e) {
    console.error((e.stderr || e.message).trim());
    process.exitCode = 1;
  }
}
