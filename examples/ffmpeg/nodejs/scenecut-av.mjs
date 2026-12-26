// scenecut-av.mjs: find the cuts of a video with node-av (libav* inside the process).
// Usage: node scenecut-av.mjs FILE [THRESHOLD]      needs Node.js 22.18 or later
import { Decoder, Demuxer, FilterAPI } from "node-av/api";

const [url, limit = 25] = process.argv.slice(2);

// BOOK:av
const input = await Demuxer.open(url);
const stream = input.video();
const decoder = await Decoder.create(stream);
const filter = FilterAPI.create("scale=160:90:flags=area,format=gray");
const { num, den } = stream.timeBase;

let before = null, n = 0, cuts = 0;
for await (const frame of filter.frames(decoder.frames(input.packets(stream.index)))) {
  if (!frame) continue;                         // end-of-stream mark
  const now = Buffer.from(frame.toBuffer());
  if (before) {
    let sum = 0;
    for (let i = 0; i < now.length; i++) sum += Math.abs(now[i] - before[i]);
    if (sum / now.length > limit) {
      const t = Number(frame.pts) * num / den;
      console.log(`cut at ${t.toFixed(3)} s (difference ${(sum / now.length).toFixed(1)})`);
      cuts++;
    }
  }
  before = now;
  n++;
  frame.free();                                 // do not wait for the garbage collector
}
filter.close();
decoder.close();
await input.close();                            // Node.js 24: "await using" does this for you
console.log(`${n} frames, ${cuts} cuts`);
// BOOK:end
