//! frames.rs: video frames in a sealed memfd, passed through a Unix socket.
//! frames send SOCKET COUNT FPS  |  frames recv SOCKET
use libc::*;
use std::io::{Error, ErrorKind, Result};
use std::os::fd::{AsRawFd, FromRawFd, OwnedFd};
use std::{env, mem::zeroed, ptr, slice, thread::sleep, time::Duration};

const W: u32 = 1920;
const H: u32 = 1080;
const SLOTS: u32 = 4;
const SIZE: u32 = W * H * 3 / 2;

// BOOK:frames
/// A negative result of the C library becomes an error with errno.
fn check(r: c_int) -> Result<c_int> {
    if r < 0 { Err(Error::last_os_error()) } else { Ok(r) }
}

/// A shared mapping. It gives slices, thus the borrow checker protects it after munmap().
struct Frames { p: *mut u8, slots: usize, size: usize }

impl Frames {
    fn map(fd: &OwnedFd, slots: u32, size: u32, access: c_int) -> Result<Self> {
        let (slots, size) = (slots as usize, size as usize);
        // SAFETY: a new mapping chosen by the kernel; the file has at least this size.
        let fd = fd.as_raw_fd();
        let p = unsafe { mmap(ptr::null_mut(), slots * size, access, MAP_SHARED, fd, 0) };
        if p == MAP_FAILED { return Err(Error::last_os_error()); }
        Ok(Self { p: p.cast(), slots, size })
    }
    fn slot(&self, i: u32) -> &[u8] {
        assert!((i as usize) < self.slots, "slot of the peer out of range");
        // SAFETY: in range. The other process writes only in slots that we gave back.
        unsafe { slice::from_raw_parts(self.p.add(i as usize * self.size), self.size) }
    }
    fn slot_mut(&mut self, i: u32) -> &mut [u8] {
        assert!((i as usize) < self.slots);
        // SAFETY: as above, and &mut self forbids another slice in this process.
        unsafe { slice::from_raw_parts_mut(self.p.add(i as usize * self.size), self.size) }
    }
}

impl Drop for Frames {
    fn drop(&mut self) { unsafe { munmap(self.p.cast(), self.slots * self.size) }; }
}
// BOOK:end

/// Sends (Some) or receives (None) the 20 bytes of the description with one descriptor.
fn message(s: &OwnedFd, data: &mut [u8; 20], fd: Option<&OwnedFd>) -> Result<Option<OwnedFd>> {
    let mut control = [0u64; 4];                                   // u64: alignment of cmsghdr
    let mut io = iovec { iov_base: data.as_mut_ptr().cast(), iov_len: 20 };
    // SAFETY: all buffers live until the end of the call; CMSG_* stay inside "control".
    unsafe {
        let mut m: msghdr = zeroed();
        (m.msg_iov, m.msg_iovlen, m.msg_control) = (&mut io, 1, control.as_mut_ptr().cast());
        m.msg_controllen = CMSG_SPACE(4) as _;
        let c = CMSG_FIRSTHDR(&m);
        if let Some(fd) = fd {
            ((*c).cmsg_len, (*c).cmsg_level, (*c).cmsg_type) =
                (CMSG_LEN(4) as _, SOL_SOCKET, SCM_RIGHTS);
            CMSG_DATA(c).cast::<c_int>().write_unaligned(fd.as_raw_fd());
            check(sendmsg(s.as_raw_fd(), &m, MSG_NOSIGNAL) as c_int)?;
            return Ok(None);
        }
        check(recvmsg(s.as_raw_fd(), &mut m, MSG_CMSG_CLOEXEC) as c_int)?;
        let c = CMSG_FIRSTHDR(&m);
        if c.is_null() || (*c).cmsg_type != SCM_RIGHTS {
            return Err(ErrorKind::InvalidData.into()); }
        Ok(Some(OwnedFd::from_raw_fd(CMSG_DATA(c).cast::<c_int>().read_unaligned())))
    }
}

fn now() -> u64 {
    let mut t = timespec { tv_sec: 0, tv_nsec: 0 };
    unsafe { clock_gettime(CLOCK_MONOTONIC, &mut t) };
    t.tv_sec as u64 * 1_000_000_000 + t.tv_nsec as u64
}

fn put(s: &OwnedFd, b: &[u8]) -> Result<c_int> {
    check(unsafe { send(s.as_raw_fd(), b.as_ptr().cast(), b.len(), MSG_NOSIGNAL) } as c_int)
}

fn get(s: &OwnedFd, b: &mut [u8]) -> bool {
    (unsafe { recv(s.as_raw_fd(), b.as_mut_ptr().cast(), b.len(), 0) }) == b.len() as isize
}

fn sender(s: &OwnedFd, count: u32, fps: u64) -> Result<()> {
    let raw = check(unsafe { memfd_create(
        c"frames".as_ptr(), MFD_CLOEXEC | MFD_ALLOW_SEALING) })?;
    let fd = unsafe { OwnedFd::from_raw_fd(raw) };
    check(unsafe { ftruncate(raw, i64::from(SLOTS * SIZE)) })?;
    let mut frames = Frames::map(&fd, SLOTS, SIZE, PROT_READ | PROT_WRITE)?;
    let seals = F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_FUTURE_WRITE | F_SEAL_SEAL;
    check(unsafe { fcntl(raw, F_ADD_SEALS, seals) })?;
    let mut hello = *b"FRM1................";
    for (i, v) in [W, H, SLOTS, SIZE].into_iter().enumerate() {
        hello[4 + 4 * i..8 + 4 * i].copy_from_slice(&v.to_le_bytes());
    }
    message(s, &mut hello, Some(&fd))?;
    let start = now();
    for q in 0..count {
        if q >= SLOTS && !get(s, &mut [0; 4]) { return Err(ErrorKind::BrokenPipe.into()); }
        if fps > 0 {
            let due = start + u64::from(q) * 1_000_000_000 / fps;
            sleep(Duration::from_nanos(due.saturating_sub(now())));
        }
        frames.slot_mut(q % SLOTS).fill(q as u8);
        let m = [&(q % SLOTS).to_le_bytes()[..], &q.to_le_bytes(), &now().to_le_bytes()].concat();
        put(s, &m)?;
    }
    // Read the last answers: close() with unread data gives ECONNRESET to the receiver.
    for _ in 0..count.min(SLOTS) { get(s, &mut [0; 4]); }
    Ok(())
}

fn receiver(s: &OwnedFd) -> Result<()> {
    let mut hello = [0; 20];
    let fd = message(s, &mut hello, None)?.ok_or(ErrorKind::InvalidData)?;
    let v = |i: usize| u32::from_le_bytes(hello[i..i + 4].try_into().unwrap());
    let seals = check(unsafe { fcntl(fd.as_raw_fd(), F_GET_SEALS) })?;
    let len = std::fs::File::from(fd.try_clone()?).metadata()?.len();
    let sealed = seals & F_SEAL_SHRINK != 0;
    if &hello[..4] != b"FRM1" || !sealed || len < u64::from(v(12)) * u64::from(v(16)) {
        return Err(Error::new(ErrorKind::InvalidData, "bad hello"));
    }
    let frames = Frames::map(&fd, v(12), v(16), PROT_READ)?;
    let (mut late, mut errors, mut first, mut last, mut m) = (vec![], 0, 0, 0, [0u8; 16]);
    while get(s, &mut m) {
        last = now();
        if late.is_empty() { first = last }
        late.push(last - u64::from_le_bytes(m[8..].try_into().unwrap()));
        let slot = u32::from_le_bytes(m[..4].try_into().unwrap());
        errors += frames.slot(slot).iter().step_by(4096).filter(|&&b| b != m[4]).count();
        let _ = put(s, &m[..4]);
    }
    if late.is_empty() { return Err(ErrorKind::UnexpectedEof.into()); }
    late.sort_unstable();
    let n = late.len();
    println!("{{\"frames\":{n},\"errors\":{errors},\"p50_us\":{},\"p95_us\":{},\"fps\":{:.0}}}",
             late[n / 2] / 1000, late[n * 95 / 100] / 1000,
             (n - 1) as f64 * 1e9 / (last - first + 1) as f64);
    Ok(())
}

fn main() -> Result<()> {
    let a: Vec<String> = env::args().collect();
    let sending = a[1] == "send";
    if sending { let _ = std::fs::remove_file(&a[2]); }
    // SAFETY: plain C interfaces; each new descriptor is owned immediately.
    unsafe {
        let s = OwnedFd::from_raw_fd(check(socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0))?);
        let mut addr: sockaddr_un = zeroed();
        addr.sun_family = AF_UNIX as _;
        for (d, b) in addr.sun_path.iter_mut().zip(a[2].bytes()) { *d = b as _; }
        let (p, n) = ((&raw const addr).cast(), size_of::<sockaddr_un>() as u32);
        if sending {
            check(bind(s.as_raw_fd(), p, n))?;
            check(listen(s.as_raw_fd(), 1))?;
            let c = accept(s.as_raw_fd(), ptr::null_mut(), ptr::null_mut());
            let c = OwnedFd::from_raw_fd(check(c)?);
            return sender(&c, a[3].parse().unwrap_or(0), a[4].parse().unwrap_or(0));
        }
        for _ in 0..200 {
            if connect(s.as_raw_fd(), p, n) == 0 { return receiver(&s); }
            sleep(Duration::from_millis(20));
        }
    }
    Err(ErrorKind::ConnectionRefused.into())
}
