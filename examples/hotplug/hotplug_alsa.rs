// hotplug_alsa.rs: ALSA control events. They report what udev does not see: a jack that is
// plugged, a volume or a switch changed by another program. The end of the card is an error.
// Build: rustc -O --edition 2021 -o hotplug_alsa hotplug_alsa.rs -l asound
// Usage: ./hotplug_alsa hw:0 [SECONDS]
use std::ffi::{c_char, c_int, c_uint, c_void, CStr, CString};
use std::time::{Duration, Instant};

// BOOK:ffi
#[link(name = "asound")]
extern "C" {
    fn snd_ctl_open(ctl: *mut *mut c_void, name: *const c_char, mode: c_int) -> c_int;
    fn snd_ctl_close(ctl: *mut c_void) -> c_int;
    fn snd_ctl_subscribe_events(ctl: *mut c_void, subscribe: c_int) -> c_int;
    fn snd_ctl_wait(ctl: *mut c_void, timeout_ms: c_int) -> c_int;
    fn snd_ctl_read(ctl: *mut c_void, event: *mut c_void) -> c_int;
    fn snd_ctl_event_malloc(event: *mut *mut c_void) -> c_int;
    fn snd_ctl_event_free(event: *mut c_void);
    fn snd_ctl_event_elem_get_mask(event: *const c_void) -> c_uint;
    fn snd_ctl_event_elem_get_name(event: *const c_void) -> *const c_char;
    fn snd_ctl_event_elem_get_numid(event: *const c_void) -> c_uint;
    fn snd_strerror(err: c_int) -> *const c_char;
}
const MASK_REMOVE: c_uint = !0;
const MASK_VALUE: c_uint = 1;
const MASK_ADD: c_uint = 4;

fn check(rc: c_int) -> Result<c_int, String> {
    if rc < 0 {
        // SAFETY: snd_strerror returns a static string
        Err(unsafe { CStr::from_ptr(snd_strerror(rc)) }.to_string_lossy().into_owned())
    } else {
        Ok(rc)
    }
}
// BOOK:end

// BOOK:events
struct Control(*mut c_void, *mut c_void); // handle, reusable event

#[derive(Debug)]
struct Change { numid: u32, name: String, what: &'static str }

impl Control {
    fn open(card: &str) -> Result<Self, String> {
        let name = CString::new(card).map_err(|e| e.to_string())?;
        let mut c = Control(std::ptr::null_mut(), std::ptr::null_mut());
        // SAFETY: both functions initialize the pointer that they receive
        unsafe {
            check(snd_ctl_open(&mut c.0, name.as_ptr(), 0))?;
            check(snd_ctl_event_malloc(&mut c.1))?;
            check(snd_ctl_subscribe_events(c.0, 1))?;
        }
        Ok(c)
    }
    fn next(&mut self, timeout: Duration) -> Result<Option<Change>, String> {
        // SAFETY: the handle and the event live as long as self
        unsafe {
            if check(snd_ctl_wait(self.0, timeout.as_millis() as c_int))? == 0 {
                return Ok(None);
            }
            check(snd_ctl_read(self.0, self.1))?;
            let mask = snd_ctl_event_elem_get_mask(self.1);
            let what = match mask {
                MASK_REMOVE => "removed",
                m if m & MASK_ADD != 0 => "added",
                m if m & MASK_VALUE != 0 => "value",
                _ => "info",
            };
            let name = CStr::from_ptr(snd_ctl_event_elem_get_name(self.1));
            Ok(Some(Change { numid: snd_ctl_event_elem_get_numid(self.1),
                             name: name.to_string_lossy().into_owned(), what }))
        }
    }
}
impl Drop for Control {
    fn drop(&mut self) {
        // SAFETY: each pointer is freed once
        unsafe {
            if !self.1.is_null() { snd_ctl_event_free(self.1); }
            if !self.0.is_null() { snd_ctl_close(self.0); }
        }
    }
}

fn main() {
    let mut args = std::env::args().skip(1);
    let card = args.next().unwrap_or_else(|| "hw:0".into());
    let secs: u64 = args.next().and_then(|s| s.parse().ok()).unwrap_or(u64::MAX / 4);
    let end = Instant::now() + Duration::from_secs(secs.min(1 << 32));
    let mut ctl = match Control::open(&card) {
        Ok(c) => c,
        Err(e) => { eprintln!("{card}: {e}"); std::process::exit(1) }
    };
    println!("ready");
    while Instant::now() < end {
        match ctl.next(Duration::from_millis(200)) {
            Ok(None) => {}
            Ok(Some(c)) if c.name.ends_with("Jack") =>
                println!("jack    {} {:?}", c.numid, c.name),
            Ok(Some(c)) => println!("{:<7} {} {:?}", c.what, c.numid, c.name),
            Err(e) => { println!("card lost: {e}"); break } // the driver was unbound
        }
    }
}
// BOOK:end
