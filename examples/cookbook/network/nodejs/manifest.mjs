#!/usr/bin/env node
/** Read an HLS or DASH manifest, choose a rendition, download the latest segments.
 *    manifest.mjs URL KBPS COUNT OUT */
import { writeFile } from 'node:fs/promises';
import { XMLParser } from 'fast-xml-parser';

async function get(url) {
  const r = await fetch(url, { signal: AbortSignal.timeout(10_000) });
  if (!r.ok) throw new Error(`${r.status} ${url}`); // fetch does not reject a 404
  return Buffer.from(await r.arrayBuffer());
}

const choose = (list, kbps) => {
  const sorted = list.toSorted((a, b) => a.rate - b.rate);
  return sorted.findLast(r => r.rate <= kbps * 800) ?? sorted[0];
};

async function hls(url, text, kbps) {
  let rate = 0;
  if (text.includes('#EXT-X-STREAM-INF')) {
    const list = [
      ...text.matchAll(/#EXT-X-STREAM-INF:(?:.*,)?BANDWIDTH=(\d+).*\r?\n([^#\s].*)/g),
    ].map(m => ({ rate: +m[1], uri: m[2].trim() }));
    const best = choose(list, kbps);
    rate = best.rate;
    url = new URL(best.uri, url).href; // relative to the manifest
    text = (await get(url)).toString();
  }
  const init = [...text.matchAll(/#EXT-X-MAP:URI="([^"]+)"/g)].map(m => m[1]);
  const media = text.split(/\r?\n/).filter(x => x && !x.startsWith('#'));
  return {
    rate,
    init: init.map(u => new URL(u, url).href),
    media: media.map(u => new URL(u, url).href),
  };
}

// BOOK:parse
const list = x => (x === undefined ? [] : [x].flat()); // one child is not an array

function dash(url, text, kbps) {
  const xml = new XMLParser({ ignoreAttributes: false, attributeNamePrefix: '' }).parse(text);
  const video = list(list(xml.MPD.Period)[0].AdaptationSet).find(
    a => /video/.test(a.contentType ?? a.mimeType) || list(a.Representation)[0]?.width,
  );
  const best = choose(
    list(video.Representation).map(r => ({ rate: +r.bandwidth, r })),
    kbps,
  );
  const t = best.r.SegmentTemplate ?? video.SegmentTemplate;
  const count = list(t.SegmentTimeline.S).reduce((n, s) => n + 1 + +(s.r ?? 0), 0);
  const name = (pattern, n = 0) =>
    new URL(
      pattern
        .replaceAll('$RepresentationID$', best.r.id)
        .replace(/\$Number(?:%0(\d+)d)?\$/, (_, w) => String(n).padStart(+(w ?? 1), '0')),
      url,
    ).href;
  const media = Array.from({ length: count }, (_, i) => name(t.media, +(t.startNumber ?? 1) + i));
  return { rate: best.rate, init: [name(t.initialization)], media };
}
// BOOK:end

const [url, kbps, count, out] = process.argv.slice(2);
if (!out) {
  console.error('usage: manifest.mjs URL KBPS COUNT OUT');
  process.exit(2);
}
const text = (await get(url)).toString();
const m = await (text.startsWith('#EXTM3U') ? hls : dash)(url, text, +kbps);
const chosen = m.media.slice(-count);
const data = Buffer.concat(await Promise.all([...m.init, ...chosen].map(get))); // in parallel
await writeFile(out, data);
console.log(`rendition ${m.rate} bit/s, ${chosen.length} of ${m.media.length} segments, `
  + `${data.length} bytes`);
