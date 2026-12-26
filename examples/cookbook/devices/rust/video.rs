//! video.rs: capture devices of V4L2. Exact structures with repr(C), no crate.
//! rustc -O --edition 2021 -o video video.rs
use std::ffi::{c_int, c_ulong, c_void};
use std::{fs, mem::size_of, mem::zeroed, os::fd::AsRawFd, os::unix::fs::OpenOptionsExt};

// BOOK:video
#[repr(C)]
struct SizeEnum { index: u32, format: u32, kind: u32, v: [u32; 6], reserved: [u32; 2] }
#[repr(C)]
struct IntervalEnum {
    index: u32, format: u32, w: u32, h: u32, kind: u32, v: [u32; 6], reserved: [u32; 2],
}

extern "C" {
    fn ioctl(fd: c_int, request: c_ulong, arg: *mut c_void) -> c_int;
}

/// _IOR (2) or _IOWR (3): the size of T is a part of the number.
const fn request<T>(direction: u64, number: u64) -> u64 {
    direction << 30 | (size_of::<T>() as u64) << 16 | (b'V' as u64) << 8 | number
}

fn call<T>(fd: c_int, direction: u64, number: u64, arg: &mut T) -> bool {
    // SAFETY: arg is exclusive and lives during the call; the kernel copies size_of::<T>() bytes.
    unsafe { ioctl(fd, request::<T>(direction, number) as c_ulong, (arg as *mut T).cast()) == 0 }
}

fn best(fd: c_int, format: u32) -> String {
    let (mut w, mut h, mut fps) = (0, 0, 0f64);
    let mut s = SizeEnum { index: 0, format, kind: 0, v: [0; 6], reserved: [0; 2] };
    while call(fd, 3, 74, &mut s) {
        let (sw, sh) = if s.kind == 1 { (s.v[0], s.v[1]) } else { (s.v[1], s.v[4]) };
        if u64::from(sw) * u64::from(sh) > u64::from(w) * u64::from(h) { (w, h) = (sw, sh) }
        if s.kind != 1 { break }                                  // 1: discrete
        s.index += 1;
    }
    let mut i = IntervalEnum { index: 0, format, w, h, kind: 0, v: [0; 6], reserved: [0; 2] };
    while call(fd, 3, 75, &mut i) {
        if i.v[0] > 0 { fps = fps.max(f64::from(i.v[1]) / f64::from(i.v[0])) }
        if i.kind != 1 { break }
        i.index += 1;
    }
    format!("{w}x{h}@{fps:.2}")
}
// BOOK:end

#[repr(C)]
struct Capability {
    driver: [u8; 16], card: [u8; 32], bus: [u8; 32], version: u32, all: u32,
    device: u32, r: [u32; 3],
}
#[repr(C)]
struct FormatDesc {
    index: u32, kind: u32, flags: u32, text: [u8; 32], fourcc: [u8; 4], mbus: u32, r: [u32; 3],
}

fn text(b: &[u8]) -> String {
    String::from_utf8_lossy(b.split(|&c| c == 0).next().unwrap_or(b)).into_owned()
}

fn main() -> std::io::Result<()> {
    let mut nodes: Vec<_> = fs::read_dir("/dev")?.flatten().map(|e| e.path())
        .filter(|p| p.to_string_lossy().starts_with("/dev/video")).collect();
    nodes.sort();
    for node in nodes {
        let open = fs::File::options().read(true).write(true).custom_flags(0o4000).open(&node);
        let Ok(file) = open else { continue };                    // closed by Drop
        let fd = file.as_raw_fd();
        // SAFETY: these structures contain only integers: zero is a valid value.
        let (mut c, mut f): (Capability, FormatDesc) = unsafe { (zeroed(), zeroed()) };
        if !call(fd, 2, 0, &mut c) || c.device & 0x1001 == 0 { continue }
        f.kind = if c.device & 1 != 0 { 1 } else { 9 };
        let mut formats = vec![];
        while call(fd, 3, 2, &mut f) {
            let (code, [a, b, c, d]) = (u32::from_le_bytes(f.fourcc), f.fourcc);
            let big = if d > 127 { "-BE" } else { "" };           // bit 31: big-endian variant
            formats.push(format!("\"{}{big}\":{:?}", text(&[a, b, c, d & 127]), best(fd, code)));
            f.index += 1;
        }
        println!("{{\"device\":{:?},\"driver\":{:?},\"card\":{:?},\"formats\":{{{}}}}}",
                 node, text(&c.driver), text(&c.card), formats.join(","));
    }
    Ok(())
}
