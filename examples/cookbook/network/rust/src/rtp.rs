//! RTP sender and receiver with the statistics of RFC 3550 (same contract as rtp.c).
//!     rtp send HOST PORT PACKETS | rtp recv PORT [CLOCK_RATE]
use std::{env, f64::consts::TAU, io, net::UdpSocket, thread, time::{Duration, Instant}};

// BOOK:stats
#[derive(Default)]
struct Statistics {
    first: u32,
    high: u32, // extended with the number of wraps
    received: u32,
    reordered: u32,
    jitter: f64,
    transit: f64,
}

impl Statistics {
    fn add(&mut self, seq: u16, ts: u32, at: f64) {
        self.received += 1;
        if self.received == 1 {
            (self.first, self.high) = (seq.into(), seq.into());
        } else {
            match seq.wrapping_sub(self.high as u16) as i16 {
                step if step > 0 => self.high += step as u32,
                _ => self.reordered += 1,
            }
            let mut d = (at - f64::from(ts) - self.transit).abs() % 4294967296.0;
            d = d.min(4294967296.0 - d);
            self.jitter += (d - self.jitter) / 16.0;
        }
        self.transit = at - f64::from(ts);
    }
}

fn parse(p: &[u8]) -> Option<(u16, u32)> {
    let h: &[u8; 12] = p.first_chunk()?; // None when the packet is too short
    (h[0] >> 6 == 2 && !(192..224).contains(&h[1])).then(|| {
        (u16::from_be_bytes([h[2], h[3]]), u32::from_be_bytes([h[4], h[5], h[6], h[7]]))
    })
}
// BOOK:end

fn receive(port: &str, rate: f64) -> io::Result<()> {
    let s = UdpSocket::bind(format!("0.0.0.0:{port}"))?;
    s.set_read_timeout(Some(Duration::from_secs(10)))?;
    let (start, mut st, mut b) = (Instant::now(), Statistics::default(), [0; 2048]);
    while let Ok(n) = s.recv(&mut b) {
        let at = start.elapsed().as_secs_f64() * rate;
        if let Some((seq, ts)) = parse(&b[..n]) {
            st.add(seq, ts, at);
            s.set_read_timeout(Some(Duration::from_secs(1)))?;
        }
    }
    if st.received == 0 {
        return Err(io::Error::other("no packet"));
    }
    let expected = st.high - st.first + 1;
    let lost = i64::from(expected) - i64::from(st.received);
    println!("received {}, lost {lost} ({:.2} %), reordered {}, jitter {:.2} ms", st.received,
             100.0 * lost as f64 / f64::from(expected), st.reordered, st.jitter / rate * 1000.0);
    Ok(())
}

fn send(host: &str, port: &str, packets: u32) -> io::Result<()> {
    const SAMPLES: u32 = 480;
    let s = UdpSocket::bind("0.0.0.0:0")?;
    s.connect(format!("{host}:{port}"))?;
    let start = Instant::now();
    for i in 0..packets {
        let mut p = vec![0x80, 96];
        p.extend((65500u16.wrapping_add(i as u16)).to_be_bytes());
        p.extend((i * SAMPLES).to_be_bytes());
        p.extend(0xC0DEu32.to_be_bytes());
        for k in 0..SAMPLES {
            let v = 8000.0 * (TAU * 1000.0 * f64::from(i * SAMPLES + k) / 48000.0).sin();
            p.extend((v as i16).to_be_bytes());
        }
        let due = start + Duration::from_millis(10) * i;
        thread::sleep(due.saturating_duration_since(Instant::now()));
        let _ = s.send(&p); // "connection refused" only says that nobody listens now
    }
    Ok(())
}

fn main() -> io::Result<()> {
    let a: Vec<String> = env::args().collect();
    match a.iter().map(String::as_str).collect::<Vec<_>>()[1..] {
        ["send", host, port, n] => send(host, port, n.parse().unwrap_or(500)),
        ["recv", port] => receive(port, 48000.0),
        ["recv", port, rate] => receive(port, rate.parse().unwrap_or(48000.0)),
        _ => Err(io::Error::other("usage: rtp send HOST PORT PACKETS | rtp recv PORT [RATE]")),
    }
}
