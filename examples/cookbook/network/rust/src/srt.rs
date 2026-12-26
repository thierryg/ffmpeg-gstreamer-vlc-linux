//! MPEG-TS over SRT with srt-tokio, an implementation in pure Rust (same contract as srt.c).
//!     srt listen PORT LATENCY_MS > out.ts | srt call HOST PORT LATENCY_MS < in.ts
use std::{env, io::Error, time::{Duration, Instant}};

use bytes::Bytes;
use futures::{SinkExt, TryStreamExt};
use srt_tokio::SrtSocket;
use tokio::io::{stdin, stdout, AsyncReadExt, AsyncWriteExt};

// BOOK:srt
async fn call(addr: String, latency: Duration) -> Result<(), Error> {
    let mut b = SrtSocket::builder().latency(latency);
    if let Ok(pass) = env::var("SRT_PASS") {
        b = b.encryption(16, pass); // AES-128
    }
    let mut socket = b.call(addr.as_str(), None).await?;
    let (mut input, mut chunk) = (stdin(), vec![0; 1316]);
    loop {
        let mut n = 0;
        while n < chunk.len() {
            match input.read(&mut chunk[n..]).await? {
                0 => break,
                k => n += k,
            }
        }
        if n == 0 {
            break;
        }
        // Each message carries the time when it was produced: SRT reproduces the same rhythm.
        socket.send((Instant::now(), Bytes::copy_from_slice(&chunk[..n]))).await?;
    }
    tokio::time::sleep(latency + Duration::from_millis(200)).await; // the last retransmissions
    socket.close().await
}

// BOOK:end

async fn listen(port: u16, latency: Duration) -> Result<(), Error> {
    let mut b = SrtSocket::builder().latency(latency);
    if let Ok(pass) = env::var("SRT_PASS") {
        b = b.encryption(16, pass);
    }
    let mut socket = b.listen_on(port).await?;
    let mut out = stdout();
    while let Some((_sent, data)) = socket.try_next().await? {
        out.write_all(&data).await?;
    }
    out.flush().await
}

#[tokio::main]
async fn main() -> Result<(), Error> {
    let a: Vec<String> = env::args().collect();
    let ms = |s: &str| Duration::from_millis(s.parse().unwrap_or(120));
    match a.iter().map(String::as_str).collect::<Vec<_>>()[1..] {
        ["call", host, port, latency] => call(format!("{host}:{port}"), ms(latency)).await,
        ["listen", port, latency] => listen(port.parse().unwrap_or(9000), ms(latency)).await,
        _ => Err(Error::other("usage: srt listen PORT LATENCY | srt call HOST PORT LATENCY")),
    }
}
