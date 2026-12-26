//! hwpick OUT [ENCODER...]: tries the encoders at the same time, then uses the best one.
use std::process::{Command, ExitCode, Output, Stdio};
use std::{env, io, thread};

// BOOK:try
fn command(name: &str, frames: u32, out: &[&str]) -> Command {
    let mut c = Command::new("ffmpeg");
    c.args(["-nostdin", "-y", "-v", "error"]).stdin(Stdio::null());
    let mut filter = "format=nv12".to_string();
    if name.ends_with("_vaapi") {
        let node = env::var("VAAPI_DEVICE").unwrap_or("/dev/dri/renderD128".into());
        c.arg("-vaapi_device").arg(node);
        filter += ",hwupload";                          // this encoder accepts only GPU surfaces
    }
    c.args(["-f", "lavfi", "-i", "testsrc2=size=1280x720:rate=30", "-frames:v"])
        .arg(frames.to_string())
        .args(["-vf", &filter, "-c:v", name, "-b:v", "2M"]).args(out);
    c
}

/// Ok(()) if five frames were encoded, or the first line of the error.
fn attempt(name: &str) -> Result<(), String> {
    let Output { status, stderr, .. } =
        command(name, 5, &["-f", "null", "-"]).output().map_err(|e: io::Error| e.to_string())?;
    if status.success() { return Ok(()) }
    let text = String::from_utf8_lossy(&stderr);
    Err(format!("{status}: {}", text.lines().next().unwrap_or("no message")))
}

fn pick(names: &[String]) -> Option<&String> {
    let results: Vec<_> = thread::scope(|s| {           // scoped threads can borrow "names"
        let jobs: Vec<_> = names.iter().map(|n| s.spawn(move || attempt(n))).collect();
        jobs.into_iter().map(|j| j.join().unwrap_or(Err("panic".into()))).collect()
    });
    for (n, r) in names.iter().zip(&results) {
        println!("{n:12} {:.110}", r.as_ref().map_or_else(String::as_str, |()| "OK"));
    }
    names.iter().zip(&results).find(|(_, r)| r.is_ok()).map(|(n, _)| n)
}
// BOOK:end

fn main() -> ExitCode {
    let mut names: Vec<String> = env::args().skip(1).collect();
    if names.is_empty() {
        eprintln!("usage: hwpick OUT [ENCODER...]");
        return ExitCode::from(2);
    }
    let out = names.remove(0);
    if names.is_empty() {
        names = ["h264_nvenc", "h264_vaapi", "h264_qsv", "libx264"].map(String::from).to_vec();
    }
    let Some(best) = pick(&names) else { return ExitCode::FAILURE };
    println!("selected {best}");
    match command(best, 90, &[&out]).status() {
        Ok(s) if s.success() => ExitCode::SUCCESS,
        r => { eprintln!("{r:?}"); ExitCode::FAILURE }
    }
}
