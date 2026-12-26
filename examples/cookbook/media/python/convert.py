#!/usr/bin/env python3
"""convert.py IN OUT [LIMIT]: H.264 + AAC with progress. Ctrl-C, or LIMIT seconds, cancels."""
import asyncio
import signal
import sys
from pathlib import Path


# BOOK:run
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
# BOOK:end


async def duration(source):
    p = await asyncio.create_subprocess_exec(
        "ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", source,
        stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.DEVNULL)
    text = (await p.communicate())[0].decode().strip()
    return float(text) if text.replace(".", "").isdigit() else 0


async def main(source, out, limit=None):
    total = await duration(source)

    def show(t):
        if total:
            print(f"\r{100 * t / total:3.0f} %", end="", file=sys.stderr)
    async with asyncio.timeout(float(limit) if limit else None):
        await convert(source, out, show)


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit("usage: convert.py IN OUT [LIMIT]")
    try:
        asyncio.run(main(*sys.argv[1:4]))
        print("\rdone ", file=sys.stderr)
    except (KeyboardInterrupt, TimeoutError):
        print("\rcanceled", file=sys.stderr)
        sys.exit(130)
    except RuntimeError as e:
        sys.exit(f"\r{e}")
