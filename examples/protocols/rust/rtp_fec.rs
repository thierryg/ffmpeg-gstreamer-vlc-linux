// rtp_fec.rs: parity FEC and a jitter buffer over RTP, with the standard library only.
//   rtp_fec send HOST PORT K LOSS%      1 parity packet for K media packets
//   rtp_fec recv PORT K DELAY_MS        playout DELAY_MS after the first packet
// Media: 50 packets per second (20 ms of audio), 160 bytes. LOSS drops packets on purpose.
// Build: rustc -O --edition 2021 rtp_fec.rs
use std::collections::BTreeMap;
use std::net::UdpSocket;
use std::time::{Duration, Instant};

const MEDIA: u8 = 96;
const PARITY: u8 = 97;
const TICK: Duration = Duration::from_millis(20);
const COUNT: u32 = 500;

fn packet(pt: u8, seq: u16, ts: u32, body: &[u8]) -> Vec<u8> {
    let mut p = vec![0x80, pt];
    p.extend(seq.to_be_bytes());
    p.extend(ts.to_be_bytes());
    p.extend(0x1234_5678u32.to_be_bytes());
    p.extend(body);
    p
}

// BOOK:fec
/// XOR `body` into `acc`. The XOR of K packets and their parity is zero, therefore
/// the XOR of the parity with the K-1 packets received is the missing packet.
fn xor(acc: &mut Vec<u8>, body: &[u8]) {
    if acc.len() < body.len() {
        acc.resize(body.len(), 0);
    }
    acc.iter_mut().zip(body).for_each(|(a, b)| *a ^= b);
}

fn send(to: &str, k: u16, loss: f64) -> std::io::Result<()> {
    let s = UdpSocket::bind("0.0.0.0:0")?;
    s.connect(to)?;
    let (mut rng, mut parity, mut dropped) = (0x9E37_79B9u32, Vec::new(), 0);
    let mut out = |p: &[u8]| -> std::io::Result<()> {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;      // xorshift32
        if f64::from(rng) / f64::from(u32::MAX) * 100.0 < loss { dropped += 1; return Ok(()); }
        s.send(p).map(|_| ())
    };
    let start = Instant::now();
    for i in 0..COUNT {
        let seq = i as u16;
        let body: Vec<u8> = (0..160).map(|b| (b as u32 * 7 + i) as u8).collect();
        xor(&mut parity, &body);
        out(&packet(MEDIA, seq, i * 160, &body))?;
        if (seq + 1) % k == 0 {                                   // parity after each group
            out(&packet(PARITY, seq + 1 - k, i * 160, &parity))?; // seq = first of the group
            parity.clear();
        }
        std::thread::sleep((start + TICK * (i + 1)).saturating_duration_since(Instant::now()));
    }
    eprintln!("sender: {COUNT} media packets, overhead 1/{k}, {dropped} dropped on purpose");
    Ok(())
}
// BOOK:end

// BOOK:jitter
fn recv(port: u16, k: u16, delay: Duration) -> std::io::Result<()> {
    let s = UdpSocket::bind(("0.0.0.0", port))?;
    let mut buffer: BTreeMap<u16, Vec<u8>> = BTreeMap::new();     // sorted by sequence number
    let mut parity: BTreeMap<u16, Vec<u8>> = BTreeMap::new();
    let (mut played, mut concealed, mut repaired, mut late) = (0, 0, 0, 0);
    let mut buf = [0u8; 2048];
    let n = s.recv(&mut buf)?;                                    // first packet: sets the clock
    let first = u16::from_be_bytes([buf[2], buf[3]]);
    let start = Instant::now() + delay;
    buffer.insert(first, buf[12..n].to_vec());
    for (i, seq) in (first..COUNT as u16).enumerate() {
        let deadline = start + TICK * i as u32;                   // playout time of this packet
        loop {
            let left = deadline.saturating_duration_since(Instant::now());
            if left.is_zero() { break; }
            s.set_read_timeout(Some(left))?;
            let Ok(n) = s.recv(&mut buf) else { break };
            let q = u16::from_be_bytes([buf[2], buf[3]]);
            match buf[1] & 127 {
                PARITY => { parity.insert(q, buf[12..n].to_vec()); }
                _ if q < seq => late += 1,                        // arrived after its deadline
                _ => { buffer.insert(q, buf[12..n].to_vec()); }
            }
        }
        if !buffer.contains_key(&seq) {
            let base = seq / k * k;
            let have = (base..base + k).filter(|q| buffer.contains_key(q)).count();
            if let (Some(p), true) = (parity.get(&base), have + 1 == k as usize) {
                let mut body = p.clone();
                (base..base + k).filter_map(|q| buffer.get(&q)).for_each(|b| xor(&mut body, b));
                buffer.insert(seq, body);
                repaired += 1;
            }
        }
        match buffer.get(&seq) {
            Some(b) => {
                let good = b.iter().enumerate()
                    .all(|(j, v)| *v == (j as u32 * 7 + seq as u32) as u8);
                assert!(good, "corrupted packet {seq}");
                played += 1;
            }
            None => concealed += 1,                               // the codec hides the gap (PLC)
        }
        let old = (seq / k * k).saturating_sub(k);
        buffer = buffer.split_off(&old);
        parity = parity.split_off(&old);
    }
    println!("played {played}, repaired by FEC {repaired}, concealed {concealed}, late {late}");
    Ok(())
}
// BOOK:end

fn main() -> std::io::Result<()> {
    let a: Vec<String> = std::env::args().collect();
    let num = |i: usize| a[i].parse::<f64>().expect("a number");
    match a.get(1).map(String::as_str) {
        Some("send") if a.len() == 6 => send(&format!("{}:{}", a[2], a[3]), num(4) as u16, num(5)),
        Some("recv") if a.len() == 5 => {
            recv(num(2) as u16, num(3) as u16, Duration::from_millis(num(4) as u64))
        }
        _ => { eprintln!("usage: rtp_fec send HOST PORT K LOSS | recv PORT K DELAY_MS"); Ok(()) }
    }
}
