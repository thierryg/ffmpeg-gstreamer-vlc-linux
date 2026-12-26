// player.mjs: LibVLC from Node.js through FFI (koffi), without native code to compile.
//   npm install && node player.mjs FILE
import koffi from 'koffi';

// BOOK:ffi
const lib = koffi.load('libvlc.so.5');
koffi.pointer('Inst', koffi.opaque());          // opaque C types, with short names
koffi.pointer('Media', koffi.opaque());
koffi.pointer('Player', koffi.opaque());

const f = {
  version: lib.func('const char *libvlc_get_version()'),
  create: lib.func('Inst libvlc_new(int argc, const char **argv)'),
  release: lib.func('void libvlc_release(Inst)'),
  mediaPath: lib.func('Media libvlc_media_new_path(Inst, const char *path)'),
  mediaRelease: lib.func('void libvlc_media_release(Media)'),
  player: lib.func('Player libvlc_media_player_new_from_media(Media)'),
  playerRelease: lib.func('void libvlc_media_player_release(Player)'),
  play: lib.func('int libvlc_media_player_play(Player)'),
  stop: lib.func('void libvlc_media_player_stop(Player)'),
  state: lib.func('int libvlc_media_player_get_state(Player)'),
  time: lib.func('int64_t libvlc_media_player_get_time(Player)'),
  length: lib.func('int64_t libvlc_media_player_get_length(Player)'),
};
const STATES = ['idle', 'opening', 'buffering', 'playing', 'paused', 'stopped', 'ended', 'error'];
// BOOK:end

// BOOK:play
if (process.argv.length !== 3) { console.error('usage: player.mjs FILE'); process.exit(2); }
console.log('LibVLC', f.version());
const args = ['--quiet', '--vout=vdummy', '--aout=adummy'];
const vlc = f.create(args.length, args);
if (!vlc) throw new Error('libvlc_new failed');
const media = f.mediaPath(vlc, process.argv[2]);
const mp = f.player(media);
f.mediaRelease(media);
f.play(mp);

// The event loop polls the state. Event callbacks arrive in foreign threads: koffi can relay
// them, but polling at 10 Hz is simpler and enough for a user interface.
let last = -1;
const timer = setInterval(() => {
  const s = f.state(mp);
  if (s !== last) console.log(STATES[s], `${f.time(mp)} / ${f.length(mp)} ms`);
  last = s;
  if (s !== 6 && s !== 7) return;
  clearInterval(timer);
  f.stop.async(mp, () => {                      // stop() blocks: run it in a worker thread
    f.playerRelease(mp);
    f.release(vlc);
    process.exitCode = s === 6 ? 0 : 1;
  });
}, 100);
// BOOK:end
