# Adaptive Streaming: HLS, DASH, and CMAF

Adaptive streaming cuts a program into small files, encodes each of them at several bit rates, and lets the **player** choose. The server is an ordinary web server, and each file can be stored in any HTTP cache. This is why one origin can serve millions of viewers. The price is delay: the player can only request a file that is finished.

[Chapter 17](../17-streaming-protocols/README.md) contains the first commands. This chapter explains the manifests, the timing, the choice of the bit rate, encryption, and the low-latency variants. All results come from `tests/adaptive-hls.sh` and `tests/adaptive-ll.sh`.

## The complete chain

```mermaid
---
title: From the source to the player
---
flowchart LR
  S[Source]:::hw --> E["Encoders: one for each rendition"]:::user
  E --> P["Packager: CMAF segments"]:::good
  P --> M["Manifests: .m3u8, .mpd"]:::good
  P --> K["Encryption, keys"]:::sec
  K --> O[Origin server]:::kernel
  M --> O
  O --> C["CDN caches"]:::net
  C --> J["Player: chooses the bit rate"]:::user
  J --> D["Decoder and screen"]:::hw
  L["License server"]:::sec --> J
```

| Term | Meaning |
|---|---|
| Rendition, representation, variant | One encoding of the content: 720p at 3 Mbit/s |
| Ladder | The set of all renditions |
| Segment | 2 to 10 seconds of one rendition, starts with a key frame |
| Part, chunk | A fraction of a segment, for low latency |
| Manifest | The list of renditions and segments |
| Live edge | The most recent media that can be requested |
| ABR | Adaptive bit rate: the algorithm of the player |

### HLS, DASH, CMAF, and WebRTC

| | HLS | DASH | CMAF | WebRTC |
|---|---|---|---|---|
| What it is | Manifest format + rules | Manifest format + rules | **Segment** format | Real-time transport |
| Standard | RFC 8216; second edition is a draft | ISO/IEC 23009-1 | ISO/IEC 23000-19 | W3C + IETF |
| Manifest | Text, `.m3u8` | XML, `.mpd` | None: uses the two others | SDP |
| Segments | MPEG-TS or fMP4 | fMP4 (WebM, TS possible) | fMP4 | None: RTP packets |
| Who chooses the rate | Player | Player | — | Sender or SFU |
| Usual latency | 10–30 s; LL-HLS 2–5 s | 10–30 s; LL-DASH 2–5 s | — | Less than 0.5 s |
| Apple devices | Native | Not native | Yes, with HLS | Yes |
| Browsers | JavaScript + MSE | JavaScript + MSE | — | Native |
| DRM | FairPlay, Widevine, PlayReady | Widevine, PlayReady | One encryption for all (`cbcs`) | Not usual |
| Cost for a large audience | Low: caches | Low: caches | Lowest: one storage | High: servers with state |

**Recommendation:** produce CMAF segments once, and write two manifests. If you need only one, choose HLS: every device can read it.

## HLS

### Multivariant playlist

The first file lists the renditions. This is the output of FFmpeg for three video variants and one audio group, in the laboratory:

```text
#EXTM3U
#EXT-X-VERSION:7
#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="group_aud",NAME="audio_3",DEFAULT=YES,CHANNELS="1",
    URI="audio.m3u8"
#EXT-X-STREAM-INF:BANDWIDTH=3070632,AVERAGE-BANDWIDTH=2974414,RESOLUTION=1280x720,
    CODECS="avc1.64001f,mp4a.40.2",AUDIO="group_aud"
720p.m3u8
#EXT-X-STREAM-INF:BANDWIDTH=713984,AVERAGE-BANDWIDTH=699475,RESOLUTION=640x360,
    CODECS="avc1.64001e,mp4a.40.2",AUDIO="group_aud"
360p.m3u8
```

(The lines are folded here for the page. A real tag is always on one line.)

| Tag or attribute | Role | Error to avoid |
|---|---|---|
| `EXT-X-STREAM-INF` | One variant; the next line is its URI | |
| `BANDWIDTH` | **Peak** bit rate of a segment, audio included | A value that is too low causes stalls |
| `AVERAGE-BANDWIDTH` | Mean | |
| `CODECS` | RFC 6381 strings | Without it, a player must download to know if it can decode |
| `RESOLUTION`, `FRAME-RATE` | Selection by screen size | |
| `VIDEO-RANGE` | `SDR`, `HLG`, `PQ` | Required for HDR |
| `EXT-X-MEDIA` | Alternative audio, subtitles, angles | `GROUP-ID` must match the variant |
| `EXT-X-I-FRAME-STREAM-INF` | Playlist of key frames for fast search | |
| `EXT-X-SESSION-KEY` | Announces the keys early | |
| `EXT-X-CONTENT-STEERING` | Selects a CDN for each pathway | |

The first variant of the list is the starting point of many players. Put a rendition of medium quality there, not the best one.

### Media playlist

```text
#EXTM3U
#EXT-X-VERSION:7
#EXT-X-TARGETDURATION:4
#EXT-X-MEDIA-SEQUENCE:0
#EXT-X-PLAYLIST-TYPE:VOD
#EXT-X-INDEPENDENT-SEGMENTS
#EXT-X-MAP:URI="init_720p.mp4"
#EXTINF:4.000000,
720p_000.m4s
...
#EXT-X-ENDLIST
```

| Tag | Meaning |
|---|---|
| `EXT-X-TARGETDURATION` | Maximum segment duration, rounded. It must never change |
| `EXT-X-MEDIA-SEQUENCE` | Number of the first segment in the list; +1 for each removed segment |
| `EXTINF` | Duration of the next segment |
| `EXT-X-MAP` | Initialization segment (fMP4) |
| `EXT-X-BYTERANGE` | The segment is a part of a larger file: `length@offset` |
| `EXT-X-DISCONTINUITY` | Codec, time stamps, or format change here: the decoder starts again |
| `EXT-X-DISCONTINUITY-SEQUENCE` | Counter of removed discontinuities; needed in live |
| `EXT-X-PROGRAM-DATE-TIME` | Wall-clock time of the next segment: latency and synchronization |
| `EXT-X-KEY` | Encryption of the following segments |
| `EXT-X-DATERANGE` | Metadata on the time line: advertisements, chapters |
| `EXT-X-GAP` | The segment is missing: do not request it |
| `EXT-X-INDEPENDENT-SEGMENTS` | Each segment starts with a key frame |
| `EXT-X-PLAYLIST-TYPE` | `VOD` (final) or `EVENT` (only grows) |
| `EXT-X-START` | Preferred start position |
| `EXT-X-ENDLIST` | End. Without it, the stream is **live** |

A missing `EXT-X-ENDLIST` is the reason why a player starts a recorded film near its end.

### Live window and DVR

```mermaid
---
title: A live player follows the playlist
---
sequenceDiagram
  participant E as Encoder
  participant O as Origin
  participant P as Player
  E->>O: segments 100, 101, 102
  P->>O: GET live.m3u8
  O-->>P: MEDIA-SEQUENCE 100: 100, 101, 102
  P->>O: GET segment 100: three segments behind the edge
  O-->>P: 4 seconds of media
  E->>O: segment 103, removes 100
  P->>O: GET live.m3u8 after one target duration
  O-->>P: MEDIA-SEQUENCE 101: 101, 102, 103
  P->>O: GET segment 101
  Note over P: nothing new: retry after half a target duration
```

A player starts at least three target durations behind the end. With segments of 6 seconds, this alone is 18 seconds. The number of segments in the list is the **DVR window**: 6 segments for pure live, 1,800 segments of 4 seconds for two hours. Keep deleted segments on the server for some time: a slow player still needs them.

```bash
ffmpeg -re -i input.mp4 -c copy -f hls -hls_time 4 -hls_list_size 10 \
       -hls_delete_threshold 5 \
       -hls_flags delete_segments+independent_segments+program_date_time live.m3u8
```

### MPEG-TS or fMP4 segments

| | MPEG-TS | fMP4 (CMAF) |
|---|---|---|
| Overhead | 188-byte packets; high at low bit rates | Low |
| Codecs | H.264, HEVC, AAC, AC-3 | The same + AV1, VP9, Opus, FLAC. HEVC in HLS needs fMP4 |
| Initialization | In every segment | `EXT-X-MAP` |
| Encryption | Complete segment, or samples | Samples (CENC) |
| Shared with DASH | No | Yes |
| Low latency | Possible | Natural: chunks |
| Browser | Must be converted by JavaScript | Direct in MSE |
| Choose it for | Very old devices | Everything else |

## DASH

A Media Presentation Description (MPD) is an XML tree.

```mermaid
---
title: Structure of an MPD
---
flowchart TB
  MPD["MPD: static or dynamic, timing attributes"]:::good
  MPD --> P1["Period 1: program"]:::user
  MPD --> P2["Period 2: advertisement"]:::user
  P1 --> A1["AdaptationSet: video"]:::kernel
  P1 --> A2["AdaptationSet: audio, English"]:::kernel
  P1 --> A3["AdaptationSet: subtitles"]:::kernel
  A1 --> R1["Representation: 1280x720, 3 Mbit/s"]:::net
  A1 --> R2["Representation: 640x360, 0.7 Mbit/s"]:::net
  A2 --> R3["Representation: 128 kbit/s"]:::net
  R1 --> T["SegmentTemplate or SegmentTimeline"]:::hw
```

The player can switch between the representations of one adaptation set, because their segments have the same boundaries. A period change is the equivalent of `EXT-X-DISCONTINUITY`.

```xml
<AdaptationSet id="0" contentType="video" startWithSAP="1" segmentAlignment="true">
  <Representation id="0" mimeType="video/mp4" codecs="avc1.64001f" bandwidth="3000000"
                  width="1280" height="720">
    <SegmentTemplate timescale="15360" startNumber="1"
                     initialization="init-stream$RepresentationID$.m4s"
                     media="chunk-stream$RepresentationID$-$Number%05d$.m4s">
      <SegmentTimeline><S t="0" d="61440" r="3" /></SegmentTimeline>
    </SegmentTemplate>
  </Representation>
</AdaptationSet>
```

`<S t="0" d="61440" r="3">` means: start at 0, duration 61440 / 15360 = 4 seconds, **repeated 3 more times**, therefore four segments.

| Addressing | Manifest | Advantage | Choose it for |
|---|---|---|---|
| `SegmentTemplate` + `$Number$` + `duration` | Constant size, does not change | The player computes the URLs: no manifest reload | Live with exact durations |
| `SegmentTimeline` | Grows with time | Exact durations, holes are visible | Variable segments, most packagers |
| `SegmentBase` | One file + index `sidx` | No small files | VOD |
| `SegmentList` | List of URLs | Simple | Rare |

### Availability time

In a live MPD (`type="dynamic"`), no file says which segment is the last one. The player computes it with a clock:

```text
segment N is available at:
    availabilityStartTime + Period@start + (N - startNumber + 1) × duration
                          - availabilityTimeOffset
```

| Attribute | Meaning |
|---|---|
| `availabilityStartTime` | Wall-clock origin (UTC) |
| `minimumUpdatePeriod` | When to reload the MPD |
| `timeShiftBufferDepth` | DVR window |
| `suggestedPresentationDelay` | Distance from the live edge |
| `UTCTiming` | Where to get the time: do not trust the clock of the device |
| `availabilityTimeOffset` | A segment can be requested earlier than its end: LL-DASH |
| `ServiceDescription` / `Latency` | Target, minimum, and maximum latency |

A client whose clock is 10 seconds fast asks for segments that do not exist, and receives errors 404. This is the most frequent failure of live DASH: use `UTCTiming`, and synchronize the servers with NTP.

## CMAF

CMAF does not define a manifest. It restricts fragmented MP4, so that the same files are valid for HLS and DASH.

```mermaid
---
title: A CMAF segment made of chunks
---
flowchart LR
  I["Header: ftyp + moov"]:::sec
  subgraph S[Segment: 2 seconds]
    subgraph C1[Chunk 1]
      A1[moof]:::kernel --> D1["mdat: key frame"]:::good
    end
    subgraph C2[Chunk 2]
      A2[moof]:::kernel --> D2[mdat]:::user
    end
    subgraph C3[Chunk 3]
      A3[moof]:::kernel --> D3[mdat]:::user
    end
  end
  I --> C1
  C1 --> C2
  C2 --> C3
```

One command produces one set of segments and both manifests:

```bash
ffmpeg -i src.mp4 -map 0:v -map 0:v -map 0:a \
  -c:v libx264 -preset veryfast -pix_fmt yuv420p -g 60 -keyint_min 60 -sc_threshold 0 \
  -s:v:0 1280x720 -b:v:0 3M   -maxrate:v:0 3.3M -bufsize:v:0 6M \
  -s:v:1 640x360  -b:v:1 700k -maxrate:v:1 770k -bufsize:v:1 1400k \
  -c:a aac -b:a 128k \
  -f dash -seg_duration 4 -hls_playlist 1 \
  -adaptation_sets "id=0,streams=v id=1,streams=a" out/live.mpd
```

The directory contains `live.mpd`, `master.m3u8`, and only one copy of the media. In the laboratory, FFmpeg and GStreamer played the DASH manifest, and the analyzer below accepted the HLS playlists.

Other packagers do this work without encoding. They were not run here:

```bash
# Shaka Packager: DASH + HLS, encryption with a raw key
packager in=720.mp4,stream=video,init_segment=v/i.mp4,segment_template='v/$Number$.m4s' \
         in=720.mp4,stream=audio,init_segment=a/i.mp4,segment_template='a/$Number$.m4s' \
         --mpd_output main.mpd --hls_master_playlist_output main.m3u8
# GPAC
MP4Box -dash 4000 -profile live -out main.mpd:dual 720.mp4#video 360.mp4#video 720.mp4#audio
```

| Packager | HLS | DASH | DRM | Low latency | Remark |
|---|---|---|---|---|---|
| FFmpeg | Yes | Yes | AES-128, simple CENC | LL-DASH chunks; no LL-HLS parts | One tool for all steps |
| GStreamer | `hlssink2`; `hlssink3`, `hlscmafsink` (Rust) | `dashsink` | Limited | In progress in the Rust plug-ins | Inside your application |
| VLC | `livehttp` module | No | AES-128 | No | Simple tests |
| Shaka Packager | Yes | Yes | Widevine, PlayReady, raw keys | LL-DASH | Production |
| GPAC (MP4Box) | Yes | Yes | CENC | LL-DASH, LL-HLS | Reference tool, very complete |
| Bento4 | Yes | Yes | CENC, all major DRM | No | Small tools, inspection |

## The bit rate ladder

### Key frames must be aligned

A player changes the rendition at a segment boundary. All renditions must have a key frame at the same time stamp.

| Setting | x264 / FFmpeg | Reason |
|---|---|---|
| Fixed GOP | `-g 60 -keyint_min 60` at 30 frames/s | A key frame every 2 seconds |
| No key frame at scene changes | `-sc_threshold 0` | Each resolution detects other scene changes |
| By time, with a variable frame rate | `-force_key_frames "expr:gte(t,n_forced*2)"` | The same instants for all |
| Closed GOP | default of x264; `open-gop=0` for x265 | No picture refers to the previous segment |
| Segment duration | A multiple of the GOP | Otherwise the segments become longer |

The laboratory encoded two renditions with GOPs of 60 and 75 frames. Both play correctly alone. The analyzer reports the error:

```text
ERROR   0.m3u8: key frames at [1.4, 5.4, 9.4, 13.4], other variants at [1.4, 6.4, 11.4, 13.9]
```

### Example ladder

| Rendition | H.264 | HEVC | AV1 | Audio |
|---|--:|--:|--:|--:|
| 2160p | — | 12–16 Mbit/s | 9–12 Mbit/s | 192 kbit/s |
| 1080p | 5–6 Mbit/s | 3–4 Mbit/s | 2.5–3 Mbit/s | 128 kbit/s |
| 720p | 2.5–3 Mbit/s | 1.6–2 Mbit/s | 1.2–1.5 Mbit/s | 128 kbit/s |
| 540p | 1.5 Mbit/s | 1 Mbit/s | 0.7 Mbit/s | 96 kbit/s |
| 360p | 0.7 Mbit/s | 0.45 Mbit/s | 0.35 Mbit/s | 64 kbit/s |

These figures are starting points for ordinary content at 30 frames/s. Rules:

- The ratio between two steps is 1.5 to 2. Smaller steps cost storage and cause useless changes; larger ones are visible.
- `maxrate` is 1.1 × the bit rate for live, up to 2 × for VOD, and `bufsize` is 1 to 2 seconds. The player plans with the peak.
- **Per-title encoding** measures the quality (VMAF) for each content: a cartoon needs half of the bit rate of a football match.
- The lowest rendition saves the session on a bad network. Do not forget it.

### Segment duration

| Duration | Latency (3 segments) | Requests per hour and stream | Compression |
|--:|--:|--:|---|
| 1 s | 3 s | 3600 | Bad: a key frame every second |
| 2 s | 6 s | 1800 | Acceptable |
| 4 s | 12 s | 900 | Good |
| 6 s | 18 s | 600 | Good: usual for HLS |
| 10 s | 30 s | 360 | No further gain; slow adaptation |

Two seconds of GOP and four or six seconds of segment is a good default.

## Analyze a manifest

The analyzer below reads both formats. It checks the target duration, the presence of the segments, the alignment of the key frames, and the codec strings. The HLS part:

```python file=examples/adaptive/python/playlist_check.py tag=hls
def media_playlist(url, media):
    t = fetch(url).decode()
    lines = [x.strip() for x in t.splitlines() if x.strip()]
    if not lines or lines[0] != "#EXTM3U":
        note("ERROR", "the first line is not #EXTM3U")
    tag = {k: v for k, _, v in (x.partition(":") for x in lines if x.startswith("#EXT-X-"))}
    target = int(tag.get("#EXT-X-TARGETDURATION", 0))
    durs = [float(x[8:].split(",")[0]) for x in lines if x.startswith("#EXTINF:")]
    uris = [x for x in lines if not x.startswith("#")]
    version = int(tag.get("#EXT-X-VERSION", 1))
    if not target:
        note("ERROR", "EXT-X-TARGETDURATION is missing")
    for i, d in enumerate(durs):
        if round(d) > target:
            note("ERROR", f"segment {i}: {d:.3f} s, longer than the target duration {target}")
    if len(durs) != len(uris):
        note("ERROR", f"{len(durs)} EXTINF for {len(uris)} segments")
    if "#EXT-X-MAP" in tag and version < 6:
        note("WARNING", f"EXT-X-MAP needs version 6, the playlist says {version}")
    live = "#EXT-X-ENDLIST" not in tag
    if live and sum(durs) < 3 * target:
        note("WARNING", f"live window of {sum(durs):.1f} s: less than three target durations")
    if "#EXT-X-PART-INF" in tag:
        pt = float(attrs(tag["#EXT-X-PART-INF"])["PART-TARGET"])
        hb = float(attrs(tag.get("#EXT-X-SERVER-CONTROL", "")).get("PART-HOLD-BACK", 0))
        if hb < 2 * pt:
            note("ERROR", f"PART-HOLD-BACK {hb} is less than twice PART-TARGET {pt}")
        for x in lines:
            if x.startswith("#EXT-X-PART:") and float(attrs(x)["DURATION"]) > pt + 1e-3:
                note("ERROR", "a part is longer than PART-TARGET")
    print(f"  {len(uris)} segments, {sum(durs):.1f} s, target {target} s, version {version}, "
          f"{'live' if live else 'complete'}")
    keys = []
    if media:
        init = fetch(join(url, attrs(tag["#EXT-X-MAP"])["URI"])) if "#EXT-X-MAP" in tag else b""
        for i, u in enumerate(uris[:5]):
            j = probe(init + fetch(join(url, u)), "-select_streams", "v:0", "-show_entries",
                      "packet=pts_time,flags")
            p = j.get("packets", [])
            if p and "K" not in p[0]["flags"]:
                note("ERROR", f"{u}: does not start with a key frame")
            if p:
                keys.append(round(float(p[0]["pts_time"]), 3))
    return durs, keys


def hls(url, text, media):
    lines = text.splitlines()
    variants = [(attrs(a), b) for a, b in zip(lines, lines[1:])
                if a.startswith("#EXT-X-STREAM-INF:")]
    if not variants:
        return media_playlist(url, media)
    ref = None
    for a, u in sorted(variants, key=lambda v: int(v[0].get("BANDWIDTH", 0))):
        print(f"variant {u}: {int(a.get('BANDWIDTH', 0)) // 1000} kbit/s, "
              f"{a.get('RESOLUTION', 'audio only')}, {a.get('CODECS', 'NO CODECS')}")
        for k in ("BANDWIDTH", "CODECS"):
            if k not in a:
                note("ERROR" if k == "BANDWIDTH" else "WARNING", f"{u}: {k} is missing")
        durs, keys = media_playlist(join(url, u), media)
        if ref and keys != ref[1][:len(keys)]:
            note("ERROR", f"{u}: key frames at {keys}, other variants at {ref[1]}")
        ref = ref or (durs, keys)
```

The DASH part expands the templates:

```python file=examples/adaptive/python/playlist_check.py tag=dash
def seconds(s):
    m = re.fullmatch(r"P(?:(\d+)D)?T?(?:(\d+)H)?(?:(\d+)M)?(?:([\d.]+)S)?", s or "PT0S")
    return sum(float(x or 0) * k for x, k in zip(m.groups(), (86400, 3600, 60, 1)))


def dash(url, text):
    root = ET.fromstring(text)
    q = lambda e, p: e.findall(p, {"d": "urn:mpeg:dash:schema:mpd:2011"})
    dyn = root.get("type", "static") == "dynamic"
    print(f"MPD {'dynamic' if dyn else 'static'}, profiles {root.get('profiles')}")
    for need in ("availabilityStartTime", "publishTime", "minimumUpdatePeriod") if dyn else ():
        if need not in root.attrib:
            note("WARNING", f"dynamic MPD without {need}")
    if dyn and not q(root, "d:UTCTiming"):
        note("WARNING", "no UTCTiming: the client clock must be right")
    for p in q(root, "d:Period"):
        for a in q(p, "d:AdaptationSet"):
            for r in q(a, "d:Representation"):
                st = (q(r, "d:SegmentTemplate") or q(a, "d:SegmentTemplate") or [None])[0]
                size = f"{r.get('width')}x{r.get('height')}" if r.get("width") else "audio"
                rate = int(r.get("bandwidth")) // 1000
                print(f"  representation {r.get('id')}: {rate} kbit/s, {size}, "
                      f"{r.get('codecs') or a.get('codecs')}")
                if st is None:
                    continue
                ts, t, n = int(st.get("timescale", 1)), 0, 0
                for s in q(st, "d:SegmentTimeline/d:S"):
                    if s.get("t") is not None and n and int(s.get("t")) != t:
                        note("ERROR",
                             f"hole of {(int(s.get('t')) - t) / ts:.3f} s in the timeline")
                    t = int(s.get("t", t)) + int(s.get("d")) * (int(s.get("r", 0)) + 1)
                    n += int(s.get("r", 0)) + 1
                first = st.get("initialization", "").replace("$RepresentationID$", r.get("id"))
                fetch(join(url, first))                          # raises when it is missing
                print(f"    {n or 'computed'} segments, time scale {ts}, "
                      f"availabilityTimeOffset {st.get('availabilityTimeOffset', 0)}")
```

```text
$ python3 playlist_check.py d/live.mpd
MPD static, profiles urn:mpeg:dash:profile:isoff-live:2011
  representation 0: 3000 kbit/s, 1280x720, avc1.64001f
    4 segments, time scale 15360, availabilityTimeOffset 0
  representation 3: 128 kbit/s, audio, mp4a.40.2
    5 segments, time scale 44100, availabilityTimeOffset 0
0 errors, 0 warnings
```

The audio has 5 segments and the video 4: an AAC frame lasts 23.2 ms at 44.1 kHz, therefore the audio cannot be cut at exactly 4 seconds. This is normal in DASH and HLS. A sample rate of 48 kHz with segments of 1.92 or 3.84 seconds gives exact boundaries for both.

| Tool | Checks |
|---|---|
| `mediastreamvalidator`, `hlsreport` (Apple, macOS) | HLS, the reference for Apple devices |
| DASH-IF conformance tool | DASH and CMAF |
| `ffprobe -show_entries packet=pts_time,flags` | Key frames |
| `mp4dump` (Bento4), `MP4Box -info` | Structure of the boxes |
| `curl -I` | Headers, compression, cache |

## How a player chooses the bit rate

After each segment, the player knows the throughput of the download and the duration of the media in its buffer.

```mermaid
---
title: States of a player
---
stateDiagram-v2
  [*] --> Startup
  Startup --> Playing: buffer above the start level
  Playing --> Higher: throughput and buffer are good
  Higher --> Playing: next segment
  Playing --> Lower: throughput falls
  Lower --> Playing: next segment
  Playing --> Stalled: buffer empty
  Stalled --> Startup: lowest rendition
```

| Algorithm | Input | Strength | Weakness |
|---|---|---|---|
| Throughput | Moving averages of the download rate | Good start, simple | Wrong estimate with short segments or chunked transfer |
| Buffer (BBA) | Buffer level only | Uses the network well | Slow start; unusable with a live buffer of 2 seconds |
| BOLA | Buffer level, optimization theory | Proven bound, default in dash.js together with throughput | Frequent changes |
| MPC, robust MPC | Both + prediction | Best in research papers | Computing cost, needs a good prediction |
| L2A, LoL+ (dash.js) | Learned, low-latency rules | Made for live with small buffers | More difficult to tune |
| Pensieve and others | Neural network | Adapts to a population | Training, explanation |

Three algorithms in 25 lines:

```rust file=examples/adaptive/rust/abr_sim.rs tag=abr
/// Highest rate below a fraction of the estimated throughput. Two moving averages, one fast and
/// one slow: the smaller of the two reacts quickly to a drop and slowly to an increase.
fn throughput(s: &State) -> usize {
    let safe = 0.8 * s.fast.min(s.slow);
    LADDER.iter().rposition(|r| *r <= safe).unwrap_or(0)
}

/// BBA: a linear map from the buffer level to the bit rate. No estimate of the network.
fn buffer_based(s: &State) -> usize {
    let (reservoir, cushion) = (8.0, 16.0);
    let x = ((s.buffer - reservoir) / cushion).clamp(0.0, 1.0);
    let want = LADDER[0] + x * (LADDER[4] - LADDER[0]);
    LADDER.iter().rposition(|r| *r <= want).unwrap_or(0)
}

/// BOLA: maximize (V * (utility + gp) - buffer) / size, with a logarithmic utility.
fn bola(s: &State) -> usize {
    let u = |i: usize| (LADDER[i] / LADDER[0]).ln();
    let q = s.buffer / SEG;
    let (min_q, max_q) = (2.0, MAX_BUFFER / SEG - 1.0);
    let gp = (u(4) * min_q) / (max_q - min_q) + 1.0;
    let v = (max_q - 1.0) / (u(4) + gp);
    (0..5).max_by(|&a, &b| {
        let f = |i: usize| (v * (u(i) + gp) - q) / LADDER[i];
        f(a).total_cmp(&f(b))
    }).unwrap()
}
```

The simulator gives the same network to each of them, for five minutes of media:

| Network | Algorithm | Mean bit rate | Changes | Stalled |
|---|---|--:|--:|--:|
| 6.5 Mbit/s, falls to 1.2 for 60 s | Throughput | 2.69 Mbit/s | 9 | 0 s |
| | BBA | 4.96 Mbit/s | 55 | 1.8 s |
| | BOLA | 5.12 Mbit/s | 66 | 1.8 s |
| Oscillation from 1.5 to 6.5 Mbit/s | Throughput | 1.89 Mbit/s | 11 | 0 s |
| | BBA | 3.78 Mbit/s | 16 | 0 s |
| | BOLA | 3.79 Mbit/s | 50 | 0 s |
| 7 Mbit/s with holes of 6 s | Throughput | 3.91 Mbit/s | 15 | 0 s |
| | BBA | 5.62 Mbit/s | 32 | 0 s |
| | BOLA | 5.65 Mbit/s | 52 | 0 s |

The throughput rule is careful and stable. The buffer rules use the network almost completely, but they change often and can stall. Real players combine the two, and add hysteresis: BOLA-E, "abandon the request", and a limit on upward steps. Viewers dislike a stall much more than a low resolution.

## Low latency

Two designs solve the same problem: a player must receive media before the segment is complete.

### LL-HLS

The server publishes **parts** of 0.2 to 1 second. The player asks for the *next* version of the playlist, and the server **blocks** the answer until this version exists. There is no polling.

```mermaid
---
title: LL-HLS with blocking reload and preload hint
---
sequenceDiagram
  participant E as Encoder
  participant O as Origin
  participant P as Player
  P->>O: GET live.m3u8
  O-->>P: parts 2.0 to 2.3, PRELOAD-HINT part2.4
  par the part that does not exist yet
    P->>O: GET part2.4.mp4
  and the next playlist
    P->>O: GET live.m3u8?_HLS_msn=2&_HLS_part=4
  end
  Note over O: both requests wait
  E->>O: part 2.4 is ready
  O-->>P: part2.4.mp4
  O-->>P: playlist with part 2.4, hint part2.5
  P->>P: decode at once
```

| Tag | Meaning |
|---|---|
| `EXT-X-PART-INF:PART-TARGET=0.2` | Maximum duration of a part |
| `EXT-X-PART:DURATION=…,URI=…` | One part; `INDEPENDENT=YES` if it contains a key frame |
| `EXT-X-PRELOAD-HINT` | URI of the next part, before it exists |
| `EXT-X-SERVER-CONTROL` | `CAN-BLOCK-RELOAD`, `PART-HOLD-BACK` (at least 3 parts recommended), `CAN-SKIP-UNTIL` |
| `EXT-X-SKIP` | Playlist delta: only the new lines |
| `EXT-X-RENDITION-REPORT` | Last position of the other renditions, for a fast change |

### LL-DASH

The encoder sends each CMAF chunk to the origin as soon as it exists. The player requests the segment *early* (`availabilityTimeOffset`), and the server transmits it with HTTP chunked transfer while it grows.

```bash
ffmpeg -re -i input.mp4 -c:v libx264 -tune zerolatency -g 60 -c:a aac -f dash \
       -seg_duration 2 -frag_type duration -frag_duration 0.2 -streaming 1 -ldash 1 \
       -use_template 1 -use_timeline 0 -target_latency 3 \
       -utc_timing_url https://time.akamai.com/?iso -method PUT http://ORIGIN/live.mpd
```

The laboratory ran this command with a local directory as output. The manifest announces the early availability, and each segment of 2 seconds contained 10 chunks:

```xml
<SegmentTemplate timescale="1000000" duration="2000000" availabilityTimeOffset="1.800"
                 availabilityTimeComplete="false" ... />
```

The delivery itself was not tested: it needs an origin that accepts `PUT` and serves files that are still growing.

| | LL-HLS | LL-DASH |
|---|---|---|
| Unit | Part: a separate resource, or a byte range | Chunk inside the segment |
| Delivery | One request for each part, answer blocked | One request for each segment, chunked transfer |
| Requests at 0.2 s | 10 for each second (part + playlist) | 0.5 for each second (segments of 2 s) |
| Manifest | Reloaded for each part | Almost constant |
| Clock of the client | Not needed | Needed: `UTCTiming` |
| Throughput measurement | Reliable: complete parts | Difficult: the encoder limits the rate |
| Origin | Special logic | Standard server with chunked transfer |
| CDN | HTTP/2, blocking requests, query strings in the cache key | Must forward chunks without buffering |
| Players | AVPlayer, hls.js, Shaka | dash.js, Shaka |

The two can share the same CMAF chunks.

### An LL-HLS origin in Go

The complete server has less than 300 lines. It reads fragmented MP4 from FFmpeg, one fragment for each frame, and groups the fragments. The heart is a condition: *wait until part P of segment N exists.* A Go channel that is closed at each new part wakes all waiting requests.

```go file=examples/adaptive/go/llorigin/main.go tag=state
// stream holds the window. Readers wait on "changed", which is closed and replaced at each part.
type stream struct {
	mu      sync.Mutex
	init    []byte
	segs    []*segment
	first   int // media sequence number of segs[0]
	changed chan struct{}
	target  float64 // part target
	segDur  float64
	ended   bool
}

func (s *stream) broadcast() { close(s.changed); s.changed = make(chan struct{}) }

// find returns part p of segment n (p = -1: the complete segment), or a channel to wait on.
func (s *stream) find(n, p int) ([]byte, bool, <-chan struct{}) {
	s.mu.Lock()
	defer s.mu.Unlock()
	i := n - s.first
	if i < 0 {
		return nil, false, nil // out of the window
	}
	if i < len(s.segs) {
		g := s.segs[i]
		switch {
		case p >= 0 && p < len(g.parts):
			return g.parts[p].data, true, nil
		case p >= 0 && g.done:
			return nil, false, nil
		case p < 0 && g.done:
			var b bytes.Buffer
			for _, x := range g.parts {
				b.Write(x.data)
			}
			return b.Bytes(), true, nil
		}
	} else if i > len(s.segs)+1 || s.ended {
		return nil, false, nil
	}
	return nil, false, s.changed
}

```

```go file=examples/adaptive/go/llorigin/main.go tag=playlist
func (s *stream) playlist() string {
	s.mu.Lock()
	defer s.mu.Unlock()
	var b strings.Builder
	fmt.Fprintf(&b, "#EXTM3U\n#EXT-X-VERSION:9\n#EXT-X-TARGETDURATION:%d\n", int(s.segDur+.5))
	fmt.Fprintf(&b, "#EXT-X-SERVER-CONTROL:CAN-BLOCK-RELOAD=YES,PART-HOLD-BACK=%.3f\n", 3*s.target)
	fmt.Fprintf(&b, "#EXT-X-PART-INF:PART-TARGET=%.3f\n", s.target)
	fmt.Fprintf(&b, "#EXT-X-MEDIA-SEQUENCE:%d\n#EXT-X-MAP:URI=\"init.mp4\"\n", s.first)
	for i, g := range s.segs {
		n := s.first + i
		fmt.Fprintf(&b, "#EXT-X-PROGRAM-DATE-TIME:%s\n",
			g.start.UTC().Format("2006-01-02T15:04:05.000Z"))
		if i >= len(s.segs)-3 { // parts are listed only near the live edge
			for j, p := range g.parts {
				ind := ""
				if p.key {
					ind = ",INDEPENDENT=YES"
				}
				fmt.Fprintf(&b, "#EXT-X-PART:DURATION=%.5f,URI=\"part%d.%d.mp4\"%s\n", p.dur, n, j, ind)
			}
		}
		if g.done {
			d := 0.
			for _, p := range g.parts {
				d += p.dur
			}
			fmt.Fprintf(&b, "#EXTINF:%.5f,\nseg%d.mp4\n", d, n)
		}
	}
	if s.ended {
		b.WriteString("#EXT-X-ENDLIST\n")
	} else if n := len(s.segs); n > 0 {
		sn, pn := s.first+n-1, len(s.segs[n-1].parts)
		if s.segs[n-1].done {
			sn, pn = sn+1, 0
		}
		fmt.Fprintf(&b, "#EXT-X-PRELOAD-HINT:TYPE=PART,URI=\"part%d.%d.mp4\"\n", sn, pn)
	}
	return b.String()
}

```

```go file=examples/adaptive/go/llorigin/main.go tag=serve
func (s *stream) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	name := strings.TrimPrefix(r.URL.Path, "/")
	h := w.Header()
	h.Set("Access-Control-Allow-Origin", "*") // players run in pages of another origin
	n, p := -1, -1
	switch {
	case name == "live.m3u8":
		h.Set("Content-Type", "application/vnd.apple.mpegurl")
		h.Set("Cache-Control", "max-age=1")
		if q := r.URL.Query(); q.Has("_HLS_msn") { // blocking reload: answer when the part exists
			n, _ = strconv.Atoi(q.Get("_HLS_msn"))
			p, _ = strconv.Atoi(q.Get("_HLS_part"))
			if !q.Has("_HLS_part") {
				p = -1
			}
			if _, _, err := s.wait(r, n, p); err != nil {
				http.Error(w, err.Error(), http.StatusServiceUnavailable)
				return
			}
			h.Set("Cache-Control", "max-age=6") // the URL is unique: a CDN can share the answer
		}
		io.WriteString(w, s.playlist())
		return
	case name == "init.mp4":
		h.Set("Content-Type", "video/mp4")
		w.Write(s.init)
		return
	case strings.HasPrefix(name, "seg"):
		fmt.Sscanf(name, "seg%d.mp4", &n)
	case strings.HasPrefix(name, "part"):
		fmt.Sscanf(name, "part%d.%d.mp4", &n, &p)
	}
	data, ok, err := s.wait(r, n, p) // the hinted part is requested before it exists
	if !ok || err != nil {
		http.NotFound(w, r)
		return
	}
	h.Set("Content-Type", "video/mp4")
	h.Set("Cache-Control", "max-age=3600, immutable")
	w.Write(data)
}

func (s *stream) wait(r *http.Request, n, p int) ([]byte, bool, error) {
	timeout := time.After(3 * time.Duration(s.segDur*float64(time.Second)))
	for {
		data, ok, ch := s.find(n, p)
		if ch == nil {
			return data, ok, nil
		}
		select {
		case <-ch:
		case <-r.Context().Done():
			return nil, false, r.Context().Err()
		case <-timeout:
			return nil, false, fmt.Errorf("segment %d part %d is not available", n, p)
		}
	}
}

```

The client follows the live edge. It asks for the hinted part and for the next playlist at the same time:

```javascript file=examples/adaptive/nodejs/ll-client.mjs tag=follow
const get = async u => {
  const r = await fetch(abs(u));
  if (!r.ok) throw new Error(`${r.status} ${u}`);
  return r;
};
let pl = parse(await (await get(url)).text());
process.stdout.write(Buffer.from(await (await get(pl.map)).arrayBuffer()));
// Start at the last independent part, at least HOLD parts behind the edge
let i = Math.max(0, pl.parts.length - +hold);
while (i > 0 && !pl.parts[i].INDEPENDENT) i--;
let last = null, requests = 2, n = 0;
const key = p => p.msn * 1000 + p.part, stop = Date.now() + seconds * 1000;
let hinted = null;
for (const p of pl.parts.slice(i)) await play(p);
async function play(p) {
  const body = hinted?.uri === p.URI ? hinted.body : get(p.URI).then(r => r.arrayBuffer());
  process.stdout.write(Buffer.from(await body));
  last = key(p); n++; requests++;
}
while (!pl.end && Date.now() < stop) {
  // Request the next part before it exists: the answer starts when the encoder has produced it
  if (pl.hint) hinted = { uri: pl.hint, body: get(pl.hint).then(r => r.arrayBuffer()) };
  hinted?.body.catch(() => {});
  const { msn, part } = pl.next;
  pl = parse(await (await get(`${url}?_HLS_msn=${msn}&_HLS_part=${part}`)).text());
  requests++;
  for (const p of pl.parts) if (key(p) > last) await play(p);
}
```

```text
#EXT-X-PART:DURATION=0.20000,URI="part2.3.mp4"
#EXT-X-PRELOAD-HINT:TYPE=PART,URI="part2.4.mp4"
$ curl -w '%{time_total} s\n' 'http://127.0.0.1:8080/live.m3u8?_HLS_msn=2&_HLS_part=9'
blocking reload: 1.007859 s
client: 31 parts, 62 requests
```

The server kept the request open for one second, until part 2.9 existed.

### Measured latency

The time stamp is drawn in the picture (method of [Chapter 41](../41-low-latency-streaming/README.md)). Video of 1280×720 at 30 frames/s, x264 `zerolatency`, segments of 2 seconds, all on one machine.

| Method | p50 | p95 | Remark |
|---|--:|--:|---|
| HLS, reader with default rules | 6584 ms | 6594 ms | Three segments behind the edge |
| LL-HLS, parts of 0.2 s | 157 ms | 228 ms | Client without a safety buffer |

```mermaid
---
title: Ordinary HLS and LL-HLS, median latency in ms on one machine
---
xychart-beta
  x-axis ["HLS 2 s segments", "LL-HLS 0.2 s parts"]
  y-axis "ms" 0 --> 7000
  bar [6584, 157]
```

> [!IMPORTANT]
> 157 ms is the limit of the method, not a promise for a service. This client plays a part as soon as it arrives. A real player respects `PART-HOLD-BACK` (0.6 s here), keeps a buffer against jitter, and crosses a CDN: 2 to 4 seconds is a realistic result.

FFmpeg also played the LL-HLS playlist, but it ignores the parts and behaves as with ordinary HLS.

## Encryption and DRM

| Method | Encrypts | Key delivery | Protects against |
|---|---|---|---|
| Signed URLs, tokens | Nothing | — | Links that are copied |
| HLS `AES-128` | Complete segment, AES-CBC | URL in the playlist, over HTTPS | Theft from the cache |
| HLS `SAMPLE-AES` | Samples | URL or FairPlay | The same |
| CENC `cenc` | Samples, AES-CTR | DRM license | Copy, with PlayReady and Widevine |
| CENC `cbcs` | 1 block of 10, AES-CBC | DRM license | Copy, with **all** DRM systems |

```mermaid
---
title: Playback of protected content
---
sequenceDiagram
  participant P as Player
  participant C as CDN
  participant D as Decryption module of the device
  participant L as License server
  P->>C: manifest and initialization segment
  C-->>P: key ID, pssh box
  P->>D: EME: create a session with the pssh
  D-->>P: license request
  P->>L: request + token of the user
  L-->>P: license: keys, rights, expiration
  P->>D: update the session
  P->>C: encrypted segments
  P->>D: decrypt and decode, on a protected path
```

| DRM | Devices | Scheme |
|---|---|---|
| Widevine | Chrome, Firefox, Edge, Android, TV sets | `cenc`, `cbcs` |
| PlayReady | Windows, Xbox, TV sets | `cenc`, `cbcs` (version 4) |
| FairPlay | Apple | `cbcs` |

DRM needs a contract with the vendor, or a service that has one. On a Linux desktop, Widevine works at its software level (L3), and services often limit the resolution. Encrypt with `cbcs` for one set of files.

AES-128 with FFmpeg: the key information file contains the public URI, the local path, and the IV.

```bash
openssl rand 16 > key.bin
printf 'https://keys.example.com/key.bin\nkey.bin\n%s\n' "$(openssl rand -hex 16)" > info
ffmpeg -i src.mp4 -c copy -f hls -hls_time 4 -hls_list_size 0 -hls_key_info_file info x.m3u8
```

```text
#EXT-X-KEY:METHOD=AES-128,URI="key.bin",IV=0x30c0c9c01ff2dc4b43ec45fd5db21ce3
$ ffprobe x0.ts
x0.ts: Invalid data found when processing input
```

The security is that of the key URL: protect it with authentication. MP4 with CENC and a raw key, for tests:

```bash
ffmpeg -i src.mp4 -c copy -encryption_scheme cenc-aes-ctr \
       -encryption_key 00112233445566778899aabbccddeeff \
       -encryption_kid 112233445566778899aabbccddeeff00 cenc.mp4
ffplay -decryption_key 00112233445566778899aabbccddeeff cenc.mp4
```

## Advertisements and events

**SCTE-35** messages mark the places where an advertisement can start. In MPEG-TS, they travel in their own PID. In HLS, they become `EXT-X-DATERANGE` with `SCTE35-OUT` and `SCTE35-IN`; in DASH, an `EventStream` or `emsg` boxes.

| Insertion | Where | Advantage | Problem |
|---|---|---|---|
| Client side | The player loads another manifest | Exact measurement | Ad blockers, pause at the change |
| Server side (SSAI) | The manifest is rewritten for each viewer | Continuous | One manifest for each viewer; discontinuities |
| Server guided | The manifest contains a link (HLS *interstitials*) | Caches stay useful | Recent players only |

A splice needs a key frame at the exact time: the encoder must obey the SCTE-35 message.

## Origin, cache, and CDN

| Resource | `Cache-Control` | Reason |
|---|---|---|
| Segment, initialization | `max-age=31536000, immutable` | Never changes: never reuse a name |
| Live playlist | `max-age=1` or half a target duration | Changes at each segment |
| VOD playlist | `max-age=3600` | Stable |
| LL-HLS blocking reload | Short; the query string is in the cache key | One answer for all viewers |
| Error 404 of a segment | `max-age=1` | A long negative cache breaks the live edge |

```nginx
types { application/vnd.apple.mpegurl m3u8; application/dash+xml mpd;
        video/mp4 mp4 m4s; video/mp2t ts; }
location /live/ {
    root /var/www;
    add_header Access-Control-Allow-Origin * always;
    add_header Access-Control-Expose-Headers "Content-Length, Date" always;
    location ~ \.(m3u8|mpd)$ { add_header Cache-Control "max-age=1";
                               add_header Access-Control-Allow-Origin * always; gzip on; }
    location ~ \.(m4s|ts|mp4)$ { add_header Cache-Control "max-age=31536000, immutable";
                                 add_header Access-Control-Allow-Origin * always; }
}
```

Two traps: in nginx, an `add_header` in an inner block cancels those of the outer block; and a page on another domain cannot read a segment without the CORS header, although `curl` succeeds. This configuration was not run here.

- **Request collapsing** (`proxy_cache_lock on`): 1,000 viewers ask for the same new segment in the same second, and the origin must receive one request.
- **Order of writing.** Upload the segment first, the playlist last. FFmpeg writes a temporary file and renames it (`-hls_flags temp_file`).
- **Origin shield.** One cache layer in front of the origin, for all regions.
- **CMCD.** The player sends its buffer level and its bit rate in the request (`CMCD-*`), and the CDN logs show which viewers stall.

| Server | Input | Output | Use |
|---|---|---|---|
| nginx + files | Any packager | HLS, DASH | Production, simple, robust |
| nginx-rtmp-module | RTMP | HLS, DASH, RTMP | Old installations |
| MediaMTX | RTSP, RTMP, SRT, WebRTC, UDP | HLS, LL-HLS, WebRTC, RTSP, SRT | One binary: laboratories, cameras |
| SRS | RTMP, SRT, WebRTC | HLS, HTTP-FLV, WebRTC, DASH | Medium platforms |
| OvenMediaEngine | RTMP, SRT, WebRTC | LL-HLS, WebRTC | Low latency with a ladder |
| Commercial: Wowza, Unified Streaming, Nimble | Many | Many, DRM | Support contracts |

## Players

| Player | HLS | DASH | Low latency | DRM | Choose it for |
|---|---|---|---|---|---|
| hls.js | Yes | No | LL-HLS | EME | Web pages with HLS |
| dash.js | No | Yes | LL-DASH, reference | EME | DASH, tests of new features |
| Shaka Player | Yes | Yes | Both | EME, very complete | Services with DRM |
| Video.js (VHS) | Yes | Yes | Partial | Plug-in | User interface and plug-ins |
| AVPlayer, Safari | Yes | No | LL-HLS | FairPlay | Apple |
| ExoPlayer (Media3) | Yes | Yes | Both | Widevine | Android |
| VLC | Yes | Yes | No | No | Tests, desktop |
| GStreamer `playbin3` | `hlsdemux2` | `dashdemux2` | LL-HLS | No | Embedded devices |
| FFmpeg, mpv | Yes | Yes | No | No | Scripts, conversion |

```html file=examples/adaptive/web/player.html
<!doctype html>
<title>hls.js, low latency</title>
<video id="v" controls autoplay muted playsinline></video><pre id="s"></pre>
<script src="https://cdn.jsdelivr.net/npm/hls.js@1"></script>
<script>
const url = new URLSearchParams(location.search).get('u') ?? '/live.m3u8';
if (Hls.isSupported()) {
  const h = new Hls({ lowLatencyMode: true, maxLiveSyncPlaybackRate: 1.2, backBufferLength: 10 });
  h.loadSource(url); h.attachMedia(v);
  h.on(Hls.Events.ERROR, (e, d) => {          // recovery is the task of the application
    if (!d.fatal) return;
    if (d.type === Hls.ErrorTypes.MEDIA_ERROR) h.recoverMediaError(); else h.startLoad();
  });
  setInterval(() => s.textContent = `latency ${h.latency?.toFixed(2)} s
target ${h.targetLatency?.toFixed(2)} s
level ${h.currentLevel}, dropped ${v.getVideoPlaybackQuality().droppedVideoFrames}`, 500);
} else v.src = url;                            // Safari: native HLS
</script>
```

This page was not run in the laboratory, which has no browser. The error handler is not optional: without it, one network failure stops the picture forever.

GStreamer and VLC on the command line:

```bash
gst-launch-1.0 playbin3 uri=http://HOST/h/main.m3u8
gst-launch-1.0 uridecodebin3 uri=http://HOST/d/live.mpd ! videoconvert ! autovideosink
vlc --adaptive-logic=highest http://HOST/h/main.m3u8      # predictive, rate, fixedrate, lowest
ffmpeg -i http://HOST/h/main.m3u8 -map 0:v:0 -map 0:a:0 -c copy recording.mp4
```

FFmpeg and `ffplay` do not adapt: they select streams with `-map`, and `ffprobe` shows the variants as *programs*. FFmpeg downloads every rendition that you do not discard with `-map`.

## Diagnosis

| Symptom | Probable cause | Verification |
|---|---|---|
| Black screen, error in the console | CORS or MIME type | `curl -I -H 'Origin: https://a.com' URL` |
| Picture freezes at each quality change | Key frames are not aligned | `playlist_check.py --media` |
| Live works for 30 s, then stops | Segments deleted too early, `MEDIA-SEQUENCE` wrong | Reload the playlist by hand |
| 404 at the live edge | Clock (DASH), or playlist uploaded before the segment | `UTCTiming`, order of writing |
| Never leaves the lowest quality | `BANDWIDTH` too high, or one segment is slow | Network panel, `curl -w '%{speed_download}'` |
| No sound after an advertisement | Missing `EXT-X-DISCONTINUITY`, other sample rate | `ffprobe` on both segments |
| Works in VLC, not in Safari | `CODECS`, `hev1` instead of `hvc1`, no fMP4 | `-tag:v hvc1`, Apple validator |
| Latency increases during the day | Player never catches up after stalls | Playback rate 1.05, `maxLiveSyncPlaybackRate` |

## Summary

- One set of CMAF segments with an HLS and a DASH manifest reaches every device.
- Fixed GOP, no scene-change key frames, the same boundaries everywhere: verify it with a program.
- The manifest gives the peak bit rate, and the player combines throughput and buffer level.
- LL-HLS blocks requests for small parts; LL-DASH sends a growing segment. Both need a careful server and CDN.
- Three segments behind the edge is the rule that makes ordinary HLS slow: 6.6 seconds in the laboratory with segments of 2 seconds.
- Segments are immutable, playlists are short-lived, and both need the CORS header.
