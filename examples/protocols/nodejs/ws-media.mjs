// ws-media.mjs: live fragmented MP4 to a browser through WebSocket (RFC 6455), no dependency.
//   node ws-media.mjs serve PORT < fragmented.mp4     a page for Media Source Extensions at /
//   node ws-media.mjs pull PORT SECONDS > out.mp4     test client
import { createHash, randomBytes } from 'node:crypto';
import http from 'node:http';

const PAGE = `<!doctype html><video id=v autoplay muted controls></video><script>
const ms = new MediaSource(), q = []; v.src = URL.createObjectURL(ms);
ms.onsourceopen = () => {
  const sb = ms.addSourceBuffer('video/mp4; codecs="avc1.42c01f"');
  const pump = () => { if (q.length && !sb.updating) sb.appendBuffer(q.shift()); };
  sb.onupdateend = () => {
    pump();                                          // stay close to the live edge
    if (v.buffered.length && v.buffered.end(0) - v.currentTime > .5) v.currentTime = v.buffered.end(0) - .1;
  };
  const ws = new WebSocket('ws://' + location.host + '/live'); ws.binaryType = 'arraybuffer';
  ws.onmessage = e => { q.push(e.data); pump(); };
};</script>`;

// BOOK:ws
/** One unmasked binary frame (server to client). */
function frame(data) {
  const n = data.length;
  const long = b => (b.writeBigUInt64BE(BigInt(n)), b);
  const h = n < 126 ? Buffer.from([0x82, n])
    : n < 65536 ? Buffer.from([0x82, 126, n >> 8, n & 255])
    : Buffer.concat([Buffer.from([0x82, 127]), long(Buffer.alloc(8))]);
  return Buffer.concat([h, data]);
}

/** Split a byte stream into MP4 boxes; yields [type, box]. */
async function* boxes(stream) {
  let b = Buffer.alloc(0);
  for await (const c of stream) {
    b = Buffer.concat([b, c]);
    while (b.length >= 8 && b.length >= b.readUInt32BE(0)) {
      const n = b.readUInt32BE(0);
      yield [b.toString('latin1', 4, 8), b.subarray(0, n)];
      b = b.subarray(n);
    }
  }
}

async function serve(port) {
  const clients = new Set();
  let init = Buffer.alloc(0), moof = null, skipped = 0;
  const server = http.createServer((q, r) => r.setHeader('Content-Type', 'text/html').end(PAGE));
  server.on('upgrade', (req, s) => {
    const accept = createHash('sha1')
      .update(req.headers['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11')
      .digest('base64');
    s.write('HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n'
      + `Sec-WebSocket-Accept: ${accept}\r\n\r\n`);
    s.setNoDelay(true);
    if (init.length) s.write(frame(init));
    clients.add(s);
    s.on('error', () => {}).on('close', () => clients.delete(s));
  });
  server.listen(port, '127.0.0.1');
  for await (const [type, box] of boxes(process.stdin)) {
    if (type === 'ftyp' || type === 'moov') { init = Buffer.concat([init, box]); continue; }
    if (type === 'moof') { moof = box; continue; }
    if (type !== 'mdat') continue;
    const f = frame(Buffer.concat([moof, box]));       // one fragment = one message
    for (const s of clients)                           // slow client: skip, do not queue
      if (s.writableLength < 1 << 20) s.write(f); else skipped++;
  }
  console.error(`end of input, fragments skipped for slow clients: ${skipped}`);
  for (const s of clients) s.end(Buffer.from([0x88, 0]));  // close frame
  server.close();
}
// BOOK:end

function pull(port, seconds) {
  const req = http.get({ port, host: '127.0.0.1', path: '/live', headers: {
    Connection: 'Upgrade', Upgrade: 'websocket', 'Sec-WebSocket-Version': 13,
    'Sec-WebSocket-Key': randomBytes(16).toString('base64') } });
  req.on('upgrade', (res, s, head) => {
    let b = head, messages = 0;
    const parse = () => {
      for (;;) {
        if (b.length < 2) return;
        let n = b[1] & 127, o = 2;
        if (n === 126) { if (b.length < 4) return; n = b.readUInt16BE(2); o = 4; }
        else if (n === 127) { if (b.length < 10) return; n = Number(b.readBigUInt64BE(2)); o = 10; }
        if (b.length < o + n) return;
        if ((b[0] & 15) === 8) return s.end();
        process.stdout.write(b.subarray(o, o + n)); messages++;
        b = b.subarray(o + n);
      }
    };
    s.on('data', d => { b = Buffer.concat([b, d]); parse(); });
    s.on('close', () => console.error(`client: ${messages} messages`));
    parse();
    setTimeout(() => s.end(), seconds * 1000);
  });
}

const [mode, port, sec] = process.argv.slice(2);
if (mode === 'serve') await serve(+port); else pull(+port, +sec);
