//! record URI OUT.flac [LIMIT]: decodes at real speed and records. Ctrl-C or LIMIT stops cleanly.
use anyhow::{anyhow, bail, Result};
use gst::prelude::*;
use std::{env, thread, time::Duration};

// BOOK:bus
fn run(pipeline: &gst::Pipeline, limit: Option<f64>) -> Result<()> {
    // An application message brings the request of any thread into the loop of the bus.
    let bus = pipeline.bus().expect("a pipeline has a bus");
    let post = |bus: gst::Bus| {
        let _ = bus.post(gst::message::Application::new(gst::Structure::new_empty("stop")));
    };
    let b = bus.clone();
    ctrlc::set_handler(move || post(b.clone()))?;
    if let Some(s) = limit {
        let b = bus.clone();
        thread::spawn(move || { thread::sleep(Duration::from_secs_f64(s)); post(b) });
    }
    let _ = pipeline.set_state(gst::State::Playing);           // on failure, the bus says why
    for msg in bus.iter_timed(gst::ClockTime::NONE) {          // no polling
        match msg.view() {
            gst::MessageView::Application(_) => {
                println!("stop: end of stream sent");
                pipeline.send_event(gst::event::Eos::new());
            }
            gst::MessageView::Tag(t) => {
                if let Some(title) = t.tags().get::<gst::tags::Title>() {
                    println!("title: {}", title.get());        // the type of the tag is known
                }
            }
            gst::MessageView::Eos(_) => return Ok(()),
            gst::MessageView::Error(e) => {
                let name = e.src().map(|s| s.name()).unwrap_or_default();
                return Err(anyhow!("{name}: {}\n  {}", e.error(), e.debug().unwrap_or_default()));
            }
            _ => (),
        }
    }
    Ok(())
}
// BOOK:end

fn main() -> Result<()> {
    let a: Vec<String> = env::args().collect();
    if a.len() < 3 { bail!("usage: record URI OUT.flac [LIMIT]") }
    gst::init()?;
    let p = gst::parse::launch("uridecodebin3 name=in ! audioconvert ! clocksync \
                              ! flacenc ! filesink name=out")?
        .downcast::<gst::Pipeline>().map_err(|_| anyhow!("not a pipeline"))?;
    p.by_name("in").unwrap().set_property("uri", &a[1]);
    p.by_name("out").unwrap().set_property("location", &a[2]);
    let result = run(&p, a.get(3).map(|s| s.parse()).transpose()?);
    p.set_state(gst::State::Null)?;
    result
}
