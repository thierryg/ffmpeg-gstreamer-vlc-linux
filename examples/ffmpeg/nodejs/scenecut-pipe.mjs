// scenecut-pipe.mjs: find the cuts of a video with the ffmpeg program and a pipe; no module.
// Usage: node scenecut-pipe.mjs FILE [THRESHOLD]
import { spawn, execFileSync } from "node:child_process";

const [url, limit = 25] = process.argv.slice(2);
if (!url) { console.error("usage: scenecut-pipe.mjs FILE [THRESHOLD]"); process.exit(2); }
const W = 160, H = 90, SIZE = W * H;

// BOOK:pipe
const rate = execFileSync("ffprobe", ["-v", "error", "-select_streams", "v:0", "-show_entries",
  "stream=avg_frame_rate", "-of", "csv=p=0", url], { encoding: "utf8" }).trim();
const [num, den] = rate.split("/").map(Number);

// An argument list, never a shell string: the file name cannot be executed as code.
const ff = spawn("ffmpeg", ["-v", "error", "-nostdin", "-i", url, "-map", "0:v:0",
  "-vf", `scale=${W}:${H}:flags=area,format=gray`, "-f", "rawvideo", "pipe:1"],
  { stdio: ["ignore", "pipe", "inherit"] });
const done = new Promise((ok) => ff.on("close", ok));

let rest = Buffer.alloc(0), before = null, n = 0, cuts = 0;
for await (const chunk of ff.stdout) {          // back pressure: ffmpeg waits when we are slow
  rest = Buffer.concat([rest, chunk]);
  while (rest.length >= SIZE) {                 // the pipe does not keep the frame borders
    const now = Buffer.from(rest.subarray(0, SIZE));
    rest = rest.subarray(SIZE);
    if (before) {
      let sum = 0;
      for (let i = 0; i < SIZE; i++) sum += Math.abs(now[i] - before[i]);
      if (sum / SIZE > limit) {
        console.log(`cut at ${(n * den / num).toFixed(3)} s ` +
                    `(difference ${(sum / SIZE).toFixed(1)})`);
        cuts++;
      }
    }
    before = now;
    n++;
  }
}
const code = await done;
console.log(`${n} frames, ${cuts} cuts`);
process.exit(code ?? 1);
// BOOK:end
