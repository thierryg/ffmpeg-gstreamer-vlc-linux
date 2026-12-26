//! probe FILE: duration, bit rate, and one line for each stream.
use ffmpeg_next as ff;

// BOOK:probe
fn probe(url: &str) -> Result<(), ff::Error> {
    let f = ff::format::input(url)?;            // opens and reads the stream information
    println!("{}, {:.2} s, {} kbit/s", f.format().name(),
             f.duration() as f64 / f64::from(ff::ffi::AV_TIME_BASE), f.bit_rate() / 1000);
    for s in f.streams() {
        let p = s.parameters();
        print!("#{} {}", s.index(), p.id().name());
        let ctx = ff::codec::context::Context::from_parameters(p.clone())?;
        match p.medium() {
            ff::media::Type::Video => {
                let v = ctx.decoder().video()?;
                let pix = v.format().descriptor().map_or("?", |d| d.name());
                print!(" {}x{} {pix} {:.2} fps", v.width(), v.height(),
                       f64::from(s.avg_frame_rate()));
            }
            ff::media::Type::Audio => {
                let a = ctx.decoder().audio()?;
                print!(" {} Hz {} channels", a.rate(), a.channels());
            }
            _ => (),
        }
        println!();
    }
    Ok(())
}
// BOOK:end

fn main() {
    let Some(url) = std::env::args().nth(1) else {
        eprintln!("usage: probe FILE");
        std::process::exit(2)
    };
    ff::init().expect("FFmpeg");
    ff::log::set_level(ff::log::Level::Fatal);
    if let Err(e) = probe(&url) {
        eprintln!("{url}: {e}");
        std::process::exit(1)
    }
}
