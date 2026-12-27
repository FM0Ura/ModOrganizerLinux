//! The kernel I/O mode of every inode with open files.
//!
//! With FUSE passthrough the kernel allows, per inode, either cached opens (served by this
//! daemon, through the page cache) or passthrough opens that all share one backing file,
//! never both at once (a mismatch fails the open with EIO). Counted from the open/create
//! replies to `release`; `release` arrives after the kernel has let go of the file, so the
//! count can only be late. A late count reuses a backing the kernel no longer holds, which
//! it accepts, or makes an open look like a conflict: nothing tells it from a file that is
//! really open, so a conflict is only final after `LATE_RELEASE`.
//!
//! No release goes missing: once this daemon has read an open request, the kernel waits for
//! the answer even if the program is killed, and sends the release afterwards (also when it
//! refuses the answer). tests/fs_write.rs checks it (`killed_during_open_is_released`).
//!
//! `B` is the backing id. It is a parameter because a real one needs CAP_SYS_ADMIN, which
//! the tests do not have.

use parking_lot::{Condvar, Mutex};
use std::collections::HashMap;
use std::time::{Duration, Instant};

/// How long a conflicting open waits for a release that may be on its way.
pub(crate) const LATE_RELEASE: Duration = Duration::from_millis(100);

/// Device and inode of a real file.
pub(crate) type RealFile = (u64, u64);

enum IoMode<B> {
    /// Open files served by the daemon.
    Cached(usize),
    Passthrough {
        backing: B,
        /// The backing file.
        file: RealFile,
        open: usize,
    },
}

/// The open does not fit the mode its inode is in.
#[derive(Debug, PartialEq, Eq)]
pub(crate) struct Conflict;

pub(crate) struct IoModes<B> {
    modes: Mutex<HashMap<u64, IoMode<B>>>,
    /// An inode left passthrough.
    left_passthrough: Condvar,
}

impl<B: Clone> IoModes<B> {
    pub fn new() -> Self {
        IoModes {
            modes: Mutex::new(HashMap::new()),
            left_passthrough: Condvar::new(),
        }
    }

    /// Counts an open of `ino`, whose real file is `file`, and says how to answer it: with
    /// the backing (passthrough) or without one (cached). `register` runs for the first open
    /// of an inode only, and gives the backing, or nothing to have the daemon serve the file.
    /// The access mode of the opens does not matter: the kernel uses the backing only to
    /// find the real file, and opens it again with the flags of each open.
    pub fn open(
        &self,
        ino: u64,
        file: Option<RealFile>,
        register: impl FnOnce() -> Option<(B, RealFile)>,
    ) -> Result<Option<B>, Conflict> {
        let mut modes = self.modes.lock();
        let mut deadline = None;
        loop {
            match modes.get_mut(&ino) {
                Some(IoMode::Cached(open)) => {
                    *open += 1;
                    return Ok(None);
                }
                // The kernel needs this open to use the same backing file.
                Some(IoMode::Passthrough {
                    backing,
                    file: backing_file,
                    open,
                }) if file == Some(*backing_file) => {
                    *open += 1;
                    return Ok(Some(backing.clone()));
                }
                // The name now leads to another real file (an update while the old one is
                // open): refused, unless the old one turns out to be closed already.
                Some(IoMode::Passthrough { .. }) => {
                    let deadline = *deadline.get_or_insert_with(|| Instant::now() + LATE_RELEASE);
                    if Instant::now() >= deadline {
                        return Err(Conflict);
                    }
                    self.left_passthrough.wait_until(&mut modes, deadline);
                }
                None => {
                    let Some((backing, file)) = register() else {
                        modes.insert(ino, IoMode::Cached(1));
                        return Ok(None);
                    };
                    modes.insert(
                        ino,
                        IoMode::Passthrough {
                            backing: backing.clone(),
                            file,
                            open: 1,
                        },
                    );
                    return Ok(Some(backing));
                }
            }
        }
    }

    /// Counts an open of `ino` that the daemon will serve (a new file); undone by `closed`.
    /// Once counted, no other open of `ino` can take it into passthrough. Does not wait for
    /// a late release: see `wait_not_passthrough`.
    pub fn cached(&self, ino: u64) -> Result<(), Conflict> {
        let mut modes = self.modes.lock();
        match modes.entry(ino).or_insert(IoMode::Cached(0)) {
            IoMode::Cached(open) => {
                *open += 1;
                Ok(())
            }
            IoMode::Passthrough { .. } => Err(Conflict),
        }
    }

    /// Waits until `ino` has no passthrough file open; false if it still has at `deadline`.
    /// Not to be called with the tree locked: the threads that would handle the release may
    /// all be waiting for the tree.
    pub fn wait_not_passthrough(&self, ino: u64, deadline: Instant) -> bool {
        let mut modes = self.modes.lock();
        while matches!(modes.get(&ino), Some(IoMode::Passthrough { .. })) {
            if Instant::now() >= deadline {
                return false;
            }
            self.left_passthrough.wait_until(&mut modes, deadline);
        }
        true
    }

    /// Number of inodes with open files.
    pub fn len(&self) -> usize {
        self.modes.lock().len()
    }

    /// One open file of `ino` less.
    pub fn closed(&self, ino: u64) {
        let mut modes = self.modes.lock();
        let left = match modes.get_mut(&ino) {
            Some(IoMode::Cached(open)) | Some(IoMode::Passthrough { open, .. }) => {
                *open = open.saturating_sub(1);
                *open
            }
            None => return,
        };
        if left == 0 {
            // The last user of the backing id: dropping it closes it in the kernel.
            if let Some(IoMode::Passthrough { .. }) = modes.remove(&ino) {
                self.left_passthrough.notify_all();
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::Arc;

    const INO: u64 = 7;
    const X: RealFile = (1, 10);
    const Y: RealFile = (1, 11);

    #[test]
    fn opens_share_the_backing_until_the_last_close() {
        let modes = IoModes::new();
        let id = Arc::new(());
        let first = modes.open(INO, Some(X), || Some((id.clone(), X)));
        assert!(first.unwrap().is_some());
        let second = modes.open(INO, Some(X), || panic!("registered twice"));
        assert!(second.unwrap().is_some());
        modes.closed(INO);
        assert_eq!(Arc::strong_count(&id), 2, "one file is still open");
        modes.closed(INO);
        assert_eq!(Arc::strong_count(&id), 1, "the backing is let go");
        assert_eq!(modes.cached(INO), Ok(()), "cached opens are allowed again");
    }

    #[test]
    fn a_cached_inode_stays_cached_while_open() {
        let modes = IoModes::<u32>::new();
        assert_eq!(modes.open(INO, Some(X), || None), Ok(None));
        let second = modes.open(INO, Some(X), || panic!("must not register"));
        assert_eq!(second, Ok(None));
        // Another real file behind the name is no problem for the daemon.
        assert_eq!(modes.open(INO, Some(Y), || None), Ok(None));
        for _ in 0..3 {
            modes.closed(INO);
        }
        let next = modes.open(INO, Some(Y), || Some((5, Y)));
        assert_eq!(next, Ok(Some(5)), "the mode is chosen again");
    }

    #[test]
    fn another_real_file_conflicts_with_an_open_backing() {
        let modes = IoModes::new();
        let first = modes.open(INO, Some(X), || Some((5, X)));
        assert_eq!(first, Ok(Some(5)));
        assert_eq!(modes.open(INO, Some(Y), || None), Err(Conflict));
        assert_eq!(modes.open(INO, None, || None), Err(Conflict));
        modes.closed(INO);
        let next = modes.open(INO, Some(Y), || Some((6, Y)));
        assert_eq!(next, Ok(Some(6)), "a refused open is not counted");
    }

    #[test]
    fn a_new_file_conflicts_with_an_open_backing() {
        let modes = IoModes::new();
        let first = modes.open(INO, Some(X), || Some((5, X)));
        assert_eq!(first, Ok(Some(5)));
        assert_eq!(modes.cached(INO), Err(Conflict));
        modes.closed(INO);
        assert_eq!(modes.cached(INO), Ok(()), "a refused create is not counted");
    }

    #[test]
    fn an_open_during_a_create_does_not_enter_passthrough() {
        // The inode number of a name lives on, so another thread can open it while the
        // create runs; the create is always answered as cached.
        let modes = IoModes::new();
        assert_eq!(modes.cached(INO), Ok(()));
        let other = modes.open(INO, Some(X), || Some((5, X)));
        assert_eq!(other, Ok(None), "the kernel refuses to mix the two");
        // The create fails: only the other file is left, and its mode holds.
        modes.closed(INO);
        assert_eq!(modes.open(INO, Some(X), || Some((5, X))), Ok(None));
    }

    /// Closes one file of `INO` after a while, as a release that comes late.
    fn close_late(modes: &IoModes<u32>) {
        std::thread::sleep(Duration::from_millis(5));
        modes.closed(INO);
    }

    #[test]
    fn a_late_release_does_not_refuse_another_real_file() {
        let modes = IoModes::new();
        let first = modes.open(INO, Some(X), || Some((5, X)));
        assert_eq!(first, Ok(Some(5)));
        std::thread::scope(|s| {
            s.spawn(|| close_late(&modes));
            let next = modes.open(INO, Some(Y), || Some((6, Y)));
            assert_eq!(next, Ok(Some(6)));
        });
    }

    #[test]
    fn a_late_release_does_not_refuse_a_new_file() {
        let modes = IoModes::new();
        let first = modes.open(INO, Some(X), || Some((5, X)));
        assert_eq!(first, Ok(Some(5)));
        std::thread::scope(|s| {
            s.spawn(|| close_late(&modes));
            assert!(modes.wait_not_passthrough(INO, Instant::now() + LATE_RELEASE));
            assert_eq!(modes.cached(INO), Ok(()));
        });
    }

    #[test]
    fn waiting_for_a_file_that_stays_open_ends() {
        let modes = IoModes::new();
        let first = modes.open(INO, Some(X), || Some((5, X)));
        assert_eq!(first, Ok(Some(5)));
        assert!(!modes.wait_not_passthrough(INO, Instant::now() + LATE_RELEASE));
        assert!(modes.wait_not_passthrough(INO + 1, Instant::now()));
    }
}
