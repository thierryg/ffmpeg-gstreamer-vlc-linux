#!/usr/bin/env node
/** video.mjs: capture devices of V4L2 from the text of v4l2-ctl: Node.js has no ioctl(). */
import { execFileSync } from 'node:child_process';
import { readdirSync } from 'node:fs';

// BOOK:video
const ctl = (node, ...args) =>
  execFileSync('v4l2-ctl', ['-d', node, ...args],
    { encoding: 'utf8', env: { ...process.env, LC_ALL: 'C' } });

/** A small state machine: the text is a tree of formats, sizes, and intervals. */
export function parseFormats(text) {
  const formats = {};
  let fourcc, size, best;
  for (const line of text.split('\n')) {
    let m;
    if ((m = line.match(/^\s*\[\d+\]: '(.{4}(?:-BE)?)'/))) {
      fourcc = m[1];
      best = { area: -1, fps: 0, text: '0x0' };
      formats[fourcc] = '0x0@0.00';
    } else if ((m = line.match(/Size: (?:Discrete|Stepwise .* -|Continuous .* -) (\d+)x(\d+)/))) {
      size = { area: m[1] * m[2], fps: 0, text: `${m[1]}x${m[2]}` };
      if (size.area > best.area) best = size;
    } else if ((m = line.match(/Interval: .*?\((?:[\d.]+-)?([\d.]+) fps\)/))) {
      size.fps = Math.max(size.fps, +m[1]);
    } else continue;
    if (best.area >= 0) formats[fourcc] = `${best.text}@${best.fps.toFixed(2)}`;
  }
  return formats;
}
// BOOK:end

const nodes = readdirSync('/dev').filter(n => /^video\d+$/.test(n)).sort();
for (const device of nodes.map(n => `/dev/${n}`)) {
  try {
    const info = ctl(device, '--info');
    const field = k => info.match(new RegExp(`${k}\\s*: (.*)`))?.[1];
    if (!/Device Caps[\s\S]*Video Capture/.test(info)) continue;       // not the global caps
    console.log(JSON.stringify({ device, driver: field('Driver name'), card: field('Card type'),
      formats: parseFormats(ctl(device, '--list-formats-ext')) }));
  } catch (e) {
    console.error(`${device}: ${e.message.split('\n')[0]}`);
  }
}
