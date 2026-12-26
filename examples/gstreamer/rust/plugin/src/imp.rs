use gst::{glib, prelude::*, subclass::prelude::*};
use gst_base::subclass::prelude::*;
use gst_video::{prelude::*, subclass::prelude::*};
use std::sync::{LazyLock, Mutex};

static CAT: LazyLock<gst::DebugCategory> = LazyLock::new(|| {
    gst::DebugCategory::new("timebar", gst::DebugColorFlags::empty(), Some("Time bar"))
});

// BOOK:state
#[derive(Debug, Clone, Copy)]
struct Settings {
    period: gst::ClockTime,
}

impl Default for Settings {
    fn default() -> Self {
        Settings { period: gst::ClockTime::from_seconds(10) }
    }
}

#[derive(Default)]
pub struct TimeBar {
    settings: Mutex<Settings>, // the compiler refuses an access without the lock
}

#[glib::object_subclass]
impl ObjectSubclass for TimeBar {
    const NAME: &'static str = "GstTimeBar";
    type Type = super::TimeBar;
    type ParentType = gst_video::VideoFilter;
}
// BOOK:end

// BOOK:props
impl ObjectImpl for TimeBar {
    fn properties() -> &'static [glib::ParamSpec] {
        static PROPS: LazyLock<Vec<glib::ParamSpec>> = LazyLock::new(|| {
            vec![glib::ParamSpecUInt64::builder("period")
                .nick("Period")
                .blurb("Running time of a full bar, in nanoseconds")
                .minimum(1)
                .default_value(Settings::default().period.nseconds())
                .mutable_playing()
                .build()]
        });
        PROPS.as_ref()
    }

    fn set_property(&self, _id: usize, value: &glib::Value, pspec: &glib::ParamSpec) {
        match pspec.name() {
            "period" => {
                let v = gst::ClockTime::from_nseconds(value.get().expect("type checked"));
                gst::info!(CAT, imp = self, "period is now {v}");
                self.settings.lock().unwrap().period = v;
            }
            _ => unimplemented!(),
        }
    }

    fn property(&self, _id: usize, pspec: &glib::ParamSpec) -> glib::Value {
        match pspec.name() {
            "period" => self.settings.lock().unwrap().period.nseconds().to_value(),
            _ => unimplemented!(),
        }
    }
}
// BOOK:end

impl GstObjectImpl for TimeBar {}

// BOOK:element
impl ElementImpl for TimeBar {
    fn metadata() -> Option<&'static gst::subclass::ElementMetadata> {
        static META: LazyLock<gst::subclass::ElementMetadata> = LazyLock::new(|| {
            gst::subclass::ElementMetadata::new(
                "Time bar",
                "Filter/Effect/Video",
                "Draws a bar whose length follows the running time",
                "Linux Multimedia Encyclopedia",
            )
        });
        Some(&*META)
    }

    fn pad_templates() -> &'static [gst::PadTemplate] {
        static PADS: LazyLock<Vec<gst::PadTemplate>> = LazyLock::new(|| {
            let caps = gst_video::VideoCapsBuilder::new()
                .format_list([gst_video::VideoFormat::I420, gst_video::VideoFormat::Nv12])
                .build();
            [("sink", gst::PadDirection::Sink), ("src", gst::PadDirection::Src)]
                .map(|(n, d)| {
                    gst::PadTemplate::new(n, d, gst::PadPresence::Always, &caps).unwrap()
                })
                .into()
        });
        PADS.as_ref()
    }
}

impl BaseTransformImpl for TimeBar {
    const MODE: gst_base::subclass::BaseTransformMode =
        gst_base::subclass::BaseTransformMode::AlwaysInPlace;
    const PASSTHROUGH_ON_SAME_CAPS: bool = false;
    const TRANSFORM_IP_ON_PASSTHROUGH: bool = false;
}

impl VideoFilterImpl for TimeBar {
    fn transform_frame_ip(
        &self,
        frame: &mut gst_video::VideoFrameRef<&mut gst::BufferRef>,
    ) -> Result<gst::FlowSuccess, gst::FlowError> {
        let period = self.settings.lock().unwrap().period;
        let segment = self.obj().segment();
        let time = segment
            .downcast_ref::<gst::ClockTime>()
            .and_then(|s| s.to_running_time(frame.buffer().pts()))
            .unwrap_or(gst::ClockTime::ZERO);
        let (width, height) = (frame.width() as usize, frame.height() as usize);
        let ratio = (time.nseconds() % period.nseconds()) as f64 / period.nseconds() as f64;
        let filled = (width as f64 * ratio) as usize;
        let stride = frame.plane_stride()[0] as usize;
        let bar = (height / 20).max(1);
        let luma = frame.plane_data_mut(0).map_err(|_| gst::FlowError::Error)?;
        for row in luma.chunks_mut(stride).take(height).skip(height - bar) {
            row[..filled].fill(235);
            row[filled..width].fill(40);
        }
        Ok(gst::FlowSuccess::Ok)
    }
}
// BOOK:end
