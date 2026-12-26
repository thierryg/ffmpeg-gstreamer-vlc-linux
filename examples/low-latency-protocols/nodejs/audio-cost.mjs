#!/usr/bin/env node
/** Bandwidth of an audio stream over RTP: codec, packet time, headers.
 *    audio-cost.mjs            table of the usual combinations
 *    audio-cost.mjs KBPS PTIME_MS [srtp] [ipv6]
 */
// BOOK:cost
const cost = (kbps, ptime, { srtp = false, ipv6 = false, ethernet = true } = {}) => {
  const payload = kbps * ptime / 8;                              // bytes in one packet
  const headers = 12 + 8 + (ipv6 ? 40 : 20) + (srtp ? 10 : 0)    // RTP, UDP, IP, SRTP tag
    + (ethernet ? 38 : 0);                                       // with preamble and gap
  const size = Math.max(payload + headers, ethernet ? 84 : 0);   // smallest Ethernet frame
  return { payload, pps: 1000 / ptime, kbps: size * 8 / ptime, efficiency: payload / size };
};
// BOOK:end
const args = process.argv.slice(2);
if (args.length) {
  console.log(cost(+args[0], +args[1], { srtp: args.includes('srtp'), ipv6: args.includes('ipv6') }));
} else {
  const rows = [['Opus voice', 24, 20], ['Opus voice', 24, 60], ['Opus music', 128, 20], ['Opus low delay', 96, 5],
    ['G.711', 64, 20], ['G.722', 64, 20], ['L16 mono 48 kHz', 768, 1], ['L24 stereo 48 kHz', 2304, 1],
    ['L24 stereo 48 kHz', 2304, 0.125], ['L24, 8 channels', 9216, 0.125]];
  console.log('| Stream | Packet time | Payload | Packets/s | Codec kbit/s | On the wire kbit/s | Efficiency |');
  console.log('|---|---|---|---|---|---|---|');
  for (const [name, k, p] of rows) {
    const c = cost(k, p, { srtp: name.startsWith('Opus') });
    console.log(`| ${name} | ${p} ms | ${c.payload} bytes | ${Math.round(c.pps)} | ${k} | ${c.kbps.toFixed(0)} | `
      + `${(100 * c.efficiency).toFixed(0)} % |`);
  }
}
