# LAB-DBG-15: Generate a complete multimedia system report

## Objective

From a failure to an archive that another person can use: system, logs, analysis, graphs. Time: 45 minutes.

## Prerequisites

- The laboratories LAB-DBG-11 and LAB-DBG-12.
- [Chapter 35](../../docs/35-automated-diagnostics/README.md) and [chapter 36](../../docs/36-log-analysis/README.md).

## Source code

[`run.gpu.sh`](run.gpu.sh) runs `mmdiag`, [`collect-logs.sh`](../../examples/logging/collect-logs.sh), `mmlog`, and `mmviz`. The failure is an encoding on a GPU node that does not exist.

## Procedure

1. Run `tests/run.sh labs/LAB-DBG-15/run.gpu.sh`.
2. Read `log-report.md` first, then the system report.
3. Find in `run/meta.json` what is necessary to reproduce the problem.
4. Open the graph of the pipeline that works.
5. Read all the files as if you were a stranger: is there private data?
6. Do it again with a failure of your own system.

## Expected results

```text
run: exit code 234, session 20261226-104726-457
the failure is expected
run-ok: exit code 0, session 20261226-104727-467
| device-initialization | x2 | the device node, the driver, or the user-space library is not ready |
| hardware-acceleration | x1 | the hardware path is not usable; ... |
23
-rw-r--r-- 1 lab lab 173106 report.tar.gz
```

A good report answers five questions: which system, which command, which first error, what works, and what was already tried.

## Validation

- Another person finds the cause (`/dev/dri/renderD190` does not exist) with the archive only.
- The archive contains a case that works, for comparison.

## Troubleshooting

| Symptom | Action |
|---|---|
| `kernel.log` is empty | No journal in a container: run `collect-logs.sh` on the host |
| No graph | The program is not a GStreamer program, or does not call `GST_DEBUG_BIN_TO_DOT_FILE` |
