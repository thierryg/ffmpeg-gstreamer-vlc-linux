// abr_sim.rs: compare three rate adaptation algorithms on the same network traces.
// Build: rustc -O --edition 2021 abr_sim.rs && ./abr_sim
const LADDER: [f64; 5] = [0.4, 1.0, 2.5, 5.0, 8.0]; // Mbit/s
const SEG: f64 = 4.0; // seconds of media in a segment
const MAX_BUFFER: f64 = 30.0;

#[derive(Default)]
struct State { buffer: f64, fast: f64, slow: f64, last: usize }

// BOOK:abr
/// Highest rate below a fraction of the estimated throughput. Two moving averages, one fast and
/// one slow: the smaller of the two reacts quickly to a drop and slowly to an increase.
fn throughput(s: &State) -> usize {
    let safe = 0.8 * s.fast.min(s.slow);
    LADDER.iter().rposition(|r| *r <= safe).unwrap_or(0)
}

/// BBA: a linear map from the buffer level to the bit rate. No estimate of the network.
fn buffer_based(s: &State) -> usize {
    let (reservoir, cushion) = (8.0, 16.0);
    let x = ((s.buffer - reservoir) / cushion).clamp(0.0, 1.0);
    let want = LADDER[0] + x * (LADDER[4] - LADDER[0]);
    LADDER.iter().rposition(|r| *r <= want).unwrap_or(0)
}

/// BOLA: maximize (V * (utility + gp) - buffer) / size, with a logarithmic utility.
fn bola(s: &State) -> usize {
    let u = |i: usize| (LADDER[i] / LADDER[0]).ln();
    let q = s.buffer / SEG;
    let (min_q, max_q) = (2.0, MAX_BUFFER / SEG - 1.0);
    let gp = (u(4) * min_q) / (max_q - min_q) + 1.0;
    let v = (max_q - 1.0) / (u(4) + gp);
    (0..5).max_by(|&a, &b| {
        let f = |i: usize| (v * (u(i) + gp) - q) / LADDER[i];
        f(a).total_cmp(&f(b))
    }).unwrap()
}
// BOOK:end

fn run(name: &str, pick: fn(&State) -> usize, net: &dyn Fn(f64) -> f64) {
    let mut s = State { fast: 1.0, slow: 1.0, ..Default::default() };
    let (mut t, mut stall, mut sum, mut switches, mut started) = (0.0f64, 0.0f64, 0.0, 0, false);
    for n in 0..75 { // five minutes of media
        let q = if n == 0 { 0 } else { pick(&s) };
        if n > 0 && q != s.last { switches += 1; }
        s.last = q;
        let (mut left, t0) = (LADDER[q] * SEG, t);
        while left > 0.0 { left -= net(t) * 0.01; t += 0.01; } // download, 10 ms steps
        let d = t - t0;
        if started { stall += (d - s.buffer).max(0.0); }
        s.buffer = (s.buffer - if started { d } else { 0.0 }).max(0.0) + SEG;
        started = true;
        let rate = LADDER[q] * SEG / d;
        s.fast = 0.5 * s.fast + 0.5 * rate;
        s.slow = 0.85 * s.slow + 0.15 * rate;
        sum += LADDER[q];
        if s.buffer > MAX_BUFFER - SEG { t += s.buffer - (MAX_BUFFER - SEG); s.buffer = MAX_BUFFER - SEG; }
    }
    println!("  {name:<12} mean {:4.2} Mbit/s, {switches:3} switches, stalled {stall:5.1} s", sum / 75.0);
}

fn main() {
    let step = |t: f64| if (60.0..120.0).contains(&t) { 1.2 } else { 6.5 };
    let wave = |t: f64| 4.0 + 2.5 * (t / 9.0).sin();
    let holes = |t: f64| if t % 40.0 < 6.0 { 0.3 } else { 7.0 };
    let traces: [(&str, &dyn Fn(f64) -> f64); 3] =
        [("drop to 1.2 Mbit/s for 60 s", &step), ("oscillation 1.5 to 6.5", &wave), ("6 s holes", &holes)];
    for (n, f) in traces {
        println!("{n}");
        run("throughput", throughput, f);
        run("buffer (BBA)", buffer_based, f);
        run("BOLA", bola, f);
    }
}
