//! Play a file without a window. The unsafe FFI stays inside one module with a safe interface.
//!   cargo run --release -- FILE
use std::{env, process::ExitCode, sync::mpsc, time::Duration};

// BOOK:ffi
mod vlc {
    use std::ffi::{c_char, c_int, c_void, CString};
    use std::ptr::NonNull;
    use std::sync::mpsc::Sender;

    #[repr(C)] pub struct Inst { _p: [u8; 0] }              // opaque C types
    #[repr(C)] pub struct Media { _p: [u8; 0] }
    #[repr(C)] pub struct Mp { _p: [u8; 0] }
    #[repr(C)] pub struct Em { _p: [u8; 0] }
    #[repr(C)] pub struct RawEvent { pub kind: c_int }       // only the first field is read
    type Callback = extern "C" fn(*const RawEvent, *mut c_void);

    extern "C" {
        fn libvlc_new(argc: c_int, argv: *const *const c_char) -> *mut Inst;
        fn libvlc_release(i: *mut Inst);
        fn libvlc_media_new_path(i: *mut Inst, path: *const c_char) -> *mut Media;
        fn libvlc_media_release(m: *mut Media);
        fn libvlc_media_player_new_from_media(m: *mut Media) -> *mut Mp;
        fn libvlc_media_player_release(p: *mut Mp);
        fn libvlc_media_player_play(p: *mut Mp) -> c_int;
        fn libvlc_media_player_stop(p: *mut Mp);
        fn libvlc_media_player_get_length(p: *mut Mp) -> i64;
        fn libvlc_media_player_event_manager(p: *mut Mp) -> *mut Em;
        fn libvlc_event_attach(e: *mut Em, t: c_int, cb: Callback, d: *mut c_void) -> c_int;
        fn libvlc_event_detach(e: *mut Em, t: c_int, cb: Callback, d: *mut c_void);
    }

    #[derive(Debug, Clone, Copy, PartialEq)]
    pub enum Event { Playing, End, Error }
    const KINDS: [(c_int, Event); 3] =                       // values of enum libvlc_event_e
        [(0x104, Event::Playing), (0x109, Event::End), (0x10a, Event::Error)];

    extern "C" fn relay(ev: *const RawEvent, data: *mut c_void) {
        // SAFETY: data is the Box<Sender> of the Player, alive until the detach in drop()
        let (kind, tx) = unsafe { ((*ev).kind, &*(data as *const Sender<Event>)) };
        if let Some((_, e)) = KINDS.iter().find(|(k, _)| *k == kind) {
            let _ = tx.send(*e);
        }
    }

    pub struct Player { inst: NonNull<Inst>, mp: NonNull<Mp>, tx: *mut Sender<Event> }

    impl Player {
        pub fn open(path: &str, options: &[&str], tx: Sender<Event>) -> Option<Self> {
            let opts = options.iter().map(|o| CString::new(*o).ok()).collect::<Option<Vec<_>>>()?;
            let argv: Vec<_> = opts.iter().map(|o| o.as_ptr()).collect();
            let path = CString::new(path).ok()?;
            unsafe {
                let inst = NonNull::new(libvlc_new(argv.len() as c_int, argv.as_ptr()))?;
                let media = libvlc_media_new_path(inst.as_ptr(), path.as_ptr());
                let mp = NonNull::new(libvlc_media_player_new_from_media(media))?;
                libvlc_media_release(media);
                let tx = Box::into_raw(Box::new(tx));
                let em = libvlc_media_player_event_manager(mp.as_ptr());
                for (k, _) in KINDS { libvlc_event_attach(em, k, relay, tx.cast()); }
                Some(Self { inst, mp, tx })
            }
        }
        pub fn play(&self) -> bool { unsafe { libvlc_media_player_play(self.mp.as_ptr()) == 0 } }
        pub fn length_ms(&self) -> i64 {
            unsafe { libvlc_media_player_get_length(self.mp.as_ptr()) }
        }
    }

    impl Drop for Player {
        fn drop(&mut self) {
            unsafe {
                libvlc_media_player_stop(self.mp.as_ptr());
                let em = libvlc_media_player_event_manager(self.mp.as_ptr());
                for (k, _) in KINDS { libvlc_event_detach(em, k, relay, self.tx.cast()); }
                libvlc_media_player_release(self.mp.as_ptr());
                libvlc_release(self.inst.as_ptr());
                drop(Box::from_raw(self.tx));               // no callback can run any more
            }
        }
    }
}
// BOOK:end

fn main() -> ExitCode {
    let Some(path) = env::args().nth(1) else {
        eprintln!("usage: vlc-ffi FILE");
        return ExitCode::from(2);
    };
    let (tx, rx) = mpsc::channel();
    let opts = ["--quiet", "--vout=vdummy", "--aout=adummy"];
    let Some(player) = vlc::Player::open(&path, &opts, tx) else {
        eprintln!("cannot create the player");
        return ExitCode::FAILURE;
    };
    if !player.play() {
        return ExitCode::FAILURE;
    }
    while let Ok(ev) = rx.recv_timeout(Duration::from_secs(30)) {
        println!("{ev:?}, length {} ms", player.length_ms());
        match ev {
            vlc::Event::End => return ExitCode::SUCCESS,
            vlc::Event::Error => break,
            _ => {}
        }
    }
    ExitCode::FAILURE
}
