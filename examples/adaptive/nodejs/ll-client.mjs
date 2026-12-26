// ll-client.mjs: Low-Latency HLS client. Follows the live edge with blocking playlist reload and
// the preload hint, and writes a playable MP4 to stdout.
//   node ll-client.mjs URL SECONDS [HOLD_PARTS] > out.mp4
const [url, seconds, hold = '1'] = process.argv.slice(2);
const abs = u => new URL(u, url).href;
const attrs = s => Object.fromEntries([...s.matchAll(/([A-Z-]+)=("[^"]*"|[^,]*)/g)]
  .map(m => [m[1], m[2].replace(/"/g, '')]));

// BOOK:parse
function parse(text) {
  const p = { parts: [], msn: 0, end: false };
  let part = 0;
  for (const l of text.split('\n')) {
    const [tag, rest] = [l.split(':')[0], l.slice(l.indexOf(':') + 1)];
    if (tag === '#EXT-X-MEDIA-SEQUENCE') p.msn = +rest;
    else if (tag === '#EXT-X-MAP') p.map = attrs(rest).URI;
    else if (tag === '#EXT-X-PART') p.parts.push({ msn: p.msn, part: part++, ...attrs(rest) });
    else if (tag === '#EXT-X-PRELOAD-HINT') p.hint = attrs(rest).URI;
    else if (tag === '#EXT-X-ENDLIST') p.end = true;
    else if (l && !l.startsWith('#')) { p.msn++; part = 0; }      // a segment URI closes it
  }
  p.next = { msn: p.msn, part };                                  // first part that is missing
  return p;
}
// BOOK:end

// BOOK:follow
const get = async u => {
  const r = await fetch(abs(u));
  if (!r.ok) throw new Error(`${r.status} ${u}`);
  return r;
};
let pl = parse(await (await get(url)).text());
process.stdout.write(Buffer.from(await (await get(pl.map)).arrayBuffer()));
// Start at the last independent part, at least HOLD parts behind the edge
let i = Math.max(0, pl.parts.length - +hold);
while (i > 0 && !pl.parts[i].INDEPENDENT) i--;
let last = null, requests = 2, n = 0;
const key = p => p.msn * 1000 + p.part, stop = Date.now() + seconds * 1000;
let hinted = null;
for (const p of pl.parts.slice(i)) await play(p);
async function play(p) {
  const body = hinted?.uri === p.URI ? hinted.body : get(p.URI).then(r => r.arrayBuffer());
  process.stdout.write(Buffer.from(await body));
  last = key(p); n++; requests++;
}
while (!pl.end && Date.now() < stop) {
  // Request the next part before it exists: the answer starts when the encoder has produced it
  if (pl.hint) hinted = { uri: pl.hint, body: get(pl.hint).then(r => r.arrayBuffer()) };
  hinted?.body.catch(() => {});
  const { msn, part } = pl.next;
  pl = parse(await (await get(`${url}?_HLS_msn=${msn}&_HLS_part=${part}`)).text());
  requests++;
  for (const p of pl.parts) if (key(p) > last) await play(p);
}
// BOOK:end
console.error(`client: ${n} parts, ${requests} requests`);
process.exit(0);
