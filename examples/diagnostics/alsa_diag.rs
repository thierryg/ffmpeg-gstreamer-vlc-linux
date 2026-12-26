// alsa_diag.rs: play a tone on an ALSA device and report state, delay, XRUN and clock drift.
// Build: rustc -O --edition 2021 -o alsa_diag alsa_diag.rs -l asound
// Usage: ./alsa_diag DEVICE SECONDS [--stall MS]     --stall: sleep once, to provoke an XRUN
use std::ffi::{c_char, c_int, c_long, c_uint, c_ulong, c_void, CStr, CString};
use std::time::{Duration, Instant};

#[link(name = "asound")]
extern "C" {
    fn snd_pcm_open(p: *mut *mut c_void, name: *const c_char, stream: c_int,
                    mode: c_int) -> c_int;
    fn snd_pcm_set_params(p: *mut c_void, format: c_int, access: c_int, channels: c_uint,
                          rate: c_uint, soft_resample: c_int, latency_us: c_uint) -> c_int;
    fn snd_pcm_get_params(p: *mut c_void, buffer: *mut c_ulong, period: *mut c_ulong) -> c_int;
    fn snd_pcm_avail_delay(p: *mut c_void, avail: *mut c_long, delay: *mut c_long) -> c_int;
    fn snd_pcm_writei(p: *mut c_void, data: *const c_void, frames: c_ulong) -> c_long;
    fn snd_pcm_recover(p: *mut c_void, err: c_int, silent: c_int) -> c_int;
    fn snd_pcm_state(p: *mut c_void) -> c_int;
    fn snd_pcm_state_name(state: c_int) -> *const c_char;
    fn snd_pcm_close(p: *mut c_void) -> c_int;
    fn snd_strerror(err: c_int) -> *const c_char;
    fn snd_card_next(card: *mut c_int) -> c_int;
    fn snd_card_get_name(card: c_int, name: *mut *mut c_char) -> c_int;
}
extern "C" { fn free(p: *mut c_void); }

// BOOK:error
#[derive(Debug)]
struct AlsaError { step: &'static str, code: c_int }
impl std::fmt::Display for AlsaError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        // SAFETY: static string of alsa-lib
        let text = unsafe { CStr::from_ptr(snd_strerror(self.code)) }.to_string_lossy();
        write!(f, "{}: {} ({})", self.step, text, self.code)
    }
}
impl std::error::Error for AlsaError {}
fn check(step: &'static str, rc: c_int) -> Result<c_int, AlsaError> {
    if rc < 0 { Err(AlsaError { step, code: rc }) } else { Ok(rc) }
}
// BOOK:end

#[derive(Default)]
struct Stats { frames: u64, xruns: u32, delay_min: i64, delay_max: i64, delay_sum: i64,
               samples: u64, buffer: u64, period: u64, state: String, drift_ppm: f64 }

fn cards() -> Vec<String> {
    let (mut n, mut out) = (-1, vec![]);
    // SAFETY: alsa-lib allocates the name with malloc
    unsafe {
        while snd_card_next(&mut n) == 0 && n >= 0 {
            let mut p = std::ptr::null_mut();
            if snd_card_get_name(n, &mut p) == 0 {
                out.push(CStr::from_ptr(p).to_string_lossy().into_owned());
                free(p.cast());
            }
        }
    }
    out
}

// BOOK:play
fn play(device: &str, seconds: f64, stall: Option<Duration>) -> Result<Stats, AlsaError> {
    const RATE: f64 = 48000.0;
    let name = CString::new(device).unwrap();
    let mut pcm = std::ptr::null_mut();
    let mut st = Stats { delay_min: i64::MAX, ..Default::default() };
    // SAFETY: the handle is used by this thread only and closed at the end
    unsafe {
        check("open", snd_pcm_open(&mut pcm, name.as_ptr(), 0, 0))?;
        check("set_params", snd_pcm_set_params(pcm, 2 /* S16_LE */, 3 /* RW_INTERLEAVED */, 2,
                                               RATE as c_uint, 0, 50_000))?;
        let (mut buf, mut per) = (0, 0);
        snd_pcm_get_params(pcm, &mut buf, &mut per);
        (st.buffer, st.period) = (buf, per);
        let mut block = vec![0i16; per as usize * 2];
        let (start, mut phase, mut stall) = (Instant::now(), 0f64, stall);
        let mut drift: Vec<(f64, f64)> = vec![];     // (wall clock, frames really played)
        while start.elapsed().as_secs_f64() < seconds {
            for s in block.chunks_exact_mut(2) {
                let v = (phase.sin() * 3000.0) as i16;        // -20 dBFS
                s.fill(v);
                phase += 440.0 * std::f64::consts::TAU / RATE;
            }
            let n = snd_pcm_writei(pcm, block.as_ptr().cast(), per);
            if n < 0 {                                        // -EPIPE: XRUN; -ENODEV: unplugged
                if n as c_int == -32 { st.xruns += 1; drift.clear(); }
                check("write", snd_pcm_recover(pcm, n as c_int, 1))?;
                continue;
            }
            st.frames += n as u64;
            let (mut avail, mut delay) = (0, 0);
            if snd_pcm_avail_delay(pcm, &mut avail, &mut delay) == 0 {
                st.delay_min = st.delay_min.min(delay);
                st.delay_max = st.delay_max.max(delay);
                st.delay_sum += delay;
                st.samples += 1;
                drift.push((start.elapsed().as_secs_f64(), st.frames as f64 - delay as f64));
            }
            if start.elapsed().as_secs_f64() > seconds / 2.0 {
                if let Some(d) = stall.take() { std::thread::sleep(d); }
            }
        }
        if let (Some(a), Some(b)) = (drift.get(10), drift.last()) {
            st.drift_ppm = ((b.1 - a.1) / (b.0 - a.0) / RATE - 1.0) * 1e6;
        }
        let state = CStr::from_ptr(snd_pcm_state_name(snd_pcm_state(pcm)));
        st.state = state.to_string_lossy().into_owned();
        snd_pcm_close(pcm);
    }
    Ok(st)
}
// BOOK:end

fn main() {
    let a: Vec<String> = std::env::args().collect();
    if a.len() < 3 {
        eprintln!("usage: alsa_diag DEVICE SECONDS [--stall MS]");
        std::process::exit(2)
    }
    let stall = a.iter().position(|x| x == "--stall").and_then(|i| a.get(i + 1)?.parse().ok());
    println!("{{\n  \"cards\": {:?},\n  \"device\": {:?},", cards(), a[1]);
    match play(&a[1], a[2].parse().unwrap_or(2.0), stall.map(Duration::from_millis)) {
        Ok(s) => {
            let ms = |f: i64| f as f64 / 48.0;
            println!("  \"state\": {:?}, \"buffer_ms\": {:.1}, \"period_ms\": {:.1},", s.state,
                     ms(s.buffer as i64), ms(s.period as i64));
            println!("  \"delay_ms\": {{\"min\": {:.1}, \"mean\": {:.1}, \"max\": {:.1}}},",
                     ms(s.delay_min), ms(s.delay_sum / s.samples.max(1) as i64), ms(s.delay_max));
            println!("  \"frames\": {}, \"xruns\": {}, \"drift_ppm\": {:.0}\n}}",
                     s.frames, s.xruns, s.drift_ppm);
        }
        Err(e) => { println!("  \"error\": \"{e}\"\n}}"); std::process::exit(1) }
    }
}
