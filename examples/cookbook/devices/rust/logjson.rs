//! logjson.rs: runs ffmpeg and gst-launch, and gives one JSON stream. Standard library only.
//! rustc -O --edition 2021 -o logjson logjson.rs ; JOB=id ./logjson FILE
use std::io::{BufRead, BufReader, Write};
use std::process::{Command, Stdio};
use std::time::{SystemTime, UNIX_EPOCH};
use std::{env, io, thread};

// BOOK:log
struct Record<'a> { level: &'a str, component: &'a str, msg: &'a str }

// BOOK:end
fn quote(s: &str) -> String {                       // {:?} of Rust is not JSON: \u{1b}
    s.chars().fold(String::from("\""), |o, c| match c {
        '"' | '\\' => o + "\\" + &c.to_string(),
        c if c < ' ' => o + &format!("\\u{:04x}", c as u32),
        c => o + &c.to_string(),
    }) + "\""
}

// BOOK:log
fn emit(source: &str, r: &Record) {
    let job = env::var("JOB").unwrap_or_default();
    let mut out = io::stdout().lock();              // time and write under the same lock
    let t = SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or_default().as_secs_f64();
    let (level, component, job, msg) = (r.level, quote(r.component), quote(&job), quote(r.msg));
    let _ = writeln!(out, "{{\"ts\":{t:.6},\"level\":\"{level}\",\"source\":\"{source}\",\
        \"component\":{component},\"job\":{job},\"msg\":{msg}}}");
}

fn level(s: &str) -> &'static str {
    match s.to_ascii_lowercase().as_str() {
        "error" | "fatal" | "panic" => "ERROR",
        "warn" | "warning" => "WARN",
        _ => "INFO",
    }
}

/// "[h264 @ 0x55..] [error] text": the last bracket is the level, the one before the component.
fn parse_av(line: &str) -> Option<Record<'_>> {
    let (mut rest, mut component, mut last) = (line, "", "");
    while let Some((inside, after)) = rest.strip_prefix('[').and_then(|r| r.split_once("] ")) {
        match inside.split_once(" @ ") {
            Some((name, _)) => component = name,
            None => last = inside,
        }
        rest = after;
    }
    (!last.is_empty()).then(|| Record { level: level(last), component, msg: rest })
}

/// time, pid, thread, level, category, place, text
fn parse_gst(line: &str) -> Option<Record<'_>> {
    let mut w = line.split_whitespace();
    w.next().filter(|t| t.starts_with("0:"))?;
    let (l, component, place) = (w.nth(2)?, w.next()?, w.next()?);
    let msg = line.split_once(place)?.1.trim_start();
    Some(Record { level: level(l), component, msg })
}
// BOOK:end

fn follow(source: &str, parse: fn(&str) -> Option<Record<'_>>, mut c: Command) {
    c.stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::piped());
    let status = c.spawn().and_then(|mut p| {
        let lines = BufReader::new(p.stderr.take().unwrap()).split(b'\n');
        for line in lines.map_while(Result::ok) {
            if let Some(r) = parse(&String::from_utf8_lossy(&line)) { emit(source, &r) }
        }
        p.wait()
    });
    let msg = format!("{source}: {status:?}");
    emit("app", &Record { level: "INFO", component: "main", msg: &msg });
}

fn main() {
    let file = env::args().nth(1).expect("usage: logjson FILE");
    emit("app", &Record { level: "INFO", component: "main", msg: "start" });
    let mut av = Command::new("ffmpeg");
    av.args(["-hide_banner", "-nostdin", "-loglevel", "repeat+level+warning",
             "-i", &file, "-f", "null", "-"]);
    let mut gst = Command::new("gst-launch-1.0");
    gst.envs([("GST_DEBUG", "2"), ("GST_DEBUG_NO_COLOR", "1")]).args(["-q", "filesrc"])
        .arg(format!("location={file}"))
        .args(["!", "qtdemux", "!", "h264parse", "!", "avdec_h264",
               "!", "fakesink", "sync=false"]);
    thread::scope(|s| {
        s.spawn(|| follow("ffmpeg", parse_av, av));
        s.spawn(|| follow("gst", parse_gst, gst));
    });
}
