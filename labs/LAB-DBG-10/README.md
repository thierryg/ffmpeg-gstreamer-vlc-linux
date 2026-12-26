# LAB-DBG-10: Custom FFmpeg log callback

## Objective

Transform the messages of the FFmpeg libraries into JSON lines that a log collector understands. Time: 30 minutes.

## Prerequisites

- A C compiler, the development packages of FFmpeg, and `jq`.
- [Chapter 7](../../docs/07-ffmpeg-api/README.md), section "Logs".

## Source code

`examples/ffmpeg/c/logcb.c` contains the callback; [`run.sh`](run.sh) decodes a good file and a damaged one.

## Procedure

1. Run `tests/run.sh labs/LAB-DBG-10/run.sh`.
2. Read the callback: where is the level tested, and why is there a lock?
3. Remove the lock and compile with `-fsanitize=thread`. Decode with several threads.
4. Send the lines to the journal: `./logcb bad.ts 2>&1 >/dev/null | systemd-cat -t decoder`.

## Expected results

```text
== good
0 lines, valid JSON
== bad
150 frames, 77 errors, 0 warnings
145 lines, valid JSON
     77 error h264
     68 info h264
{"mono":329258.529572,"level":"error","component":"h264","object":"0x649685a279c0",
 "msg":"error while decoding MB 0 30, bytestream 14021"}
```

The number of errors depends on the encoded file. All 150 pictures are present, because the decoder conceals the damage: without the log, the program would not know that the file is bad.

## Validation

- `jq` reads each line, also when a message contains quotes or when several threads write.
- No error exists for the good file.

## Troubleshooting

| Symptom | Action |
|---|---|
| Lines cut in two | FFmpeg writes some lines in several calls: join them until the line feed, as the program does |
| Too many lines | `av_log_set_level` is not applied before a custom callback: test the level inside |
| Crash at the end | The callback uses memory that was released: restore `av_log_default_callback` first |
