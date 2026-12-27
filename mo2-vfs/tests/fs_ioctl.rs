//! ioctl on the mount answers ENOTTY without a log record per call (Wine sends
//! FS_IOC_GETFLAGS and VFAT_IOCTL_READDIR_BOTH on every file it opens). A test binary of
//! its own, so that it can install a global `log` logger: fuser logs through `log`.
mod common;

use common::Fixture;
use std::ffi::CString;
use std::os::unix::ffi::OsStrExt;
use std::path::Path;
use std::sync::{Mutex, Once};

static MESSAGES: Mutex<Vec<String>> = Mutex::new(Vec::new());

struct Capture;

impl log::Log for Capture {
    fn enabled(&self, _: &log::Metadata) -> bool {
        true
    }

    fn log(&self, record: &log::Record) {
        MESSAGES.lock().unwrap().push(format!("{}", record.args()));
    }

    fn flush(&self) {}
}

static CAPTURE: Capture = Capture;
static INSTALL: Once = Once::new();

fn install_logger() {
    INSTALL.call_once(|| {
        log::set_logger(&CAPTURE).expect("logger");
        log::set_max_level(log::LevelFilter::Trace);
    });
}

fn ioctl_messages() -> Vec<String> {
    MESSAGES
        .lock()
        .unwrap()
        .iter()
        .filter(|m| m.contains("ioctl"))
        .cloned()
        .collect()
}

/// FS_IOC_GETFLAGS on `path` opened with `flags`: the return value and errno
fn getflags(path: &Path, flags: libc::c_int) -> (libc::c_int, i32) {
    let c = CString::new(path.as_os_str().as_bytes()).unwrap();
    let fd = unsafe { libc::open(c.as_ptr(), flags) };
    assert!(
        fd >= 0,
        "open {}: {}",
        path.display(),
        std::io::Error::last_os_error()
    );

    let mut attr: libc::c_long = 0;
    let r = unsafe { libc::ioctl(fd, libc::FS_IOC_GETFLAGS, &mut attr) };
    let errno = std::io::Error::last_os_error().raw_os_error().unwrap_or(0);
    unsafe { libc::close(fd) };
    (r, errno)
}

#[test]
fn ioctl_on_file_is_enotty_and_silent() {
    if !common::require_fuse() {
        return;
    }
    install_logger();
    let m = Fixture::skyrim().mount();

    let (r, errno) = getflags(&m.path().join("Skyrim.esm"), libc::O_RDONLY);
    assert_eq!(r, -1);
    assert_eq!(errno, libc::ENOTTY);
    assert_eq!(ioctl_messages(), Vec::<String>::new());
}

#[test]
fn ioctl_on_directory_is_enotty() {
    if !common::require_fuse() {
        return;
    }
    install_logger();
    let m = Fixture::skyrim().mount();

    let (r, errno) = getflags(m.path(), libc::O_RDONLY | libc::O_DIRECTORY);
    assert_eq!(r, -1);
    assert_eq!(errno, libc::ENOTTY);
    assert_eq!(ioctl_messages(), Vec::<String>::new());
}
