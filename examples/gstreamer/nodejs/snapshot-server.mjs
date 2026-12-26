// snapshot-server.mjs: http://localhost:PORT/snapshot.jpg gives the current picture of a pipeline,
// http://localhost:PORT/pipeline.dot gives its graph.
//   node snapshot-server.mjs [PORT] [SOURCE DESCRIPTION]
// node-gtk loads the introspection data of GStreamer: the names are those of the C API in camelCase.
import http from 'node:http';
import gi from 'node-gtk';

const Gst = gi.require('Gst', '1.0');
const GstApp = gi.require('GstApp', '1.0');     // adds the methods of appsink
void GstApp;
Gst.init(null);

const port = Number(process.argv[2] ?? 8090);
const source = process.argv[3] ?? 'videotestsrc is-live=true pattern=ball';

// BOOK:pipeline
// The streaming threads must never call JavaScript: no pad probe, no "new-sample" signal.
// appsink keeps only the newest picture, and JavaScript pulls it when a client asks.
const pipeline = Gst.parseLaunch(`${source} ! videoconvertscale ! video/x-raw,width=640,height=360
    ! videorate ! video/x-raw,framerate=5/1 ! jpegenc quality=85
    ! appsink name=out max-buffers=1 drop=true sync=false`);
const sink = pipeline.getByName('out');
const bus = pipeline.getBus();
pipeline.setState(Gst.State.PLAYING);

function snapshot() {
  const sample = sink.tryPullSample(1e9);       // wait 1 s at most, in nanoseconds
  if (!sample) return null;
  const buffer = sample.getBuffer();
  return Buffer.from(buffer.extractDup(0, buffer.getSize()));
}

const watch = setInterval(() => {               // the bus is a queue: polling is enough
  const msg = bus.popFiltered(Gst.MessageType.ERROR | Gst.MessageType.EOS);
  if (msg) {
    console.error(msg.type === Gst.MessageType.ERROR ? msg.parseError()[0].message
                                                     : 'end of stream');
    stop(1);
  }
}, 200);
// BOOK:end

const server = http.createServer((req, res) => {
  if (req.url === '/snapshot.jpg') {
    const jpeg = snapshot();
    if (!jpeg) return res.writeHead(503).end('no picture\n');
    res.writeHead(200, { 'Content-Type': 'image/jpeg', 'Cache-Control': 'no-store' }).end(jpeg);
  } else if (req.url === '/pipeline.dot') {
    res.writeHead(200, { 'Content-Type': 'text/vnd.graphviz' })
      .end(Gst.debugBinToDotData(pipeline, Gst.DebugGraphDetails.ALL));
  } else {
    res.writeHead(404).end();
  }
});
server.listen(port, '127.0.0.1', () => console.log(`http://localhost:${port}/snapshot.jpg`));

function stop(code = 0) {
  clearInterval(watch);
  server.close();
  pipeline.setState(Gst.State.NULL);
  process.exit(code);
}
process.on('SIGINT', () => stop());
process.on('SIGTERM', () => stop());
