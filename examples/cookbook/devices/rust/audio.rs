//! audio.rs: the PCM devices of ALSA. The few functions are declared by hand: no crate.
//! rustc -O --edition 2021 -o audio audio.rs -l asound
use std::ffi::{c_char, c_int, c_uint, c_void, CStr, CString};
use std::ptr::null_mut;

type P = *mut c_void;
// BOOK:audio
extern "C" {
    // BOOK:end
    fn snd_card_next(card: *mut c_int) -> c_int;
    fn snd_card_get_name(card: c_int, name: *mut *mut c_char) -> c_int;
    fn snd_ctl_open(ctl: *mut P, name: *const c_char, mode: c_int) -> c_int;
    fn snd_ctl_pcm_next_device(ctl: P, device: *mut c_int) -> c_int;
    fn snd_ctl_close(ctl: P) -> c_int;
    // BOOK:audio
    fn snd_pcm_open(pcm: *mut P, name: *const c_char, stream: c_int, mode: c_int) -> c_int;
    fn snd_pcm_close(pcm: P) -> c_int;
    fn snd_pcm_hw_params_malloc(params: *mut P) -> c_int;
    fn snd_pcm_hw_params_free(params: P);
    fn snd_pcm_hw_params_any(pcm: P, params: P) -> c_int;
    // BOOK:end
    fn snd_pcm_hw_params_get_channels_min(params: P, v: *mut c_uint) -> c_int;
    fn snd_pcm_hw_params_get_channels_max(params: P, v: *mut c_uint) -> c_int;
    fn snd_pcm_hw_params_get_rate_min(params: P, v: *mut c_uint, dir: *mut c_int) -> c_int;
    fn snd_pcm_hw_params_get_rate_max(params: P, v: *mut c_uint, dir: *mut c_int) -> c_int;
    fn snd_pcm_hw_params_test_format(pcm: P, params: P, format: c_int) -> c_int;
    // BOOK:audio
    fn snd_pcm_format_name(format: c_int) -> *const c_char;
    fn free(p: P);
}

/// The guard closes the device when it goes out of scope, like a file of the standard library.
struct Pcm(P);
impl Drop for Pcm {
    fn drop(&mut self) {
        unsafe { snd_pcm_close(self.0) };
    }
}
// BOOK:end

const NONBLOCK: c_int = 1;
const LAST_FORMAT: c_int = 52;

fn describe(card: &str, name: &str, stream: c_int) -> Option<String> {
    let cname = CString::new(name).ok()?;
    let (mut h, mut p, mut sub) = (null_mut(), null_mut(), 0);
    let (mut c, mut r) = ([0; 2], [0; 2]);
    // SAFETY: all pointers are valid for the duration of the calls; h and p are checked.
    unsafe {
        if snd_pcm_open(&mut h, cname.as_ptr(), stream, NONBLOCK) < 0 {
            return None;
        }
        let pcm = Pcm(h);
        snd_pcm_hw_params_malloc(&mut p);
        snd_pcm_hw_params_any(pcm.0, p);
        snd_pcm_hw_params_get_channels_min(p, &mut c[0]);
        snd_pcm_hw_params_get_channels_max(p, &mut c[1]);
        snd_pcm_hw_params_get_rate_min(p, &mut r[0], &mut sub);
        snd_pcm_hw_params_get_rate_max(p, &mut r[1], &mut sub);
        let formats: Vec<_> = (0..=LAST_FORMAT)
            .filter(|&f| snd_pcm_hw_params_test_format(pcm.0, p, f) == 0)
            .map(|f| CStr::from_ptr(snd_pcm_format_name(f)).to_string_lossy().into_owned())
            .collect();
        snd_pcm_hw_params_free(p);
        let dir = ["PLAYBACK", "CAPTURE"][stream as usize];
        Some(format!("{{\"pcm\":\"{name}\",\"card\":\"{card}\",\"direction\":\"{dir}\",\
            \"channels\":{c:?},\"rates\":{r:?},\"formats\":{formats:?}}}"))
    }
}

fn main() {
    let mut c = -1;
    // SAFETY: the library fills the integers and the strings; each object is closed once.
    unsafe {
        while snd_card_next(&mut c) == 0 && c >= 0 {
            let (mut name, mut ctl, mut d) = (null_mut(), null_mut(), -1);
            let id = CString::new(format!("hw:{c}")).unwrap();
            if snd_card_get_name(c, &mut name) < 0 || snd_ctl_open(&mut ctl, id.as_ptr(), 0) < 0 {
                continue;
            }
            let card = CStr::from_ptr(name).to_string_lossy().into_owned();
            free(name.cast());
            while snd_ctl_pcm_next_device(ctl, &mut d) == 0 && d >= 0 {
                for line in (0..2).filter_map(|s| describe(&card, &format!("hw:{c},{d}"), s)) {
                    println!("{line}");
                }
            }
            snd_ctl_close(ctl);
        }
    }
}
