//! The kernel I/O mode of every inode with open files.
//!
//! With FUSE passthrough the kernel allows, per inode, either cached opens (served by this
//! daemon, through the page cache) or passthrough opens that all share one backing file,
//! never both at once (a mismatch fails the open with EIO). Counted from the open/create
//! replies to `release`; `release` arrives after the kernel has let go of the file, so the
//! count can only be late, and a late count at worst reuses a backing the kernel no longer
//! holds, which it accepts.
//!
//! `B` is the backing id. It is a parameter because a real one needs CAP_SYS_ADMIN, which
//! the tests do not have.

use parking_lot::Mutex;
use std::collections::HashMap;

/// Device and inode of a real file.
pub(crate) type RealFile = (u64, u64);

enum IoMode<B> {
    /// Open files served by the daemon.
    Cached(usize),
    Passthrough {
        backing: B,
        /// The backing file.
        file: RealFile,
        /// The backing file is open for writing too.
        writable: bool,
        open: usize,
    },
}

/// The open does not fit the mode its inode is in.
#[derive(Debug, PartialEq, Eq)]
pub(crate) struct Conflict;

pub(crate) struct IoModes<B> {
    modes: Mutex<HashMap<u64, IoMode<B>>>,
}

impl<B: Clone> IoModes<B> {
    pub fn new() -> Self {
        IoModes {
            modes: Mutex::new(HashMap::new()),
        }
    }

    /// Counts an open of `ino`, whose real file is `file`, and says how to answer it: with
    /// the backing (passthrough) or without one (cached). `register` runs for the first open
    /// of an inode only, and gives the backing and whether it is writable, or nothing to
    /// have the daemon serve the file.
    pub fn open(
        &self,
        ino: u64,
        file: Option<RealFile>,
        writable: bool,
        register: impl FnOnce() -> Option<(B, RealFile, bool)>,
    ) -> Result<Option<B>, Conflict> {
        let mut modes = self.modes.lock();
        match modes.get_mut(&ino) {
            Some(IoMode::Cached(open)) => {
                *open += 1;
                Ok(None)
            }
            Some(IoMode::Passthrough {
                backing,
                file: backing_file,
                writable: backing_writable,
                open,
            }) => {
                // The kernel needs this open to use the same backing file. Refused when
                // the name now leads to another real file (an update while the old one
                // is open) or when writing through a read-only backing file.
                if file != Some(*backing_file) || (writable && !*backing_writable) {
                    return Err(Conflict);
                }
                *open += 1;
                Ok(Some(backing.clone()))
            }
            None => {
                let Some((backing, file, writable)) = register() else {
                    modes.insert(ino, IoMode::Cached(1));
                    return Ok(None);
                };
                modes.insert(
                    ino,
                    IoMode::Passthrough {
                        backing: backing.clone(),
                        file,
                        writable,
                        open: 1,
                    },
                );
                Ok(Some(backing))
            }
        }
    }

    /// Whether `ino` has passthrough files open.
    pub fn is_passthrough(&self, ino: u64) -> bool {
        matches!(
            self.modes.lock().get(&ino),
            Some(IoMode::Passthrough { .. })
        )
    }

    /// Counts a new file, which the daemon serves.
    pub fn created(&self, ino: u64) {
        let mut modes = self.modes.lock();
        match modes.get_mut(&ino) {
            Some(IoMode::Cached(open)) | Some(IoMode::Passthrough { open, .. }) => *open += 1,
            None => {
                modes.insert(ino, IoMode::Cached(1));
            }
        }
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
            modes.remove(&ino);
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
        let first = modes.open(INO, Some(X), false, || Some((id.clone(), X, true)));
        assert!(first.unwrap().is_some());
        let second = modes.open(INO, Some(X), false, || panic!("registered twice"));
        assert!(second.unwrap().is_some());
        modes.closed(INO);
        assert_eq!(Arc::strong_count(&id), 2, "one file is still open");
        modes.closed(INO);
        assert_eq!(Arc::strong_count(&id), 1, "the backing is let go");
        assert!(!modes.is_passthrough(INO));
    }

    #[test]
    fn a_cached_inode_stays_cached_while_open() {
        let modes = IoModes::<u32>::new();
        assert_eq!(modes.open(INO, Some(X), true, || None), Ok(None));
        let second = modes.open(INO, Some(X), false, || panic!("must not register"));
        assert_eq!(second, Ok(None));
        // Another real file behind the name is no problem for the daemon.
        assert_eq!(modes.open(INO, Some(Y), false, || None), Ok(None));
        for _ in 0..3 {
            modes.closed(INO);
        }
        let next = modes.open(INO, Some(Y), false, || Some((5, Y, true)));
        assert_eq!(next, Ok(Some(5)), "the mode is chosen again");
    }

    #[test]
    fn another_real_file_conflicts_with_an_open_backing() {
        let modes = IoModes::new();
        let first = modes.open(INO, Some(X), false, || Some((5, X, true)));
        assert_eq!(first, Ok(Some(5)));
        assert_eq!(modes.open(INO, Some(Y), false, || None), Err(Conflict));
        assert_eq!(modes.open(INO, None, false, || None), Err(Conflict));
        modes.closed(INO);
        let next = modes.open(INO, Some(Y), false, || Some((6, Y, true)));
        assert_eq!(next, Ok(Some(6)), "a refused open is not counted");
    }
}
