//! convert IN OUT [LIMIT]: H.264 + AAC with progress. "q" + Enter, or LIMIT seconds, cancels.
//! Standard library only: std cannot send SIGINT, but ffmpeg also stops when it reads "q".
use std::io::{self, BufRead, BufReader, Read, Write};
use std::process::{Command, ExitCode, Stdio};
use std::sync::atomic::{AtomicBool, Ordering::SeqCst};
use std::{env, fs, path::Path, sync::Arc, thread, time::Duration};

enum Failure { Canceled, Failed(String) }

// BOOK:run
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
// BOOK:end

fn duration(input: &str) -> f64 {
    let o = Command::new("ffprobe")
        .args(["-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", input])
        .output();
    o.ok().and_then(|o| String::from_utf8_lossy(&o.stdout).trim().parse().ok()).unwrap_or(0.0)
}

fn main() -> ExitCode {
    let a: Vec<String> = env::args().collect();
    if a.len() < 3 {
        eprintln!("usage: convert IN OUT [LIMIT]");
        return ExitCode::from(2);
    }
    let total = duration(&a[1]);
    let show = |us: f64| if total > 0.0 { eprint!("\r{:3.0} %", us / 1e4 / total) };
    match convert(&a[1], Path::new(&a[2]), a.get(3).and_then(|s| s.parse().ok()), show) {
        Ok(()) => { eprintln!("\rdone "); ExitCode::SUCCESS }
        Err(Failure::Canceled) => { eprintln!("\rcanceled"); ExitCode::from(130) }
        Err(Failure::Failed(e)) => { eprintln!("\r{e}"); ExitCode::FAILURE }
    }
}
