//! timebar: a video filter in Rust. It draws a bar at the bottom of the picture; the bar is full
//! after "period". No unsafe code, and a panic becomes an error message on the bus.
use gst::glib;

mod imp;

glib::wrapper! {
    pub struct TimeBar(ObjectSubclass<imp::TimeBar>)
        @extends gst_video::VideoFilter, gst_base::BaseTransform, gst::Element, gst::Object;
}

fn plugin_init(plugin: &gst::Plugin) -> Result<(), glib::BoolError> {
    gst::Element::register(
        Some(plugin),
        "timebar",
        gst::Rank::NONE,
        <TimeBar as glib::types::StaticType>::static_type(),
    )
}

gst::plugin_define!(
    timebar,
    env!("CARGO_PKG_DESCRIPTION"),
    plugin_init,
    env!("CARGO_PKG_VERSION"),
    "MIT/X11",
    env!("CARGO_PKG_NAME"),
    env!("CARGO_PKG_NAME"),
    env!("CARGO_PKG_REPOSITORY"),
    env!("BUILD_REL_DATE")
);
