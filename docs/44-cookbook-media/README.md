# Six Languages, One Task: Media

The previous chapters explain one library at a time. This chapter takes the opposite view: five tasks that almost every media application contains, each one written in C, C++23, Go, Rust, Python 3, and Node.js. Read the theory of a task, then the code in your language, then the code in another one: the differences show what the language does for you, and what it hides.

All programs are in `examples/cookbook/media/`. They have the same arguments and the same exit status in all languages, therefore one test checks them all.

## Where to find each subject

| Subject | Program, in the six languages |
|---|---|
| Probe a file | `probe` |
| Transcode with progress and cancellation | `convert` |
| Hardware encoder with fallback | `hwpick` |
| Pipeline, bus, clean end | `record` |
| `appsink` and `appsrc` | `frames` |

The files are `c/NAME.c`, `cpp/NAME.cpp`, `go/NAME/main.go`, `rust/ff/src/NAME.rs` for FFmpeg and `rust/gst/src/NAME.rs` for GStreamer, `python/NAME.py`, and `nodejs/NAME.mjs`.

Three subjects already have their six versions, or their explanation, in other chapters:

| Subject | Chapter | Directory |
|---|---|---|
| Decode each frame with libav* | [Chapter 8](../08-ffmpeg-programming/README.md) | `examples/ffmpeg/{c,cpp,go,rust,python,nodejs}` |
| Write a GStreamer plug-in: C, Rust, Python | [Chapter 12](../12-gstreamer-plugins/README.md) | `examples/gstreamer/` |
| Play with LibVLC | [Chapter 15](../15-vlc-programming/README.md) | `examples/vlc/{c,cpp,go,rust,python,nodejs}` |

A plug-in in Go or in Node.js is not a good idea: the first one brings a second garbage collector and scheduler into each program that loads it, and the second one a complete JavaScript engine.

### Build

```bash
cd examples/cookbook/media
make -C c && make -C cpp
cd go && go mod tidy && go build -o ../bin/ ./... ; cd ..      # go-astiav needs FFmpeg 8 or later
cd rust/ff && cargo build --release ; cd ../gst && cargo build --release ; cd ../..
python3 -m venv --system-site-packages v && v/bin/pip install av numpy
cd nodejs && npm install                                       # node-gtk: only for record.mjs
```

`node-gtk` is compiled during the installation and needs `libgirepository1.0-dev`, `libcairo2-dev`, and `python3-setuptools`.

## Task 1: probe a file

A container announces its streams in a header, but the header is often incomplete. An MPEG-TS stream has no duration, and the pixel format of H.264 is inside the video data. `avformat_find_stream_info()` therefore reads and sometimes decodes the beginning of the file.

```mermaid
---
title: From a name to a description
---
flowchart LR
  U[File or URL]:::net --> O["avformat_open_input: finds the demuxer, reads the header"]:::kernel
  O --> F["avformat_find_stream_info: reads up to 5 MB, 5 s"]:::kernel
  F --> S["streams: codec, size, rate, time base"]:::good
  O -->|"ENOENT, invalid data, 401, timeout"| E[Error code]:::bad
```

```text
$ probe in.mp4
mov,mp4,m4a,3gp,3g2,mj2, 4.00 s, 7636 kbit/s
#0 h264 1280x720 yuv420p 30.00 fps
#1 aac 48000 Hz 2 channels
$ probe random.mp4 ; echo $?
random.mp4: Invalid data found when processing input
1
```

**C.** The complete reference: four calls, and one function that closes everything.

```c file=examples/cookbook/media/c/probe.c tag=probe
    AVFormatContext *f = NULL;
    int r = avformat_open_input(&f, argv[1], NULL, NULL);
    if (r >= 0)
        r = avformat_find_stream_info(f, NULL);     /* decodes a little when it is necessary */
    if (r < 0) {
        fprintf(stderr, "%s: %s\n", argv[1], av_err2str(r));
        avformat_close_input(&f);
        return 1;
    }
    double d = f->duration == AV_NOPTS_VALUE ? 0 : (double)f->duration / AV_TIME_BASE;
    printf("%s, %.2f s, %lld kbit/s\n", f->iformat->name, d, (long long)f->bit_rate / 1000);
    for (unsigned i = 0; i < f->nb_streams; i++) {
        const AVCodecParameters *p = f->streams[i]->codecpar;
        printf("#%u %s", i, avcodec_get_name(p->codec_id));
        if (p->codec_type == AVMEDIA_TYPE_VIDEO)
            printf(" %dx%d %s %.2f fps", p->width, p->height,
                   av_get_pix_fmt_name(p->format), av_q2d(f->streams[i]->avg_frame_rate));
        else if (p->codec_type == AVMEDIA_TYPE_AUDIO)
            printf(" %d Hz %d channels", p->sample_rate, p->ch_layout.nb_channels);
        puts("");
    }
    avformat_close_input(&f);
```

**C++23.** The deleter closes the file on every path, and `std::expected` carries the text of the error.

```cpp file=examples/cookbook/media/cpp/probe.cpp tag=probe
struct Close { void operator()(AVFormatContext *f) const { avformat_close_input(&f); } };
using Input = std::unique_ptr<AVFormatContext, Close>;

std::expected<Input, std::string> open(const char *url) {
    const auto fail = [](int e) {
        char b[AV_ERROR_MAX_STRING_SIZE];
        return std::unexpected(std::string(av_make_error_string(b, sizeof b, e)));
    };
    AVFormatContext *raw = nullptr;
    if (int r = avformat_open_input(&raw, url, nullptr, nullptr); r < 0) return fail(r);
    Input in(raw);                                         // closed on every path from here
    if (int r = avformat_find_stream_info(raw, nullptr); r < 0) return fail(r);
    return in;
}

void show(const AVFormatContext &f) {
    const double d = f.duration == AV_NOPTS_VALUE ? 0 : double(f.duration) / AV_TIME_BASE;
    std::println("{}, {:.2f} s, {} kbit/s", f.iformat->name, d, f.bit_rate / 1000);
    for (const AVStream *s : std::span(f.streams, f.nb_streams)) {
        const auto &p = *s->codecpar;
        std::print("#{} {}", s->index, avcodec_get_name(p.codec_id));
        if (p.codec_type == AVMEDIA_TYPE_VIDEO)
            std::print(" {}x{} {} {:.2f} fps", p.width, p.height,
                       av_get_pix_fmt_name(AVPixelFormat(p.format)), av_q2d(s->avg_frame_rate));
        else if (p.codec_type == AVMEDIA_TYPE_AUDIO)
            std::print(" {} Hz {} channels", p.sample_rate, p.ch_layout.nb_channels);
        std::println("");
    }
}
```

**Go.** `defer` replaces the deleters. `AvgFrameRate()` is a rational number, as in C.

```go file=examples/cookbook/media/go/probe/main.go tag=probe
func probe(url string) error {
	f := astiav.AllocFormatContext()
	defer f.Free()
	if err := f.OpenInput(url, nil, nil); err != nil {
		return err
	}
	defer f.CloseInput()
	if err := f.FindStreamInfo(nil); err != nil {
		return err
	}
	fmt.Printf("%s, %.2f s, %d kbit/s\n", f.InputFormat().Name(),
		float64(f.Duration())/float64(astiav.TimeBase), f.BitRate()/1000)
	for _, s := range f.Streams() {
		p := s.CodecParameters()
		fmt.Printf("#%d %s", s.Index(), p.CodecID().Name())
		switch p.MediaType() {
		case astiav.MediaTypeVideo:
			fmt.Printf(" %dx%d %s %.2f fps", p.Width(), p.Height(),
				p.PixelFormat().Name(), s.AvgFrameRate().Float64())
		case astiav.MediaTypeAudio:
			fmt.Printf(" %d Hz %d channels", p.SampleRate(), p.ChannelLayout().Channels())
		}
		fmt.Println()
	}
	return nil
}

```

**Rust.** The `?` operator returns the error; `Drop` closes the file. The crate has no direct access to the width in the parameters, thus a decoder context is created.

```rust file=examples/cookbook/media/rust/ff/src/probe.rs tag=probe
fn probe(url: &str) -> Result<(), ff::Error> {
    let f = ff::format::input(url)?;            // opens and reads the stream information
    println!("{}, {:.2} s, {} kbit/s", f.format().name(),
             f.duration() as f64 / f64::from(ff::ffi::AV_TIME_BASE), f.bit_rate() / 1000);
    for s in f.streams() {
        let p = s.parameters();
        print!("#{} {}", s.index(), p.id().name());
        let ctx = ff::codec::context::Context::from_parameters(p.clone())?;
        match p.medium() {
            ff::media::Type::Video => {
                let v = ctx.decoder().video()?;
                let pix = v.format().descriptor().map_or("?", |d| d.name());
                print!(" {}x{} {pix} {:.2} fps", v.width(), v.height(),
                       f64::from(s.avg_frame_rate()));
            }
            ff::media::Type::Audio => {
                let a = ctx.decoder().audio()?;
                print!(" {} Hz {} channels", a.rate(), a.channels());
            }
            _ => (),
        }
        println!();
    }
    Ok(())
}
```

**Python 3.** PyAV raises exceptions. The `with` statement closes the file.

```python file=examples/cookbook/media/python/probe.py tag=probe
def probe(url):
    with av.open(url) as f:
        seconds = (f.duration or 0) / av.time_base
        print(f"{f.format.name}, {seconds:.2f} s, {f.bit_rate // 1000} kbit/s")
        for s in f.streams:
            c = s.codec_context
            if s.type == "video":
                text = f"{c.width}x{c.height} {c.pix_fmt} {float(s.average_rate):.2f} fps"
            elif s.type == "audio":
                text = f"{c.sample_rate} Hz {c.layout.nb_channels} channels"
            else:
                text = s.type
            print(f"#{s.index} {c.name if c else '?'} {text}")


try:
    probe(sys.argv[1])
except av.FFmpegError as e:              # also an OSError when the file does not exist
    sys.exit(f"{sys.argv[1]}: {e.strerror}")
```

**Node.js.** No binding: `ffprobe` in a separate process. Most numbers of its JSON are **strings**, and a corrupted file cannot stop the server.

```javascript file=examples/cookbook/media/nodejs/probe.mjs tag=probe
import { execFile } from 'node:child_process';
import { promisify } from 'node:util';

const run = promisify(execFile);

export async function probe(file) {
  const { stdout } = await run('ffprobe', ['-v', 'error', '-of', 'json', '-show_format',
    '-show_streams', file], { maxBuffer: 1 << 24, timeout: 30_000 });
  return JSON.parse(stdout);
}

const rate = r => { const [n, d] = r.split('/').map(Number); return (n / (d || 1)).toFixed(2); };

export function describe({ format, streams }) {
  const lines = [`${format.format_name}, ${(+format.duration || 0).toFixed(2)} s, `    // strings!
    + `${Math.floor(format.bit_rate / 1000)} kbit/s`];
  for (const s of streams) {
    let text = `#${s.index} ${s.codec_name}`;
    if (s.codec_type === 'video')
      text += ` ${s.width}x${s.height} ${s.pix_fmt} ${rate(s.avg_frame_rate)} fps`;
    if (s.codec_type === 'audio') text += ` ${s.sample_rate} Hz ${s.channels} channels`;
    lines.push(text);
  }
  return lines.join('\n');
}
```


| Language | Library | Lines | Run time | Trap |
|---|---|---|---|---|
| C | libavformat | 36 | 25 ms | `avformat_close_input()` also after a failure of the second call |
| C++23 | libavformat | 51 | 32 ms | The buffer of `av_err2str()` is a temporary object of C: not valid C++ |
| Go | go-astiav 0.43 | 51 | 18 ms | Needs FFmpeg 8 or later: a different library from the other programs |
| Rust | ffmpeg-next 7.1 | 43 | 53 ms | The major version of the crate must be the one of FFmpeg |
| Python 3 | PyAV | 28 | 80 ms | `duration` and `average_rate` can be `None` |
| Node.js | `ffprobe` | 38 | 141 ms | `maxBuffer`: a file with many streams or chapters exceeds the default 1 MiB |

> [!WARNING]
> A file from an unknown person is an attack on the parsers. In a server, probe it in a separate process with limits ([Chapter 20](../20-quality-security-deployment/README.md)). In that case the binding has no advantage: call `ffprobe`, as the Node.js version does.

**Exercises.** 1. Print the language of each audio stream, from its metadata. 2. Give an HTTP address that never answers, and add a time limit: `rw_timeout` in the C API, the process limit elsewhere. 3. Find a file for which the average frame rate is `0/0`, and correct the program that fails.

## Task 2: transcode with progress, cancellation, and errors

[Chapter 8](../08-ffmpeg-programming/README.md) transcodes with the API. For complete files, a separate `ffmpeg` process is generally better: it isolates the crashes, it can be stopped, and its options are documented. The difficulty is the control of the process, and the same mistakes return in all languages.

```mermaid
---
title: Life of a controlled conversion
---
stateDiagram-v2
  [*] --> Running: spawn, output in .part-NAME
  Running --> Running: out_time_us on stdout
  Running --> Done: exit status 0
  Running --> Failed: other status, last line of stderr
  Running --> Stopping: Ctrl-C or time limit, SIGINT
  Stopping --> Canceled: ffmpeg closes its file and exits
  Stopping --> Canceled: SIGKILL after 10 s
  Done --> [*]: rename to NAME
  Failed --> [*]: delete .part-NAME
  Canceled --> [*]: delete .part-NAME
```

| Rule | Reason |
|---|---|
| Arguments in an array | A name such as `a; rm -rf b` stays a name |
| `-nostdin`, or a pipe on `stdin` | Otherwise `ffmpeg` reads the keyboard of your program |
| Read `stdout` and `stderr` at the same time, or send one to a file | A full pipe (64 KiB) stops `ffmpeg` forever |
| `-progress pipe:1`, not the status line | Stable `key=value` lines; `out_time_us` divided by the duration is the progress |
| Temporary name, then `rename()` | The final name appears only when the file is complete: `rename()` is atomic in one file system |
| `SIGINT` first | `ffmpeg` writes the end of the file; `SIGKILL` leaves an MP4 without index |
| A cancellation is not an error | Another status (130 here) and another message |

```text
$ convert in.mp4 out.mkv
 98 %
done
$ convert broken.mp4 out.mkv ; echo $?
ffmpeg failed (183): Error opening input files: Invalid data found when processing input
1
$ convert long.mp4 out.mkv 1 ; echo $? ; ls out.mkv
canceled
130
ls: cannot access 'out.mkv': No such file or directory
```

The last progress value is 98 % and not 100 %, because the progress counts what the encoder has already given to the muxer. Show 100 % only after the exit status.

**C.** `posix_spawnp()` needs no shell and no `fork()`. The errors go to a temporary file, which cannot block `ffmpeg`.

```c file=examples/cookbook/media/c/convert.c tag=run
static int run(char *const argv[], double total, FILE *errors)
{
    int fd[2], status;
    pid_t pid;
    posix_spawn_file_actions_t a;
    if (pipe(fd))
        return -1;
    posix_spawn_file_actions_init(&a);
    posix_spawn_file_actions_adddup2(&a, fd[1], 1);           /* -progress pipe:1 */
    posix_spawn_file_actions_adddup2(&a, fileno(errors), 2);  /* a file never blocks ffmpeg */
    posix_spawn_file_actions_addclose(&a, fd[0]);
    int r = posix_spawnp(&pid, argv[0], &a, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&a);
    close(fd[1]);
    if (r)
        return close(fd[0]), fprintf(errors, "%s: %s\n", argv[0], strerror(r)), -1;
    child = pid;
    if (canceled)                                             /* a signal before "child" */
        kill(pid, SIGINT);
    FILE *in = fdopen(fd[0], "r");
    char line[256];
    long long us;
    while (fgets(line, sizeof line, in))
        if (sscanf(line, "out_time_us=%lld", &us) == 1 && total > 0)
            fprintf(stderr, "\r%3.0f %%", us / 1e4 / total);
    fclose(in);
    while (waitpid(pid, &status, 0) < 0) { }                  /* EINTR */
    child = 0;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
```

**C++23.** The same calls with owners. `std::stop_token` is the standard form of a cancellation request. `waitid(WNOWAIT)` keeps the process number valid until the callback is destroyed.

```cpp file=examples/cookbook/media/cpp/convert.cpp tag=run
// Runs a command and gives each line of its standard output to "line".
std::expected<void, Failure> run(std::vector<std::string> args, std::stop_token stop,
                                 const std::function<void(std::string_view)> &line) {
    int out[2];
    File errors(tmpfile());
    if (!errors || pipe2(out, O_CLOEXEC)) return std::unexpected(Failure{-1, strerror(errno)});
    std::vector<char *> argv;
    for (auto &a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, out[1], 1);
    posix_spawn_file_actions_adddup2(&fa, fileno(errors.get()), 2);
    posix_spawnattr_t attr;                            // our blocked signals are inherited:
    sigset_t none;                                     // ffmpeg would never see SIGINT
    sigemptyset(&none);
    posix_spawnattr_init(&attr);
    posix_spawnattr_setsigmask(&attr, &none);
    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGMASK);
    pid_t pid;
    const int r = posix_spawnp(&pid, argv[0], &fa, &attr, argv.data(), environ);
    posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&fa);
    close(out[1]);
    File in(fdopen(out[0], "r"));
    if (r) return std::unexpected(Failure{-1, strerror(r)});
    int status = 0;
    {
        std::stop_callback on_stop(stop, [pid] { kill(pid, SIGINT); });
        for (char b[256]; fgets(b, sizeof b, in.get());) line(b);
        siginfo_t i;
        waitid(P_PID, pid, &i, WEXITED | WNOWAIT);     // the pid stays valid for the callback
    }
    waitpid(pid, &status, 0);
    if (status == 0) return {};
    std::string last;
    rewind(errors.get());
    for (char b[512]; fgets(b, sizeof b, errors.get());) last = b;
    return std::unexpected(Failure{WIFEXITED(status) ? WEXITSTATUS(status) : -1, last});
}
```

**Go.** `os/exec` manages the threads of the pipes, the cancellation, and the last resort after 10 seconds.

```go file=examples/cookbook/media/go/convert/main.go tag=run
func convert(ctx context.Context, in, out string, progress func(us float64)) error {
	tmp := filepath.Join(filepath.Dir(out), ".part-"+filepath.Base(out))
	defer os.Remove(tmp) // no effect after the rename
	cmd := exec.CommandContext(ctx, "ffmpeg", "-nostdin", "-y", "-v", "error",
		"-progress", "pipe:1", "-i", in, "-c:v", "libx264", "-c:a", "aac", tmp)
	cmd.Cancel = func() error { return cmd.Process.Signal(syscall.SIGINT) } // default: SIGKILL
	cmd.WaitDelay = 10 * time.Second                                        // then SIGKILL
	var stderr bytes.Buffer // a goroutine of os/exec reads it: no deadlock
	cmd.Stderr = &stderr
	stdout, err := cmd.StdoutPipe()
	if err != nil {
		return err
	}
	if err := cmd.Start(); err != nil {
		return err
	}
	for sc := bufio.NewScanner(stdout); sc.Scan(); { // read to the end before Wait
		if v, ok := strings.CutPrefix(sc.Text(), "out_time_us="); ok {
			if us, err := strconv.ParseFloat(v, 64); err == nil { // "N/A" at the start
				progress(us)
			}
		}
	}
	err = cmd.Wait()
	if ctx.Err() != nil {
		return ctx.Err()
	}
	if err != nil {
		lines := strings.Split(strings.TrimSpace(stderr.String()), "\n")
		return fmt.Errorf("ffmpeg failed (%w): %s", err, lines[len(lines)-1])
	}
	return os.Rename(tmp, out)
}

```

**Rust.** The standard library has no function to send `SIGINT`. The program uses the keyboard command of `ffmpeg` instead: it writes `q` in its standard input.

```rust file=examples/cookbook/media/rust/ff/src/convert.rs tag=run
fn convert(input: &str, out: &Path, limit: Option<u64>, progress: impl Fn(f64))
        -> Result<(), Failure> {
    let failed = |e: io::Error| Failure::Failed(e.to_string());
    let name = out.file_name().unwrap_or_default().to_string_lossy();
    let tmp = out.with_file_name(format!(".part-{name}"));
    let mut child = Command::new("ffmpeg")
        .args(["-y", "-v", "error", "-progress", "pipe:1", "-i", input])
        .args(["-c:v", "libx264", "-c:a", "aac"])
        .arg(&tmp)
        .stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::piped())
        .spawn().map_err(failed)?;
    let (mut stdin, mut stderr) = (child.stdin.take().unwrap(), child.stderr.take().unwrap());
    let errors = thread::spawn(move || {               // both pipes must be read at the same time
        let mut s = String::new();
        let _ = stderr.read_to_string(&mut s);
        s
    });
    let canceled = Arc::new(AtomicBool::new(false));
    let flag = canceled.clone();
    thread::spawn(move || {
        match limit {
            Some(s) => thread::sleep(Duration::from_secs(s)),
            None => {                                  // end of the input: no cancellation
                if !io::stdin().lines().map_while(Result::ok).any(|l| l == "q") { return }
            }
        }
        flag.store(stdin.write_all(b"q").is_ok(), SeqCst);   // an error: ffmpeg has finished
    });
    for line in BufReader::new(child.stdout.take().unwrap()).lines().map_while(Result::ok) {
        if let Some(Ok(us)) = line.strip_prefix("out_time_us=").map(str::parse) { progress(us) }
    }
    let status = child.wait().map_err(failed)?;
    if canceled.load(SeqCst) || !status.success() {
        let _ = fs::remove_file(&tmp);
        if canceled.load(SeqCst) { return Err(Failure::Canceled) }
        let text = errors.join().unwrap_or_default();
        let last = text.lines().last().unwrap_or("");
        return Err(Failure::Failed(format!("ffmpeg failed ({status}): {last}")));
    }
    fs::rename(&tmp, out).map_err(failed)
}
```

**Python 3.** `asyncio` reads both pipes at the same time. The cancellation of the task arrives as an exception in the `async for`, and `finally` cleans.

```python file=examples/cookbook/media/python/convert.py tag=run
async def convert(source, out, progress):
    """Cancel the task to stop ffmpeg: the partial file is removed."""
    out = Path(out)
    tmp = out.with_name(".part-" + out.name)
    p = await asyncio.create_subprocess_exec(
        "ffmpeg", "-nostdin", "-y", "-v", "error", "-progress", "pipe:1", "-i", source,
        "-c:v", "libx264", "-c:a", "aac", str(tmp),
        stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.PIPE)
    errors = asyncio.create_task(p.stderr.read())        # at the same time as stdout
    try:
        async for line in p.stdout:
            key, _, value = line.decode().strip().partition("=")
            if key == "out_time_us" and value != "N/A":
                progress(int(value) / 1e6)
        if status := await p.wait():
            last = (await errors).decode().strip().splitlines()[-1:]
            raise RuntimeError(f"ffmpeg failed ({status}): {''.join(last)}")
        tmp.rename(out)
    finally:                                             # error, cancellation, or success
        if p.returncode is None:
            p.send_signal(signal.SIGINT)
            try:
                await asyncio.wait_for(p.wait(), 10)
            except TimeoutError:
                p.kill()
        tmp.unlink(missing_ok=True)
```

**Node.js.** An `AbortSignal` cancels, `killSignal` chooses the signal. Wait for `close`, not for `exit`: data can still be in the pipes after `exit`.

```javascript file=examples/cookbook/media/nodejs/convert.mjs tag=run
export async function convert(input, out, { signal, progress }) {
  const tmp = path.join(path.dirname(out), `.part-${path.basename(out)}`);
  const p = spawn('ffmpeg', ['-nostdin', '-y', '-v', 'error', '-progress', 'pipe:1', '-i', input,
    '-c:v', 'libx264', '-c:a', 'aac', tmp],
  { stdio: ['ignore', 'pipe', 'pipe'], signal, killSignal: 'SIGINT' });   // default: SIGTERM
  let errors = '';
  p.stderr.on('data', d => { errors = (errors + d).slice(-4096); });       // bounded
  const end = new Promise((resolve, reject) => {
    p.on('error', e => e.name === 'AbortError' || reject(e));               // ENOENT...
    p.on('close', resolve);                                    // after the end of both pipes
  });
  end.catch(() => {});                                       // reported by the await below
  try {
    for await (const line of createInterface({ input: p.stdout })) {
      const [key, value] = line.split('=');
      if (key === 'out_time_us' && value !== 'N/A') progress(Number(value) / 1e6);
    }
    const status = await end;
    signal?.throwIfAborted();
    if (status !== 0) {
      throw new Error(`ffmpeg failed (${status}): ${errors.trim().split('\n').at(-1)}`);
    }
    await rename(tmp, out);
  } finally {
    await rm(tmp, { force: true });
  }
}
```


| Language | Library | Lines | Cancellation | Trap |
|---|---|---|---|---|
| C | `posix_spawnp` | 94 | Signal handler, `kill()` | Only `kill()` and simple variables are allowed in the handler |
| C++23 | `posix_spawnp` | 100 | `std::stop_token` | The child process inherits the blocked signals: reset them with an attribute |
| Go | `os/exec` | 92 | `context`, `cmd.Cancel` | `Wait()` closes the pipe: read to the end before you call it |
| Rust | `std::process` | 74 | `q` in `stdin` | `Child::kill()` is `SIGKILL`: damaged file |
| Python 3 | `asyncio` | 67 | `Task.cancel()` | Never `p.wait()` alone with full pipes; `shell=True` never |
| Node.js | `child_process` | 54 | `AbortSignal` | The event `exit` arrives before the end of the pipes |

The trap of C++ was a real bug in the first version of our program: it blocked `SIGINT` to receive the signals in one thread, and `ffmpeg` inherited the blocked signal. The cancellation then waited for the end of the conversion.

**Exercises.** 1. Add the speed (`speed=` in the progress) and an estimate of the remaining time. 2. Send `SIGKILL` to `ffmpeg` during a conversion: what does each program print? 3. Limit a service to two conversions at the same time: a semaphore in C++ and Python, a channel with a capacity in Go.

## Task 3: a hardware encoder that really works

`ffmpeg -encoders` lists what was **compiled**. It does not say that a GPU is present, that the driver has the right version, that the process may open `/dev/dri/renderD128`, or that a session is free. The only reliable question is an attempt: encode five frames, and look at the result.

```mermaid
---
title: Try all, keep the order of preference
---
flowchart LR
  L["Ordered list: nvenc, vaapi, qsv, libx264"]:::net
  L --> A["Test: h264_nvenc"]:::hw
  L --> B["Test: h264_vaapi"]:::hw
  L --> C["Test: h264_qsv"]:::hw
  L --> D["Test: libx264"]:::user
  R{"First one with status 0 and 5 packets"}:::sec
  A --> R
  B --> R
  C --> R
  D --> R
  R --> E[Real encoding]:::good
  R -->|"reasons of the failures"| J[Log]:::net
```

```text
$ hwpick out.h264                                  # laptop with an NVIDIA and an Intel GPU
h264_nvenc   OK
h264_vaapi   OK
h264_qsv     OK
libx264      OK
selected h264_nvenc
$ VAAPI_DEVICE=/dev/dri/none hwpick out.h264 h264_vaapi h264_nothing libx264
h264_vaapi   exit status 234: [AVHWDeviceContext] No VA display found for device /dev/dri/none.
h264_nothing exit status 8: [vost#0:0] Unknown encoder 'h264_nothing'
libx264      OK
selected libx264
```

Keep the result in memory, with the version of the driver as a key, and test again after a failure in production: the number of NVENC sessions is limited on consumer GPUs, and an encoder that worked in the morning can refuse the next session. Test with the **real** resolution, profile, and pixel format: many encoders have a minimum size, and 10-bit H.264 has no hardware support on most GPUs. The complete matrix is in [Chapter 34](../34-hardware-compatibility/README.md).

**C.** In the process, with libavcodec. VA-API accepts only GPU surfaces, therefore a pool of frames and an upload are necessary; NVENC and QSV accept NV12 pictures from memory.

```c file=examples/cookbook/media/c/hwpick.c tag=try
/* Opens an encoder and encodes "count" pictures. Returns the number of packets, or an error. */
static int encode(const char *name, int count, FILE *out)
{
    const AVCodec *codec = avcodec_find_encoder_by_name(name);
    if (!codec)
        return AVERROR_ENCODER_NOT_FOUND;                  /* not in this build */
    AVCodecContext *c = avcodec_alloc_context3(codec);
    AVBufferRef *dev = NULL, *pool = NULL;
    AVPacket *pkt = av_packet_alloc();
    int packets = 0, r = 0, vaapi = !!strstr(name, "vaapi");
    c->width = W, c->height = H, c->time_base = (AVRational){ 1, 30 }, c->bit_rate = 2000000;
    c->pix_fmt = vaapi ? AV_PIX_FMT_VAAPI : AV_PIX_FMT_NV12;
    if (vaapi) {                                           /* it accepts only GPU surfaces */
        r = av_hwdevice_ctx_create(&dev, AV_HWDEVICE_TYPE_VAAPI, getenv("VAAPI_DEVICE"), NULL, 0);
        if (r >= 0 && (pool = av_hwframe_ctx_alloc(dev))) {
            AVHWFramesContext *h = (AVHWFramesContext *)pool->data;
            h->format = c->pix_fmt, h->sw_format = AV_PIX_FMT_NV12;
            h->width = W, h->height = H, h->initial_pool_size = 20;
            r = av_hwframe_ctx_init(pool);
            c->hw_frames_ctx = av_buffer_ref(pool);
        }
    }
    if (r >= 0)
        r = avcodec_open2(c, codec, NULL);                 /* most failures appear here */
    for (int i = 0; r >= 0 && i <= count; i++) {
        AVFrame *f = i < count ? picture(i) : NULL, *g = NULL;      /* NULL: flush */
        if (f && vaapi) {
            g = av_frame_alloc();
            if ((r = av_hwframe_get_buffer(pool, g, 0)) >= 0)
                r = av_hwframe_transfer_data(g, f, 0);
            g->pts = f->pts;
        }
        if (r >= 0)
            r = avcodec_send_frame(c, g ? g : f);
        while (r >= 0 && avcodec_receive_packet(c, pkt) >= 0) {
            fwrite(pkt->data, 1, (size_t)pkt->size, out);
            av_packet_unref(pkt), packets++;
        }
        av_frame_free(&f), av_frame_free(&g);
    }
    av_packet_free(&pkt), avcodec_free_context(&c), av_buffer_unref(&pool), av_buffer_unref(&dev);
    return r < 0 ? r : packets;
}
```

**C++23.** One `std::async` per encoder. The other five programs test with the `ffmpeg` command: a crash of a driver does not stop them.

```cpp file=examples/cookbook/media/cpp/hwpick.cpp tag=try
Args command(const std::string &name, int frames, const std::string &out) {
    const char *dev = getenv("VAAPI_DEVICE");
    Args a{"ffmpeg", "-nostdin", "-y", "-v", "error"};
    if (name.ends_with("_vaapi"))
        a.insert(a.end(), {"-vaapi_device", dev ? dev : "/dev/dri/renderD128"});
    a.insert(a.end(), {"-f", "lavfi", "-i", "testsrc2=size=1280x720:rate=30",
                       "-frames:v", std::to_string(frames),
                       "-vf", name.ends_with("_vaapi") ? "format=nv12,hwupload" : "format=nv12",
                       "-c:v", name, "-b:v", "2M"});
    if (out.empty()) a.insert(a.end(), {"-f", "null", "-"});
    else a.push_back(out);
    return a;
}

struct Result { std::string name; int status; };

Result attempt(std::string name) {
    Args a = command(name, 5, "");
    std::vector<char *> argv;
    for (auto &s : a) argv.push_back(s.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    pid_t pid;
    int status = -1;
    if (posix_spawnp(&pid, "ffmpeg", &fa, nullptr, argv.data(), environ) == 0)
        waitpid(pid, &status, 0);
    posix_spawn_file_actions_destroy(&fa);
    return {name, status};
}
```

**Go.** One goroutine per encoder and one common time limit.

```go file=examples/cookbook/media/go/hwpick/main.go tag=try
func command(ctx context.Context, name string, frames int, out ...string) *exec.Cmd {
	args := []string{"-nostdin", "-y", "-v", "error"}
	filter := "format=nv12"
	if strings.HasSuffix(name, "_vaapi") {
		dev := os.Getenv("VAAPI_DEVICE")
		if dev == "" {
			dev = "/dev/dri/renderD128"
		}
		args = append(args, "-vaapi_device", dev)
		filter += ",hwupload"
	}
	args = append(args, "-f", "lavfi", "-i", "testsrc2=size=1280x720:rate=30",
		"-frames:v", strconv.Itoa(frames), "-vf", filter, "-c:v", name, "-b:v", "2M")
	return exec.CommandContext(ctx, "ffmpeg", append(args, out...)...)
}

// pick returns the first name whose test encoding works. Reasons are kept for the log.
func pick(names []string) (best string, report []string) {
	ctx, cancel := context.WithTimeout(context.Background(), 15*time.Second) // a driver can hang
	defer cancel()
	report = make([]string, len(names))
	var wg sync.WaitGroup
	for i, name := range names {
		wg.Add(1)
		go func() {
			defer wg.Done()
			report[i] = "OK"
			text, err := command(ctx, name, 5, "-f", "null", "-").CombinedOutput()
			if err != nil {
				first, _, _ := strings.Cut(strings.TrimSpace(string(text)), "\n")
				report[i] = fmt.Sprintf("%v: %s", err, first)
			}
		}()
	}
	wg.Wait()
	for i, r := range report {
		if r == "OK" {
			return names[i], report
		}
	}
	return "", report
}

```

**Rust.** Scoped threads can borrow the list of names.

```rust file=examples/cookbook/media/rust/ff/src/hwpick.rs tag=try
fn command(name: &str, frames: u32, out: &[&str]) -> Command {
    let mut c = Command::new("ffmpeg");
    c.args(["-nostdin", "-y", "-v", "error"]).stdin(Stdio::null());
    let mut filter = "format=nv12".to_string();
    if name.ends_with("_vaapi") {
        let node = env::var("VAAPI_DEVICE").unwrap_or("/dev/dri/renderD128".into());
        c.arg("-vaapi_device").arg(node);
        filter += ",hwupload";                          // this encoder accepts only GPU surfaces
    }
    c.args(["-f", "lavfi", "-i", "testsrc2=size=1280x720:rate=30", "-frames:v"])
        .arg(frames.to_string())
        .args(["-vf", &filter, "-c:v", name, "-b:v", "2M"]).args(out);
    c
}

/// Ok(()) if five frames were encoded, or the first line of the error.
fn attempt(name: &str) -> Result<(), String> {
    let Output { status, stderr, .. } =
        command(name, 5, &["-f", "null", "-"]).output().map_err(|e: io::Error| e.to_string())?;
    if status.success() { return Ok(()) }
    let text = String::from_utf8_lossy(&stderr);
    Err(format!("{status}: {}", text.lines().next().unwrap_or("no message")))
}

fn pick(names: &[String]) -> Option<&String> {
    let results: Vec<_> = thread::scope(|s| {           // scoped threads can borrow "names"
        let jobs: Vec<_> = names.iter().map(|n| s.spawn(move || attempt(n))).collect();
        jobs.into_iter().map(|j| j.join().unwrap_or(Err("panic".into()))).collect()
    });
    for (n, r) in names.iter().zip(&results) {
        println!("{n:12} {:.110}", r.as_ref().map_or_else(String::as_str, |()| "OK"));
    }
    names.iter().zip(&results).find(|(_, r)| r.is_ok()).map(|(n, _)| n)
}
```

**Python 3.** Threads, not `asyncio`: the code is shorter, and the threads only wait.

```python file=examples/cookbook/media/python/hwpick.py tag=try
def command(name, frames, *out):
    vaapi = name.endswith("_vaapi")
    node = os.environ.get("VAAPI_DEVICE", "/dev/dri/renderD128")
    device = ["-vaapi_device", node] if vaapi else []
    return ["ffmpeg", "-nostdin", "-y", "-v", "error", *device,
            "-f", "lavfi", "-i", "testsrc2=size=1280x720:rate=30", "-frames:v", str(frames),
            "-vf", "format=nv12,hwupload" if vaapi else "format=nv12",   # surfaces of the GPU
            "-c:v", name, "-b:v", "2M", *out]


def attempt(name):
    """None if five frames were encoded, or the reason of the failure."""
    try:
        p = subprocess.run(command(name, 5, "-f", "null", "-"), capture_output=True,
                           text=True, timeout=15)
    except subprocess.TimeoutExpired:              # a driver can hang
        return "timeout"
    return None if p.returncode == 0 else f"status {p.returncode}: {p.stderr.splitlines()[0]}"


def pick(names):
    with ThreadPoolExecutor() as pool:             # the threads only wait: the GIL is no problem
        results = dict(zip(names, pool.map(attempt, names)))
    for name, error in results.items():
        print(f"{name:12} {error or 'OK':.110}", flush=True)
    return next((n for n in names if results[n] is None), None)
```

**Node.js.** `Promise.allSettled()` keeps the order of preference and never rejects.

```javascript file=examples/cookbook/media/nodejs/hwpick.mjs tag=try
function command(name, frames, ...out) {
  const vaapi = name.endsWith('_vaapi');
  return ['-nostdin', '-y', '-v', 'error',
    ...(vaapi ? ['-vaapi_device', process.env.VAAPI_DEVICE ?? '/dev/dri/renderD128'] : []),
    '-f', 'lavfi', '-i', 'testsrc2=size=1280x720:rate=30', '-frames:v', String(frames),
    '-vf', vaapi ? 'format=nv12,hwupload' : 'format=nv12',      // surfaces of the GPU
    '-c:v', name, '-b:v', '2M', ...out];
}

/** Returns the first name whose test encoding works, and prints the reason for the others. */
export async function pick(names) {
  const results = await Promise.allSettled(names.map(name =>
    run('ffmpeg', command(name, 5, '-f', 'null', '-'), { timeout: 15_000 })));   // no hang
  results.forEach(({ reason }, i) => {
    const text = !reason ? 'OK'
      : `${reason.code ?? reason.signal}: ${reason.stderr?.split('\n')[0]}`;
    console.log(names[i].padEnd(12), text.slice(0, 110));
  });
  return names[results.findIndex(r => r.status === 'fulfilled')];
}
```


| | C, in the process | The five others, separate processes |
|---|---|---|
| Time for one test | Creation of the device and of the session | The same, plus the start of `ffmpeg` |
| Crash or hang of a driver | Stops your program | Status or time limit |
| Error | Code of libav* | Code and the first line of `stderr` |
| Parallel tests | Possible, with separate contexts | Natural |
| Best use | The encoder is then used in the same process | Services, applications with an `ffmpeg` command |

| Language | Wait for all | Time limit | Trap |
|---|---|---|---|
| C | Sequential here | None: a blocked driver blocks the program | `AV_HWDEVICE_TYPE_VAAPI` with a `NULL` device can choose the wrong GPU |
| C++23 | `std::future` | To write: `waitpid()` has no limit | The destructor of a future of `std::async` waits |
| Go | `sync.WaitGroup` | `context.WithTimeout` | Before Go 1.22, the loop variable was shared by the goroutines |
| Rust | `thread::scope` | To write: `wait` has no limit in `std` | `{:.110}` cuts characters, not bytes: good |
| Python | `ThreadPoolExecutor.map` | `timeout=` | The lines of `map` appear at the first iteration, with the exceptions |
| Node.js | `Promise.allSettled` | `timeout:` | `Promise.any` gives the fastest encoder, not the preferred one |

**Exercises.** 1. Add HEVC and AV1. 2. Verify the picture also: decode the five frames and calculate the PSNR; a broken driver can give green frames with status 0. 3. Write the time limit of the C++ version with `pidfd_open()` and `poll()`.

## Task 4: a pipeline with messages, tags, and a clean end

A GStreamer application is a loop around the **bus**. The streaming threads post messages; your thread reads them. The most important detail is the end: a file format such as FLAC, MP4, or Matroska writes its duration and index at the end of the stream. If the program stops the pipeline without an EOS event, the file is damaged.

```mermaid
---
title: Ctrl-C with a clean end
---
sequenceDiagram
  participant U as User
  participant A as Your loop
  participant P as Pipeline
  participant F as File
  A->>P: PLAYING
  P-->>A: TAG, several times
  U->>A: Ctrl-C
  A->>P: EOS event, not NULL
  P->>F: samples still in the queues
  P->>F: header corrected, number of samples
  P-->>A: EOS message, all sinks have finished
  A->>P: NULL
```

```text
$ record file:///tmp/in.flac out.flac 1.5
title: Test tone
stop: end of stream sent
$ soxi -D out.flac
2.400000
```

The file contains 2.4 s, although the stop came after 1.5 s: the EOS event travels **behind** the data that the queues of the decoder already contain. Every sample that was produced is recorded. If the end must be exact, use a seek with a stop position, or cut in the encoder. The same title arrives several times, because each element that learns something posts its tags again: a real application replaces the old value.

**C.** The main loop of GLib calls `on_message()`. A Unix signal source is safe; a signal handler that calls GStreamer is not.

```c file=examples/cookbook/media/c/record.c tag=bus
static gboolean stop(gpointer data)                    /* Ctrl-C or time limit */
{
    App *a = data;
    g_print("stop: end of stream sent\n");
    gst_element_send_event(a->pipeline, gst_event_new_eos());   /* do not quit here */
    return G_SOURCE_REMOVE;                            /* a second Ctrl-C kills the program */
}

static gboolean on_message(GstBus *bus, GstMessage *m, gpointer data)
{
    (void)bus;
    App *a = data;
    if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_TAG) {
        GstTagList *tags = NULL;
        gchar *title = NULL;
        gst_message_parse_tag(m, &tags);
        if (gst_tag_list_get_string(tags, GST_TAG_TITLE, &title))
            g_print("title: %s\n", title);
        g_free(title);
        gst_tag_list_unref(tags);
    } else if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_ERROR) {
        GError *e = NULL;
        gchar *debug = NULL;
        gst_message_parse_error(m, &e, &debug);
        g_printerr("%s: %s\n  %s\n", GST_OBJECT_NAME(m->src), e->message, debug ? debug : "");
        g_error_free(e);
        g_free(debug);
        a->status = 1;
        g_main_loop_quit(a->loop);
    } else if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_EOS) {
        g_main_loop_quit(a->loop);                     /* all the sinks have finished */
    }
    return G_SOURCE_CONTINUE;
}
```

**C++23.** Without a main loop: a wait of 100 ms on the bus, then a look at the other conditions.

```cpp file=examples/cookbook/media/cpp/record.cpp tag=bus
// No main loop: one thread waits for the bus, at most 100 ms, then looks at the other conditions.
std::expected<void, std::string> run(GstElement *pipeline, double limit) {
    using clock = std::chrono::steady_clock;
    const auto end = clock::now() + std::chrono::duration<double>(limit);
    const std::unique_ptr<GstBus, Free<gst_object_unref>> bus(gst_element_get_bus(pipeline));
    gst_element_set_state(pipeline, GST_STATE_PLAYING);
    for (bool stopping = false;;) {
        if (!stopping && (interrupted || clock::now() >= end)) {
            std::println("stop: end of stream sent");
            stopping = gst_element_send_event(pipeline, gst_event_new_eos());
        }
        const auto wanted = GstMessageType(GST_MESSAGE_EOS | GST_MESSAGE_ERROR | GST_MESSAGE_TAG);
        const Message m(gst_bus_timed_pop_filtered(bus.get(), 100 * GST_MSECOND, wanted));
        if (!m) continue;
        switch (GST_MESSAGE_TYPE(m.get())) {
        case GST_MESSAGE_EOS: return {};
        case GST_MESSAGE_ERROR: {
            GError *e = nullptr;
            gst_message_parse_error(m.get(), &e, nullptr);
            const std::unique_ptr<GError, Free<g_error_free>> guard(e);
            return std::unexpected(std::format("{}: {}", GST_OBJECT_NAME(m->src), e->message));
        }
        default: {
            GstTagList *tags = nullptr;
            gchar *title = nullptr;
            gst_message_parse_tag(m.get(), &tags);
            if (gst_tag_list_get_string(tags, GST_TAG_TITLE, &title))
                std::println("title: {}", title);
            g_free(title), gst_tag_list_unref(tags);
        }
        }
    }
}
```

**Go.** `signal.NotifyContext()` gives the same form to the time limit and to Ctrl-C. A `nil` channel disables the `select` branch.

```go file=examples/cookbook/media/go/record/main.go tag=bus
// run returns after the end of stream, or with the error of an element.
func run(ctx context.Context, pipeline gst.Pipeline) error {
	defer pipeline.SetState(gst.StateNull) // waits for the streaming threads
	pipeline.SetState(gst.StatePlaying)
	bus, done := pipeline.GetBus(), ctx.Done()
	for {
		select {
		case <-done:
			fmt.Println("stop: end of stream sent")
			pipeline.SendEvent(gst.NewEventEOS())
			done = nil // a nil channel is never ready: only one event
		default:
		}
		msg := bus.TimedPopFiltered(gst.ClockTime(100*time.Millisecond),
			gst.MessageEOS|gst.MessageError|gst.MessageTag)
		if msg == nil {
			continue
		}
		switch msg.Type() {
		case gst.MessageEOS:
			return nil
		case gst.MessageError:
			debug, err := msg.ParseError()
			return fmt.Errorf("%w\n  %s", err, debug)
		case gst.MessageTag:
			if title, ok := msg.ParseTag().GetString("title"); ok {
				fmt.Println("title:", title)
			}
		}
	}
}

```

**Rust.** The other threads post an *application* message: the loop has only one source of events and no polling. `set_state()` returns an error without details, thus the program ignores it and reads the bus.

```rust file=examples/cookbook/media/rust/gst/src/record.rs tag=bus
fn run(pipeline: &gst::Pipeline, limit: Option<f64>) -> Result<()> {
    // An application message brings the request of any thread into the loop of the bus.
    let bus = pipeline.bus().expect("a pipeline has a bus");
    let post = |bus: gst::Bus| {
        let _ = bus.post(gst::message::Application::new(gst::Structure::new_empty("stop")));
    };
    let b = bus.clone();
    ctrlc::set_handler(move || post(b.clone()))?;
    if let Some(s) = limit {
        let b = bus.clone();
        thread::spawn(move || { thread::sleep(Duration::from_secs_f64(s)); post(b) });
    }
    let _ = pipeline.set_state(gst::State::Playing);           // on failure, the bus says why
    for msg in bus.iter_timed(gst::ClockTime::NONE) {          // no polling
        match msg.view() {
            gst::MessageView::Application(_) => {
                println!("stop: end of stream sent");
                pipeline.send_event(gst::event::Eos::new());
            }
            gst::MessageView::Tag(t) => {
                if let Some(title) = t.tags().get::<gst::tags::Title>() {
                    println!("title: {}", title.get());        // the type of the tag is known
                }
            }
            gst::MessageView::Eos(_) => return Ok(()),
            gst::MessageView::Error(e) => {
                let name = e.src().map(|s| s.name()).unwrap_or_default();
                return Err(anyhow!("{name}: {}\n  {}", e.error(), e.debug().unwrap_or_default()));
            }
            _ => (),
        }
    }
    Ok(())
}
```

**Python 3.** `GLib.unix_signal_add()`, because a Python signal handler does not run while the C loop waits.

```python file=examples/cookbook/media/python/record.py tag=bus
def run(pipeline, limit=None):
    """Returns None after the end of stream, or the text of the error."""
    loop, error = GLib.MainLoop(), None

    def stop():
        print("stop: end of stream sent", flush=True)
        pipeline.send_event(Gst.Event.new_eos())
        return GLib.SOURCE_REMOVE

    def on_message(_bus, m):
        nonlocal error
        if m.type == Gst.MessageType.TAG:
            found, title = m.parse_tag().get_string(Gst.TAG_TITLE)
            if found:
                print("title:", title, flush=True)
        elif m.type == Gst.MessageType.ERROR:
            e, debug = m.parse_error()
            error = f"{m.src.get_name()}: {e.message}\n  {debug}"
            loop.quit()
        elif m.type == Gst.MessageType.EOS:
            loop.quit()

    bus = pipeline.get_bus()
    bus.add_signal_watch()                       # "message" arrives in the thread of the loop
    bus.connect("message", on_message)
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGINT, stop)   # not signal.signal()
    if limit:
        GLib.timeout_add(int(limit * 1000), stop)
    pipeline.set_state(Gst.State.PLAYING)
    try:
        loop.run()
    finally:
        pipeline.set_state(Gst.State.NULL)
        bus.remove_signal_watch()
    return error
```

**Node.js.** The event loop of Node.js stays the only loop: a timer empties the queue of the bus.

```javascript file=examples/cookbook/media/nodejs/record.mjs tag=bus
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
```


| Language | Library | Lines | Waits for the bus with | Trap |
|---|---|---|---|---|
| C | GStreamer | 70 | `GMainLoop`, `gst_bus_add_watch()` | `gst_message_parse_*()`: free the results, never the message |
| C++23 | GStreamer | 70 | `gst_bus_timed_pop_filtered()` | A signal handler may only change a lock-free atomic variable |
| Go | go-gst | 75 | `TimedPopFiltered()` | A long wait in C occupies one thread of the system |
| Rust | gstreamer-rs | 55 | `iter_timed()` | `set_state()?` hides the reason: it is in the bus |
| Python 3 | PyGObject | 58 | `GLib.MainLoop` | `signal.signal()` does not work in the loop |
| Node.js | node-gtk | 49 | `popFiltered()` in a timer | Never call JavaScript from a streaming thread |

**Exercises.** 1. Replace the EOS event by `NULL`, and compare `soxi` for a FLAC and for a WAV file. 2. Handle `BUFFERING` for an HTTP source ([Chapter 11](../11-gstreamer-applications/README.md)). 3. Add a *level* element and print its messages without a new thread.

## Task 5: process frames between `appsink` and `appsrc`

`appsink` gives the buffers of a pipeline to your code, `appsrc` takes them back. The program makes a negative of the picture: `255 - v` for each byte of the luma plane.

```mermaid
---
title: Two pipelines and your loop
---
flowchart LR
  subgraph P1[Pipeline 1]
    D[uridecodebin3]:::kernel --> V["videoconvert, I420"]:::kernel --> S["appsink, max-buffers=4"]:::net
  end
  subgraph P2[Pipeline 2]
    R["appsrc, format=time, block"]:::net --> E[x264enc]:::kernel --> M[matroskamux]:::kernel
  end
  S -->|try_pull_sample| L["Your loop: map, modify, unmap"]:::user
  L -->|push_buffer| R
```

| Rule | What happens otherwise |
|---|---|
| `max-buffers` on both sides, `block=true` on `appsrc` | A slow encoder fills the memory: 1.4 MB for each 720p frame |
| `format=time` on `appsrc`, and time stamps on each buffer | The muxer has no time, or everything has the time 0 |
| Copy before you write, if the buffer is shared | The picture of another branch changes also |
| `try_pull_sample()` with a limit, then look at the bus | After an **error**, `appsink` never becomes EOS, and `pull_sample()` waits forever |
| End of stream on `appsrc`, then wait for the EOS message of the second pipeline | The last frames and the index are missing |

The fourth rule comes from our own tests: the first version of the programs blocked when the file did not exist.

```text
$ frames file:///tmp/black.mp4 negative.mkv        # 60 black frames become white
60 frames, 390 frames/s
$ frames file:///tmp/long.mp4 -                    # without encoder
600 frames, 1297 frames/s
```

**C.** The buffer that we receive can be shared. `gst_buffer_make_writable()` copies the metadata only if somebody else has a reference.

```c file=examples/cookbook/media/c/frames.c tag=loop
    while (!bad) {
        GstSample *s = gst_app_sink_try_pull_sample(in, 100 * GST_MSECOND);
        if (!s) {                                           /* end, error, or a slow source */
            if (gst_app_sink_is_eos(in))
                break;
            bad = failed(a);                                /* then EOS never arrives */
            continue;
        }
        gint w = 0, h = 0;
        GstCaps *caps = gst_sample_get_caps(s);
        GstStructure *st = gst_caps_get_structure(caps, 0);
        gst_structure_get_int(st, "width", &w), gst_structure_get_int(st, "height", &h);
        gst_app_src_set_caps(out, caps);                    /* no effect when it is equal */

        GstBuffer *buf = gst_buffer_ref(gst_sample_get_buffer(s));
        gst_sample_unref(s);                                /* now we are the only owner */
        buf = gst_buffer_make_writable(buf);                /* copies only if it is shared */
        GstMapInfo m;
        if (!gst_buffer_map(buf, &m, GST_MAP_READWRITE))
            return g_printerr("memory not accessible\n"), 1;
        for (gsize i = 0; i < (gsize)w * h; i++)            /* I420: the luma plane is first */
            m.data[i] = 255 - m.data[i];
        gst_buffer_unmap(buf, &m);
        if (gst_app_src_push_buffer(out, buf) != GST_FLOW_OK)       /* takes the ownership */
            break;
        n++;
    }
    gst_app_src_end_of_stream(out);
```

**C++23.** The class `Pixels` maps the buffer. It needs a name: a temporary object in the head of the loop would be destroyed, and the memory unmapped, before the first pixel.

```cpp file=examples/cookbook/media/cpp/frames.cpp tag=loop
class Pixels {                                              // maps a buffer during its lifetime
    GstBuffer *b_;
    GstMapInfo m_{};
    bool ok_;
public:
    explicit Pixels(GstBuffer *b) : b_(b), ok_(gst_buffer_map(b, &m_, GST_MAP_READWRITE)) {}
    ~Pixels() { if (ok_) gst_buffer_unmap(b_, &m_); }
    Pixels(const Pixels &) = delete;
    std::span<guint8> bytes() const { return {m_.data, ok_ ? m_.size : 0}; }
};

std::expected<int, std::string> process(const Pipeline &source, GstAppSink *in, GstAppSrc *out) {
    for (int n = 0;; n++) {
        Sample s;
        while (!(s = Sample(gst_app_sink_try_pull_sample(in, 100 * GST_MSECOND)))) {
            if (gst_app_sink_is_eos(in)) return gst_app_src_end_of_stream(out), n;
            if (auto e = source.error()) return std::unexpected(*e);    // EOS never arrives
        }
        GstCaps *caps = gst_sample_get_caps(s.get());       // borrowed from the sample
        int w = 0, h = 0;
        gst_structure_get(gst_caps_get_structure(caps, 0), "width", G_TYPE_INT, &w,
                          "height", G_TYPE_INT, &h, nullptr);
        gst_app_src_set_caps(out, caps);
        Buffer b(gst_buffer_ref(gst_sample_get_buffer(s.get())));
        s.reset();                                          // now we are the only owner
        b.reset(gst_buffer_make_writable(b.release()));
        {
            const Pixels pixels(b.get());                   // a name: it must live for the loop
            for (guint8 &v : pixels.bytes().first(std::size_t(w) * h)) v = 255 - v;
        }                                                   // unmapped before the push
        if (gst_app_src_push_buffer(out, b.release()) != GST_FLOW_OK)
            return std::unexpected("appsrc refused the buffer");
    }
}
```

**Go.** `Uint8Data()` is a view on the memory of C. The garbage collector does not know its size: a loop that keeps samples fills the memory without any visible growth of the Go heap.

```go file=examples/cookbook/media/go/frames/main.go tag=loop
func process(bus gst.Bus, in gstapp.AppSink, out gstapp.AppSrc) (n int, err error) {
	defer out.EndOfStream()
	for {
		s := in.TryPullSample(gst.ClockTime(100 * time.Millisecond))
		if s == nil { // nothing now: the end, an error, or a slow source
			if in.IsEOS() {
				return n, nil
			}
			if m := bus.PopFiltered(gst.MessageError); m != nil {
				_, err := m.ParseError()
				return n, err // after an error, EOS never arrives
			}
			continue
		}
		caps := s.GetCaps()
		w, _ := caps.GetStructure(0).GetInt("width")
		h, _ := caps.GetStructure(0).GetInt("height")
		out.SetCaps(caps)
		b := s.GetBuffer().Copy() // new metadata; the memory is copied when it is mapped
		m, ok := b.Map(gst.MapRead | gst.MapWrite)
		if !ok {
			return n, errors.New("memory not accessible")
		}
		luma := m.Uint8Data()[:w*h] // a view on the C memory: invalid after Unmap
		for i, v := range luma {
			luma[i] = 255 - v
		}
		m.Unmap()
		if r := out.PushBuffer(b); r != gst.FlowOK {
			return n, fmt.Errorf("appsrc: %v", r)
		}
		n++
	}
}

```

**Rust.** The type system applies the rule: without `make_mut()`, `map_writable()` does not compile.

```rust file=examples/cookbook/media/rust/gst/src/frames.rs tag=loop
fn process(bus: &gst::Bus, input: &gst_app::AppSink, output: &gst_app::AppSrc) -> Result<u32> {
    let mut n = 0;
    loop {
        let Some(mut sample) = input.try_pull_sample(gst::ClockTime::from_mseconds(100)) else {
            if input.is_eos() { break }
            if let Some(m) = bus.pop_filtered(&[gst::MessageType::Error]) {   // no EOS follows
                if let gst::MessageView::Error(e) = m.view() { bail!("{}", e.error()) }
            }
            continue
        };
        let caps = sample.caps().context("no caps")?.to_owned();
        let s = caps.structure(0).context("empty caps")?;
        let size = (s.get::<i32>("width")? * s.get::<i32>("height")?) as usize;
        output.set_caps(Some(&caps));
        let mut buffer = sample.buffer_owned().context("no buffer")?;
        sample.make_mut().set_buffer(None);                 // now we are the only owner
        {
            let b = buffer.make_mut();                      // copies only if it is shared
            let mut map = b.map_writable()?;                // a compile error without make_mut()
            map[..size].iter_mut().for_each(|v| *v = 255 - *v);
        }                                                   // the end of the scope unmaps
        output.push_buffer(buffer)?;
        n += 1;
    }
    output.end_of_stream()?;
    Ok(n)
}
```

**Python 3.** NumPy does the arithmetic. The new buffer has no time stamps: copy them, or the muxer refuses the file or produces a wrong one.

```python file=examples/cookbook/media/python/frames.py tag=loop
def process(bus, source, sink):
    n = 0
    while True:
        sample = source.try_pull_sample(100 * Gst.MSECOND)
        if not sample:
            if source.is_eos():
                break
            if m := bus.pop_filtered(Gst.MessageType.ERROR):     # then EOS never arrives
                raise RuntimeError(m.parse_error()[0].message)
            continue
        caps, old = sample.get_caps(), sample.get_buffer()
        w, h = caps[0]["width"], caps[0]["height"]
        sink.set_caps(caps)
        ok, info = old.map(Gst.MapFlags.READ)
        if not ok:
            raise RuntimeError("memory not accessible")
        try:
            data = np.array(info.data, dtype=np.uint8)              # our own copy
        finally:
            old.unmap(info)
        data[:w * h] = 255 - data[:w * h]            # numpy: no loop in Python
        new = Gst.Buffer.new_wrapped(data.tobytes())
        new.pts, new.duration = old.pts, old.duration               # a new buffer has no time
        if sink.push_buffer(new) != Gst.FlowReturn.OK:
            break
        n += 1
    sink.end_of_stream()
    return n
```

**Node.js.** Two `gst-launch-1.0` processes and two pipes. `pipeline()` applies the back pressure and propagates the errors.

```javascript file=examples/cookbook/media/nodejs/frames.mjs tag=loop
// A pipe has no caps and no time stamps: the format is a contract, with a constant frame rate.
const [W, H, FPS] = [1280, 720, 30], SIZE = W * H * 3 / 2;

/** Cuts the byte stream in frames, whatever the size of the chunks. */
async function* frames(stream) {
  let frame = Buffer.allocUnsafe(SIZE), used = 0;
  for await (const chunk of stream) {
    for (let at = 0; at < chunk.length;) {
      const n = chunk.copy(frame, used, at);
      at += n;
      if ((used += n) < SIZE) continue;
      yield frame;
      [frame, used] = [Buffer.allocUnsafe(SIZE), 0];         // the old one is still in the pipe
    }
  }
}

let count = 0;
async function* negative(source) {
  for await (const f of frames(source)) {
    for (let i = 0; i < W * H; i++) f[i] = 255 - f[i];      // I420: the luma plane is first
    count++;
    yield f;
  }
}

// Strings are split in words; arrays hold user data and stay whole. No shell.
const gst = (...parts) => {
  const p = spawn('gst-launch-1.0', ['-q',
    ...parts.flatMap(x => Array.isArray(x) ? x : x.split(' '))],
    { stdio: ['pipe', 'ignore', 'inherit', 'pipe'] });
  p.end = once(p, 'close').then(([status]) => {
    if (status) throw new Error(`status ${status}`);
  });
  p.end.catch(() => {});
  return p;
};
```


| Language | Library | Lines | Best throughput, 720p | Trap |
|---|---|---|---|---|
| C | GStreamer, `-O3` | 87 | 1297 frames/s | With `-O2`, GCC 14 does not use vector instructions for this loop: 1041 frames/s |
| C++23 | GStreamer, `-O3` | 97 | 1666 frames/s | Lifetime of temporary objects in a range `for` |
| Go | go-gst | 110 | 757 frames/s | No automatic vectorization; views on the C memory after `Unmap()` |
| Rust | gstreamer-rs | 80 | 1591 frames/s | A second reference to the buffer causes a silent copy |
| Python 3 | PyGObject, NumPy | 75 | 1716 frames/s | `caps.get_structure(0)` is a wrapper since 1.26: use `caps[0]["width"]` |
| Node.js | 2 processes, pipes | 65 | 208 frames/s | The arrays of `node-gtk`: 2 frames/s |

The first Node.js version used `node-gtk`, as in Task 4. It was correct, and it processed **2 frames per second**: the binding converts each array of bytes in both directions. A binding that is comfortable for commands and messages can be unusable for the data. With two pipes, JavaScript receives a `Buffer`, and the loop is compiled by the just-in-time compiler. Measure the data path before you choose an architecture.

The numbers include the software decoder, which is the largest part of the work, and they come from a shared laptop. Differences below 30 % mean nothing here.

I420 has a second trap: the program supposes that each line has exactly `width` bytes. It is true for 1280 pixels, but GStreamer aligns the lines to 4 bytes, and hardware decoders to 64 or more. For any other width, read the stride from `GstVideoMeta` or `GstVideoInfo`, as the example of [Chapter 12](../12-gstreamer-plugins/README.md) does.

**Exercises.** 1. Run with a width of 854 pixels, and correct the stride. 2. Process only one frame of three: which program needs a new time stamp? 3. Replace the loop by the elements `videobalance` or `glshader`, and compare the processor time. 4. In Python, remove NumPy and measure.

## Which language for which part?

| Part of the application | Good choices | Why |
|---|---|---|
| Control of conversions, queues, web service | Go, Node.js, Python | Cancellation and many processes are easy |
| Pipeline that runs for months | Rust, C | Ownership is explicit, no garbage collector between you and the buffers |
| Processing of pixels | C, C++, Rust; NumPy, a shader | A loop per byte needs a compiler |
| Prototype, tests, analysis | Python | NumPy, PyAV, and PyGObject are complete |
| Existing C++ application, Qt | C++23 | Direct access to the three APIs, RAII |

A mixed design is frequent and healthy: a service in Go or Node.js starts workers in Rust or C++, and talks to them through a pipe, a socket, or shared memory ([Chapter 18](../18-interoperability/README.md)). Devices and hotplug in six languages are in [Chapter 45](../45-cookbook-devices/README.md), and network protocols in [Chapter 46](../46-cookbook-network/README.md).

### Tests

```bash
tests/run.sh tests/cookbook-media-ffmpeg.sh    # tasks 1 and 2
tests/run.sh tests/cookbook-media-hw.gpu.sh    # task 3, with the GPUs of the host
tests/run.sh tests/cookbook-media-gst.sh       # tasks 4 and 5
tests/run.sh tests/cookbook-media-bench.sh     # the measurements
```

The variable `LANGS` is read inside the container: use `tests/run.sh -c 'LANGS=go bash tests/cookbook-media-ffmpeg.sh'` to select a language. The tests check the number of frames, the value of the pixels, the exit status for a damaged file, and that a cancellation leaves neither a partial file nor a process.

## Summary

- The same five tasks need 30 to 110 lines in each of the six languages.
- Probe unknown files in a separate process.
- A controlled conversion: an array of arguments, two pipes read together, a temporary name, `SIGINT`, and three different results.
- Test a hardware encoder with a real encoding, in the order of preference, and always keep a software fallback.
- Stop a pipeline with an EOS event and wait for the EOS message.
- After an error, `appsink` never becomes EOS: use a wait with a limit and read the bus.
- The binding decides the speed of the data path, not only the language: 2 frames per second or several hundred, for the same work in Node.js.
