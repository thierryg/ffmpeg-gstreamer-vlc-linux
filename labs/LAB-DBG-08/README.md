# LAB-DBG-08: Profile multimedia scheduling latency with perf

## Objective

Measure how long an audio thread waits for a CPU, without load, with load, and with a high priority. Time: 30 minutes.

## Prerequisites

- The laboratory image and KVM; the script runs as root inside the virtual machine only.
- [Chapter 30](../../docs/30-logging-and-tracing/README.md), section "Scheduling latency".

## Source code

[`run.vm.sh`](run.vm.sh) plays silence on the virtual card `snd-aloop` and uses [`sched-latency.sh`](../../examples/tracing/sched-latency.sh). The load is eight infinite loops on four CPUs.

## Procedure

1. Run `tests/run.sh labs/LAB-DBG-08/run.vm.sh` three times.
2. Write the average and the maximum for the three cases.
3. Compare the maximum with the buffer: 3840 frames at 48 kHz = 80 ms.
4. Reduce the buffer to 256 frames and run again.

## Expected results

```text
== idle
  aplay:372  |     31.472 ms |      852 | avg:   0.039 ms | max:   3.170 ms
== loaded
  aplay:398  |     22.273 ms |      856 | avg:   0.050 ms | max:   5.067 ms
== priority
  aplay:432  |     20.141 ms |      929 | avg:   0.038 ms | max:   4.711 ms
idle: 0 underruns
loaded: 0 underruns
priority: 0 underruns
```

The three cases are close, and another run gives another order: in one of our runs, the maximum with load was 7.8 ms. The host computer was busy, and the virtual CPUs themselves wait for a real one. **This environment cannot prove that the priority helps.** Run the test on real hardware for a decision. The method is valid everywhere: maximum delay against buffer duration.

## Validation

- You have three runs, and you give a range, not one value.
- You explain why the average is not useful.

## Troubleshooting

| Symptom | Action |
|---|---|
| The script ends with a timeout | The host is loaded: `LAB_TIMEOUT=235` |
| `perf` refuses | Version different from the kernel: install `linux-perf` |
| Many underruns shorter than 0.1 ms | Timer of `snd-aloop` with a buffer that is too small |
