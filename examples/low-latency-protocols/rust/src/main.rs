//! ST 2022-7 in software: the same RTP packets on two networks, one perfect stream after them.
//!
//!     seamless split IN_PORT DEST_A DEST_B          duplicates each datagram
//!     seamless merge PORT_A PORT_B OUT WINDOW_MS     removes duplicates, restores the order
use std::collections::BTreeMap;
use std::net::UdpSocket;
use std::time::{Duration, Instant};
use std::{env, io, sync::mpsc, thread};

type Packet = (usize, Vec<u8>);

fn split(port: &str, a: &str, b: &str) -> io::Result<()> {
    let s = UdpSocket::bind(format!("0.0.0.0:{port}"))?;
    let mut p = [0; 2048];
    loop {
        let n = s.recv(&mut p)?;
        // Different routes on purpose. An error on one path must not stop the other one.
        let _ = s.send_to(&p[..n], a);
        let _ = s.send_to(&p[..n], b);
    }
}

// BOOK:merge
/// 16-bit sequence numbers become 64-bit numbers: the nearest value to the last one.
fn extend(seq: u16, last: i64) -> i64 {
    last + i64::from(seq.wrapping_sub(last as u16) as i16)
}

fn merge(rx: mpsc::Receiver<Packet>, out: &UdpSocket, window: Duration) -> io::Result<()> {
    let mut waiting: BTreeMap<i64, (Instant, Vec<u8>)> = BTreeMap::new();
    let (mut next, mut last) = (None::<i64>, 0i64);
    let (mut seen, mut used, mut lost) = ([0u64; 2], [0u64; 2], 0u64);
    loop {
        match rx.recv_timeout(Duration::from_millis(1)) {
            Ok((path, p)) if p.len() >= 12 => {
                seen[path] += 1;
                let raw = u16::from_be_bytes([p[2], p[3]]);
                let start = next.is_none() && waiting.is_empty();
                last = if start { i64::from(raw) } else { extend(raw, last) };
                if next.is_none_or(|n| last >= n) && !waiting.contains_key(&last) {
                    used[path] += 1;
                    waiting.insert(last, (Instant::now(), p));
                }
            }
            Err(mpsc::RecvTimeoutError::Disconnected) => break,
            _ if waiting.is_empty() && next.is_some() && seen_end(&rx) => break,
            _ => {}
        }
        // A packet leaves WINDOW after its first arrival: the slower path has its chance.
        while let Some((&seq, (t, _))) = waiting.first_key_value() {
            if t.elapsed() < window {
                break;
            }
            lost += next.map_or(0, |n| (seq - n).max(0) as u64);
            next = Some(seq + 1);
            let (_, (_, p)) = waiting.pop_first().unwrap();
            let _ = out.send(&p);                    // no listener yet: not our problem
        }
    }
    println!("path A: {} received, {} used; path B: {} received, {} used; lost on both: {lost}",
             seen[0], used[0], seen[1], used[1]);
    Ok(())
}
// BOOK:end

/// The stream is finished when nothing arrives for one second.
fn seen_end(rx: &mpsc::Receiver<Packet>) -> bool {
    thread::sleep(Duration::from_millis(1000));
    rx.try_recv().is_err()
}

fn main() -> io::Result<()> {
    let a: Vec<String> = env::args().collect();
    match a.iter().map(String::as_str).collect::<Vec<_>>()[..] {
        [_, "split", port, pa, pb] => split(port, pa, pb),
        [_, "merge", pa, pb, out, ms] => {
            let (tx, rx) = mpsc::channel();
            for (i, port) in [pa, pb].into_iter().enumerate() {
                let s = UdpSocket::bind(format!("0.0.0.0:{port}"))?;
                let tx = tx.clone();
                thread::spawn(move || {
                    let mut p = [0; 2048];
                    while let Ok(n) = s.recv(&mut p) {
                        if tx.send((i, p[..n].to_vec())).is_err() {
                            break;
                        }
                    }
                });
            }
            let o = UdpSocket::bind("0.0.0.0:0")?;
            o.connect(out)?;
            merge(rx, &o, Duration::from_millis(ms.parse().unwrap_or(50)))
        }
        _ => {
            eprintln!("usage: see the source");
            std::process::exit(2)
        }
    }
}
