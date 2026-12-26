#!/usr/bin/env node
/** bench.mjs: measure a command (needs native.node).
 *    bench.mjs [-w WARM-UPS] [-n RUNS] COMMAND [ARGUMENT...]  */
import { createRequire } from 'node:module';

const native = createRequire(import.meta.url)(process.env.NATIVE ?? './native.node');

// BOOK:bench
/** child_process has no CPU time and no memory of the child. The addon calls wait4(). It blocks
 *  the event loop on purpose: another task of this process would disturb the measurement. */
function run(argv) {
  const start = process.hrtime.bigint();
  const [status, cpu, rss] = native.measure(argv);
  const wall = Number(process.hrtime.bigint() - start) / 1e6;
  if (status) throw new Error(`${argv[0]}: status ${status}`);
  return { wall, cpu, rss };
}

function measure(argv, warm, runs) {
  for (let i = 0; i < warm; i++) run(argv);
  const all = Array.from({ length: runs }, () => run(argv));
  const sorted = key => all.map(s => +s[key].toFixed(1)).sort((a, b) => a - b);  // numbers
  const wall = sorted('wall');
  return { runs, wall_ms: [wall[0], wall[runs >> 1], wall.at(-1)],
    cpu_ms: sorted('cpu')[runs >> 1],
    rss_mib: sorted('rss').at(-1) };
}
// BOOK:end

const args = process.argv.slice(2), o = { '-w': 1, '-n': 10 };
while (args[0] in o) o[args.shift()] = +args.shift();
console.log(JSON.stringify(measure(args, o['-w'], o['-n'])));
