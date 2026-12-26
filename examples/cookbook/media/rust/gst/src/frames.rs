//! frames URI OUT.mkv: appsink -> negative of the luma plane -> appsrc. OUT "-": no encoder.
use anyhow::{anyhow, bail, Context, Result};
use gst::prelude::*;
use std::{env, time::Instant};

// BOOK:loop
fn process(bus: &gst::Bus, input: &gst_app::AppSink, output: &gst_app::AppSrc) -> Result<u32> {
    let mut n = 0;
    loop {
        let Some(mut sample) = input.try_pull_sample(gst::ClockTime::from_mseconds(100)) else {
            if input.is_eos() { break }
            if let Some(m) = bus.pop_filtered(&[gst::MessageType::Error]) {   // no EOS follows
                if let gst::MessageView::Error(e) = m.view() { bail!("{}", e.error()) }
            }
            continue
        };
        let caps = sample.caps().context("no caps")?.to_owned();
        let s = caps.structure(0).context("empty caps")?;
        let size = (s.get::<i32>("width")? * s.get::<i32>("height")?) as usize;
        output.set_caps(Some(&caps));
        let mut buffer = sample.buffer_owned().context("no buffer")?;
        sample.make_mut().set_buffer(None);                 // now we are the only owner
        {
            let b = buffer.make_mut();                      // copies only if it is shared
            let mut map = b.map_writable()?;                // a compile error without make_mut()
            map[..size].iter_mut().for_each(|v| *v = 255 - *v);
        }                                                   // the end of the scope unmaps
        output.push_buffer(buffer)?;
        n += 1;
    }
    output.end_of_stream()?;
    Ok(n)
}
// BOOK:end

fn wait(p: &gst::Pipeline) -> Result<()> {
    let wanted = [gst::MessageType::Eos, gst::MessageType::Error];
    let msg = p.bus().unwrap().timed_pop_filtered(gst::ClockTime::from_seconds(10), &wanted);
    match msg.context("timeout")?.view() {
        gst::MessageView::Error(e) => bail!("{}", e.error()),
        _ => Ok(()),
    }
}

fn pipeline(text: &str) -> Result<gst::Pipeline> {
    gst::parse::launch(text)?.downcast().map_err(|_| anyhow!("not a pipeline"))
}

fn run(input: &str, output: &str) -> Result<()> {
    let save = output != "-";
    let a = pipeline("uridecodebin3 name=file ! videoconvert ! video/x-raw,format=I420 \
                      ! appsink name=in sync=false max-buffers=4")?;
    let b = pipeline(&format!("appsrc name=out format=time block=true max-buffers=4 ! {}",
        if !save { "fakesink" }
        else { "x264enc speed-preset=ultrafast ! h264parse ! matroskamux ! filesink name=file" }))?;
    a.by_name("file").unwrap().set_property("uri", input);
    if save { b.by_name("file").unwrap().set_property("location", output) }
    let sink = a.by_name("in").unwrap().downcast::<gst_app::AppSink>().unwrap();
    let src = b.by_name("out").unwrap().downcast::<gst_app::AppSrc>().unwrap();
    let _ = (a.set_state(gst::State::Playing), b.set_state(gst::State::Playing));  // see the bus
    let t = Instant::now();
    let result = process(&a.bus().unwrap(), &sink, &src).and_then(|n| {
        wait(&a)?;
        wait(&b)?;
        Ok(n)
    });
    let seconds = t.elapsed().as_secs_f64();
    a.set_state(gst::State::Null)?;
    b.set_state(gst::State::Null)?;
    let n = result?;
    println!("{n} frames, {:.0} frames/s", f64::from(n) / seconds);
    Ok(())
}

fn main() -> Result<()> {
    let a: Vec<String> = env::args().collect();
    let [_, input, output] = a.as_slice() else { bail!("usage: frames URI OUT.mkv") };
    gst::init()?;
    run(input, output)
}
