//! bench.rs: measure a command. bench [-w WARM-UPS] [-n RUNS] COMMAND [ARGUMENT...]
//! rustc -O --edition 2021 -o bench bench.rs
use std::process::{Command, Stdio};
use std::{env, io, mem, os::raw::c_int, time::Instant};

// BOOK:bench
/// struct rusage on 64-bit Linux: two timeval, then 14 longs. The first one is ru_maxrss.
#[repr(C)]
struct Rusage { user: [i64; 2], system: [i64; 2], maxrss: i64, other: [i64; 13] }

extern "C" {
    fn wait4(pid: c_int, status: *mut c_int, options: c_int, usage: *mut Rusage) -> c_int;
}

#[derive(Clone, Copy)]
struct Sample { wall: f64, cpu: f64, rss: f64 }

fn run(argv: &[String]) -> io::Result<Sample> {
    let start = Instant::now();
    #[allow(clippy::zombie_processes)]                         // wait4() below collects it
    let child = Command::new(&argv[0]).args(&argv[1..]).stdout(Stdio::null()).spawn()?;
    let (mut status, mut u) = (0, unsafe { mem::zeroed::<Rusage>() });
    // SAFETY: our child; Child::wait() is never called after this. The standard library has
    // no function that gives the resources of a child.
    if unsafe { wait4(child.id() as c_int, &mut status, 0, &mut u) } < 0 {
        return Err(io::Error::last_os_error());
    }
    let wall = start.elapsed().as_secs_f64() * 1e3;
    if status != 0 {
        return Err(io::Error::other(format!("{}: status {status}", argv[0])));
    }
    let ms = |t: [i64; 2]| t[0] as f64 * 1e3 + t[1] as f64 / 1e3;
    Ok(Sample { wall, cpu: ms(u.user) + ms(u.system), rss: u.maxrss as f64 / 1024.0 })
}

// BOOK:end
fn sorted(all: &[Sample], field: impl Fn(&Sample) -> f64) -> Vec<f64> {
    let mut v: Vec<f64> = all.iter().map(field).collect();
    v.sort_by(f64::total_cmp);                                 // f64 is not Ord
    v
}

fn main() -> io::Result<()> {
    let mut a: Vec<String> = env::args().skip(1).collect();
    let (mut warm, mut runs) = (1, 10);
    while a.len() > 2 && (a[0] == "-w" || a[0] == "-n") {
        *(if a[0] == "-w" { &mut warm } else { &mut runs }) =
            a[1].parse().map_err(io::Error::other)?;
        a.drain(..2);
    }
    for _ in 0..warm { run(&a)?; }
    let all = (0..runs).map(|_| run(&a)).collect::<io::Result<Vec<_>>>()?;
    let wall = sorted(&all, |s| s.wall);
    let (cpu, rss) = (sorted(&all, |s| s.cpu), sorted(&all, |s| s.rss));
    println!("{{\"runs\":{runs},\"wall_ms\":[{:.1},{:.1},{:.1}],\
              \"cpu_ms\":{:.1},\"rss_mib\":{:.1}}}",
             wall[0], wall[runs / 2], wall[runs - 1], cpu[runs / 2], rss[runs - 1]);
    Ok(())
}
