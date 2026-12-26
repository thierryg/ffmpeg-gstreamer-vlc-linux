# toolcheck

Shows which of the audio, video, and diagnostic tools of the book are installed, and how to install the others.
It needs only Python 3.8, runs no tool of the list, and does not need root.

```bash
python3 tools/toolcheck/toolcheck.py                    # summary by category
python3 tools/toolcheck/toolcheck.py --missing          # install command for this distribution
python3 tools/toolcheck/toolcheck.py --search latency   # which tool measures a latency?
python3 tools/toolcheck/toolcheck.py --json > tools-report.json
```

`tools.json` holds one tool per line: category, name, purpose, packages (`debian`, `fedora`, `arch`; the prefixes
`aur:` and `rpmfusion:` name another repository), root rights, chapter of the book, command, status, and note.

| Status | Meaning |
|---|---|
| `ok`, `note` | A program of Debian 13 |
| `library`, `module` | Not a program: tested with pkg-config, Python import, or modinfo |
| `absent` | Not in Debian 13 |
| `name` | Exists under another name |
| `obsolete` | Replaced; the command column shows the replacement |

The tables of appendix B are generated from this file:
`toolcheck.py --markdown docs/b-command-reference/README.md`. Tests: `tests/run.sh tests/tools-inventory.sh`.
