# mmdiag: multimedia diagnostics

Read-only report on the audio, video, GPU, and media software of a Linux machine. Python 3.9 or later, no dependency. Described in [chapter 35](../../docs/35-automated-diagnostics/README.md).

```bash
python3 -m mmdiag quick                             # Markdown on the standard output
python3 -m mmdiag comprehensive -f all -o report    # JSON, YAML, Markdown, HTML, CSV, SVG, DOT
python3 -m mmdiag audio-only -f json
```

| Mode | Content |
|---|---|
| `quick` | system, PCI, USB, GPU, audio, video |
| `standard` | adds network, frameworks, libraries, acceleration, kernel messages |
| `comprehensive` | adds encoding tests, streaming tools, JACK |
| `hardware-only`, `audio-only`, `video-only`, `acceleration-only`, `streaming-only` | one domain |
| `debug` | comprehensive, with the log of all the commands |

| Option | Effect |
|---|---|
| `-f`, `-o` | formats, directory |
| `-c FILE` | JSON file that overrides `config/default.json`: timeout, disabled commands, thresholds |
| `--no-anonymize` | keeps serial numbers, addresses, names |
| `--query-cameras` | opens the video nodes to list the formats; never streams |
| `--no-acceleration-test` | no synthetic encoding |

Exit code: 0, or 1 if a finding has the severity `error`.

| Directory | Content |
|---|---|
| `mmdiag/` | `runner` (commands), `collect` (facts), `analyze` (rules), `anonymize`, `output`, `cli` |
| `schemas/` | JSON Schema of the report |
| `samples/` | a real report in each format, from the laboratory container with two GPUs |
| `tests/` | `pytest`; needs `jsonschema`, and `yaml` for one check |

Safety: no root, no shell, a timeout on each command, no write outside the output directory. Read a report before you publish it: names given by people to their devices are not detected.

`dot` (Graphviz) is necessary for the SVG and HTML graphs only.
