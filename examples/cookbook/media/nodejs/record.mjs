// record.mjs URI OUT.flac [LIMIT]: decodes at real speed, records. Ctrl-C or LIMIT stops cleanly.
import gi from 'node-gtk';

const Gst = gi.require('Gst', '1.0');
Gst.init(null);

// BOOK:bus
/** Resolves after the end of stream; rejects with the error of an element. */
function run(pipeline, limit) {
  const bus = pipeline.getBus();
  const wanted = Gst.MessageType.EOS | Gst.MessageType.ERROR | Gst.MessageType.TAG;
  const stop = () => {
    console.log('stop: end of stream sent');
    pipeline.sendEvent(Gst.Event.newEos());
  };
  process.once('SIGINT', stop);                    // the second Ctrl-C has the default effect
  const timer = limit && setTimeout(stop, limit * 1000);
  return new Promise((resolve, reject) => {
    pipeline.setState(Gst.State.PLAYING);
    // The bus is a queue. Polling keeps the event loop of Node.js free; no GLib loop is needed.
    const poll = setInterval(() => {
      for (let m; (m = bus.popFiltered(wanted));) {
        if (m.type === Gst.MessageType.TAG) {
          const [found, title] = m.parseTag().getString('title');
          if (found) console.log('title:', title);
          continue;
        }
        clearInterval(poll);
        clearTimeout(timer);
        if (m.type === Gst.MessageType.EOS) return resolve();
        const [error, debug] = m.parseError();
        return reject(new Error(`${error.message}\n  ${debug}`));
      }
    }, 50);
  }).finally(() => pipeline.setState(Gst.State.NULL));
}
// BOOK:end

const [uri, out, limit] = process.argv.slice(2);
if (!out) { console.error('usage: record.mjs URI OUT.flac [LIMIT]'); process.exit(2); }
const p = Gst.parseLaunch('uridecodebin3 name=in ! audioconvert ! clocksync'
  + ' ! flacenc ! filesink name=out');
p.getByName('in').uri = uri;
p.getByName('out').location = out;
await run(p, Number(limit)).catch(e => {
  console.error('error:', e.message);
  process.exitCode = 1;
});
process.exit();
