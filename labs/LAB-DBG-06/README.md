# LAB-DBG-06: Trace multimedia system calls

## Objective

Use a profile of system calls to understand what a program waits for. Time: 30 minutes.

## Prerequisites

- The laboratory image. No root: a user can trace their own programs.
- [Chapter 30](../../docs/30-logging-and-tracing/README.md), section "Other calls in a media program".

## Source code

[`run.sh`](run.sh) traces a transcoding, the reading of an MP4 file, a live pipeline, and a missing file.

## Procedure

1. Run `tests/run.sh labs/LAB-DBG-06/run.sh`.
2. Look at the first line of the profile, and explain why it is `futex`.
3. In part 2, explain the jump to the position 129989, then back to 48.
4. In part 3, explain which calls wait, and why this is normal.
5. Move the index of the file with `-movflags +faststart`, and run part 2 again.

## Expected results

```text
% time     seconds  usecs/call     calls    errors syscall
 98.83    3.551887         773      4592       372 futex
  0.38    0.013750          14       932           mprotect
== 2. an MP4 file with its index at the end: reads and seeks
lseek(3, 129989, SEEK_SET)              = 129989
lseek(3, 48, SEEK_SET)                  = 48
== 3. blocking calls longer than 50 ms in a live pipeline
futex               5 calls    2.46 s
ppoll              11 calls    7.08 s
```

`futex` is time spent *waiting*, summed over all the threads: it is not CPU time. The jump goes to the index (`moov`) at the end of the file: on HTTP it costs one more request.

## Validation

- With `+faststart`, the jump to the end disappears.
- You do not conclude from 98 % in `futex` that the locks are slow.

## Troubleshooting

| Symptom | Action |
|---|---|
| `Operation not permitted` | The container forbids `ptrace`: use a recent Docker, or `--cap-add SYS_PTRACE` |
| Different numbers | Normal: they depend on the load and on the number of CPUs |
