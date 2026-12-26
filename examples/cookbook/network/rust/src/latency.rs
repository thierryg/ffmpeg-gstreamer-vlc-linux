//! One-way delay and clock offset with four time stamps (same contract as latency.c).
//!     latency serve PORT | latency probe HOST PORT COUNT
use std::time::{Duration, SystemTime, UNIX_EPOCH};
use std::{env, io, net::UdpSocket, thread};

fn now() -> i64 {
    let skew = env::var("CLOCK_SKEW_MS").ok().and_then(|s| s.parse::<f64>().ok());
    // An error is possible: the wall clock can be set before 1970. Never use it for durations.
    let t = SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_nanos() as i64);
    t + (skew.unwrap_or(0.0) * 1e6) as i64
}

fn field(b: &[u8], at: usize) -> i64 {
    i64::from_be_bytes(b[at..at + 8].try_into().unwrap())
}

// BOOK:probe
fn probe(addr: &str, count: u32) -> io::Result<()> {
    let s = UdpSocket::bind("0.0.0.0:0")?;
    s.connect(addr)?;
    s.set_read_timeout(Some(Duration::from_millis(200)))?;
    let mut all: Vec<(i64, i64, i64)> = Vec::new(); // round trip, offset, forward + offset
    for i in 0..count {
        let mut b = [0; 32];
        b[..4].copy_from_slice(b"LAT1");
        b[4..8].copy_from_slice(&i.to_be_bytes());
        b[8..16].copy_from_slice(&now().to_be_bytes());
        s.send(&b)?;
        if s.recv(&mut b).is_ok_and(|n| n == 32) && b[4..8] == i.to_be_bytes() {
            let (t4, t1, t2, t3) = (now(), field(&b, 8), field(&b, 16), field(&b, 24));
            all.push(((t4 - t1) - (t3 - t2), ((t2 - t1) + (t3 - t4)) / 2, t2 - t1));
        }
        thread::sleep(Duration::from_millis(5));
    }
    let &(rtt, offset, _) = all.iter().min().ok_or(io::Error::other("no answer"))?;
    all.sort_by_key(|s| s.2);
    let p = |q: usize| (all[(all.len() - 1) * q / 100].2 - offset) as f64 / 1e6;
    println!("answers {}/{count}, rtt min {:.3} ms, clock offset {:.3} ms", all.len(),
             rtt as f64 / 1e6, offset as f64 / 1e6);
    println!("one-way p50 {:.3} ms, p95 {:.3} ms, p99 {:.3} ms, max {:.3} ms",
             p(50), p(95), p(99), p(100));
    Ok(())
}
// BOOK:end

fn serve(port: &str) -> io::Result<()> {
    let (s, mut b) = (UdpSocket::bind(format!("0.0.0.0:{port}"))?, [0; 64]);
    loop {
        let (n, from) = s.recv_from(&mut b)?;
        let t2 = now();
        if n == 32 && b.starts_with(b"LAT1") {
            b[16..24].copy_from_slice(&t2.to_be_bytes());
            b[24..32].copy_from_slice(&now().to_be_bytes());
            s.send_to(&b[..n], from)?;
        }
    }
}

fn main() -> io::Result<()> {
    let a: Vec<String> = env::args().collect();
    match a.iter().map(String::as_str).collect::<Vec<_>>()[1..] {
        ["serve", port] => serve(port),
        ["probe", host, port, n] => probe(&format!("{host}:{port}"), n.parse().unwrap_or(200)),
        _ => Err(io::Error::other("usage: latency serve PORT | latency probe HOST PORT COUNT")),
    }
}
