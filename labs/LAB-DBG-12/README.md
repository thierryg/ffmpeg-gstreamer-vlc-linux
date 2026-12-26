# LAB-DBG-12: Create an automated hardware diagnostic report

## Objective

Produce a report with the four discovery levels, validate it, and check that it contains nothing private. Time: 20 minutes.

## Prerequisites

- The laboratory image; a GPU is useful but not necessary.
- [Chapter 35](../../docs/35-automated-diagnostics/README.md).

## Source code

[`run.gpu.sh`](run.gpu.sh) runs [`mmdiag`](../../tools/multimedia-diagnostics/README.md) and validates the JSON against its schema.

## Procedure

1. Run `tests/run.sh labs/LAB-DBG-12/run.gpu.sh`.
2. Open `results/LAB-DBG-12/mmdiag.html`.
3. For each finding, separate the evidence from the hypothesis, and run the recommended command.
4. Run `python3 -m mmdiag standard` on your machine, outside the container. Compare the findings.
5. Add a rule in `analyze.py`, for example "fewer than 4 CPUs".

## Expected results

```text
hardware: 2 items
kernel: 2 items
media: 4 items
application: 4 items
error    video node /dev/video0 is not accessible for this user
warning  ALSA cards exist but no sound server answers
warning  VA-API does not initialize on /dev/dri/renderD129
schema: valid
privacy: no host name, no MAC address
```

The three first findings are true and expected *in a container*: the cameras were not given to it, and it has no sound server. `renderD129` is an NVIDIA card, without VA-API. A finding is a fact, not always a fault.

## Validation

- The schema is valid.
- You can say for each finding whether it is a fault in your context.

## Troubleshooting

| Symptom | Action |
|---|---|
| Exit code 1 | At least one finding has the severity `error`: this is the interface, not a crash |
| Empty GPU section | No `/dev/dri` in the container |
| `jsonschema` absent | `pip install jsonschema`, only for the validation |
