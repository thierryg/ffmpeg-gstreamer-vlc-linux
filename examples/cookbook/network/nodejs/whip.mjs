#!/usr/bin/env node
/** Forward an RTP stream (Opus, UDP) to a WHIP server, with werift (TypeScript, no native code).
 *    whip.mjs RTP_PORT URL [TOKEN] */
import dgram from 'node:dgram';
import { MediaStreamTrack, RTCPeerConnection, RTCRtpCodecParameters } from 'werift';

const opus = new RTCRtpCodecParameters({ mimeType: 'audio/opus', clockRate: 48000, channels: 2 });

// BOOK:whip
async function publish(url, token) {
  const pc = new RTCPeerConnection({
    iceServers: [], // the default is a public STUN server
    codecs: { audio: [opus] },
    ...(process.env.LOOPBACK && { iceAdditionalHostAddresses: ['127.0.0.1'] }),
  });
  const track = new MediaStreamTrack({ kind: 'audio' });
  pc.addTransceiver(track, { direction: 'sendonly' });
  pc.connectionStateChange.subscribe(s => console.error('connection:', s));
  await pc.setLocalDescription(await pc.createOffer()); // waits for the candidates
  const headers = {
    'Content-Type': 'application/sdp',
    ...(token && { Authorization: `Bearer ${token}` }),
  };
  const r = await fetch(url, { method: 'POST', headers, body: pc.localDescription.sdp });
  if (r.status !== 201) throw new Error(`WHIP: ${r.status} ${await r.text()}`);
  await pc.setRemoteDescription({ type: 'answer', sdp: await r.text() });
  const resource = new URL(r.headers.get('location'), url);
  return {
    track,
    leave: async () => {
      await fetch(resource, { method: 'DELETE' }).catch(() => {});
      await pc.close();
    },
  };
}
// BOOK:end

const [port, url, token] = process.argv.slice(2);
if (!url) {
  console.error('usage: whip.mjs RTP_PORT URL [TOKEN]');
  process.exit(2);
}
const { track, leave } = await publish(url, token);
const socket = dgram.createSocket('udp4');
socket.on('message', p => track.writeRtp(p)); // the header is rewritten
socket.bind(+port, '127.0.0.1');
process.once('SIGINT', async () => {
  socket.close();
  await leave();
  process.exit(0);
});
