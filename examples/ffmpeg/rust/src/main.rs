//! Find the cuts of a video with ffmpeg-next. Usage: scenecut FILE [THRESHOLD]
use ffmpeg_next as ff;
use ff::{codec, format, frame, media, software::scaling};

const W: u32 = 160;
const H: u32 = 90;

// BOOK:main
struct Detector {
    scaler: scaling::Context,
    before: Vec<u8>,
    limit: f64,
    time_base: f64,
    frames: u32,
    cuts: u32,
}

impl Detector {
    /// Take every frame that the decoder has ready.
    fn drain(&mut self, dec: &mut codec::decoder::Video) -> Result<(), ff::Error> {
        let (mut frame, mut gray) = (frame::Video::empty(), frame::Video::empty());
        while dec.receive_frame(&mut frame).is_ok() {
            self.scaler.run(&frame, &mut gray)?;
            let stride = gray.stride(0);
            let now: Vec<u8> = gray.data(0).chunks(stride).take(H as usize)
                .flat_map(|row| &row[..W as usize]).copied().collect();
            if !self.before.is_empty() {
                let sum: u64 =
                    now.iter().zip(&self.before).map(|(a, b)| a.abs_diff(*b) as u64).sum();
                let diff = sum as f64 / now.len() as f64;
                if diff > self.limit {
                    let t = frame.timestamp().unwrap_or(0) as f64 * self.time_base;
                    println!("cut at {t:.3} s (difference {diff:.1})");
                    self.cuts += 1;
                }
            }
            self.before = now;
            self.frames += 1;
        }
        Ok(())
    }
}

fn run(url: &str, limit: f64) -> Result<(), ff::Error> {
    ff::init()?;
    let mut input = format::input(url)?;
    let stream = input.streams().best(media::Type::Video).ok_or(ff::Error::StreamNotFound)?;
    let (index, tb) = (stream.index(), f64::from(stream.time_base()));
    let mut dec =
        codec::context::Context::from_parameters(stream.parameters())?.decoder().video()?;
    let scaler = scaling::Context::get(dec.format(), dec.width(), dec.height(),
        format::Pixel::GRAY8, W, H, scaling::Flags::AREA)?;
    let mut d = Detector { scaler, before: vec![], limit, time_base: tb, frames: 0, cuts: 0 };
    for (stream, packet) in input.packets() {
        if stream.index() == index {
            dec.send_packet(&packet)?;
            d.drain(&mut dec)?;
        }
    }
    dec.send_eof()?;
    d.drain(&mut dec)?;
    println!("{} frames, {} cuts", d.frames, d.cuts);
    Ok(())      // every context is freed by Drop, in reverse order
}
// BOOK:end

fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() < 2 {
        eprintln!("usage: {} FILE [THRESHOLD]", args[0]);
        std::process::exit(2);
    }
    let limit = args.get(2).and_then(|s| s.parse().ok()).unwrap_or(25.0);
    if let Err(e) = run(&args[1], limit) {
        eprintln!("{}: {e}", args[1]);
        std::process::exit(1);
    }
}
