//! segmenter: records a live source in files of a fixed duration, each one starting with a key
//! frame, and restarts the pipeline when it fails.
//!   segmenter OUTPUT_DIR SEGMENT_SECONDS NUMBER_OF_SEGMENTS
use anyhow::{anyhow, bail, Context, Result};
use gst::prelude::*;
use std::{env, path::Path};

// BOOK:build
fn build(dir: &Path, seconds: u64, frames: i32) -> Result<gst::Pipeline> {
    let src = gst::ElementFactory::make("videotestsrc")
        .property("is-live", false)
        .property("num-buffers", frames)
        .property_from_str("pattern", "ball")
        .build()?;
    let caps = gst::Caps::builder("video/x-raw")
        .field("format", "I420")
        .field("width", 640i32)
        .field("height", 360i32)
        .field("framerate", gst::Fraction::new(30, 1))
        .build();
    let filter = gst::ElementFactory::make("capsfilter").property("caps", &caps).build()?;
    let enc = gst::ElementFactory::make("x264enc")
        .property_from_str("tune", "zerolatency")
        .property("bitrate", 800u32)
        .build()
        .context("x264enc is in gst-plugins-ugly")?;
    let parse = gst::ElementFactory::make("h264parse").build()?;
    let sink = gst::ElementFactory::make("splitmuxsink")
        .property("max-size-time", seconds * gst::ClockTime::SECOND.nseconds())
        .property("send-keyframe-requests", true) // the encoder cuts exactly at the limit
        .property("muxer-factory", "matroskamux")
        .build()?;
    // The closure gives the name of each file.
    let dir = dir.to_owned();
    sink.connect("format-location", false, move |args| {
        let n = args[1].get::<u32>().expect("fragment number");
        let path = dir.join(format!("segment-{n:04}.mkv"));
        Some(path.to_string_lossy().to_value())
    });

    let pipeline = gst::Pipeline::with_name("segmenter");
    pipeline.add_many([&src, &filter, &enc, &parse, &sink])?;
    gst::Element::link_many([&src, &filter, &enc, &parse, &sink])?;
    Ok(pipeline)
}
// BOOK:end

// BOOK:run
fn run(pipeline: &gst::Pipeline) -> Result<()> {
    let bus = pipeline.bus().expect("a pipeline has a bus");
    pipeline.set_state(gst::State::Playing)?;
    let result = loop {
        let Some(msg) = bus.timed_pop(gst::ClockTime::from_seconds(20)) else {
            break Err(anyhow!("no message during 20 s"));
        };
        match msg.view() {
            gst::MessageView::Eos(_) => break Ok(()),
            gst::MessageView::Error(e) => {
                let src = e.src().map(|s| s.path_string()).unwrap_or_default();
                break Err(anyhow!("{src}: {} ({:?})", e.error(), e.debug()));
            }
            gst::MessageView::Element(e) => {
                // splitmuxsink announces each finished file
                let closed = "splitmuxsink-fragment-closed";
                if let Some(s) = e.structure().filter(|s| s.name() == closed) {
                    println!("closed {} at {}", s.get::<String>("location")?,
                             s.get::<gst::ClockTime>("running-time")?);
                }
            }
            _ => (),
        }
    };
    pipeline.set_state(gst::State::Null)?;
    result
}
// BOOK:end

fn main() -> Result<()> {
    let args: Vec<String> = env::args().collect();
    let [_, dir, seconds, count] = args.as_slice() else {
        bail!("usage: segmenter DIR SECONDS COUNT");
    };
    let (seconds, count): (u64, u64) = (seconds.parse()?, count.parse()?);
    gst::init()?;
    for attempt in 1..=3 {
        let pipeline = build(Path::new(dir), seconds, (seconds * count * 30) as i32)?;
        match run(&pipeline) {
            Ok(()) => return Ok(()),
            Err(e) => eprintln!("attempt {attempt}: {e:#}"),
        }
    }
    bail!("the source failed 3 times")
}
