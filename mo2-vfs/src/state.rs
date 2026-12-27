//! Mount state: the files that let a later run clean up after a crashed one, and the list of
//! `fuse.mo2-vfs` mounts of the system.

use crate::session::unmount_path;
use rustix::process::{Pid, test_kill_process};
use serde::{Deserialize, Serialize};
use std::fs;
use std::io;
use std::path::{Path, PathBuf};
use std::sync::OnceLock;

pub const FSTYPE: &str = "fuse.mo2-vfs";
/// The filesystem name (mount source) set at mount time; followed by the identity of the
/// process that mounted, except as root (see `mount_source`).
pub const FSNAME: &str = "mo2-vfs";

/// One state file per process (`state-<pid>.json`), hence one `Session` per process.
#[derive(Serialize, Deserialize, Debug, PartialEq, Eq)]
pub struct StateFile {
    pub pid: u32,
    pub roots: Vec<PathBuf>,
    /// `mount_source` of the process that mounted the roots. Files of older versions lack
    /// it: any mo2-vfs mount on their roots counts as theirs.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub source: Option<String>,
    /// `start_time` of the process, which tells it from a later one with the same pid.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub start_time: Option<u64>,
}

fn fallback_dir() -> PathBuf {
    PathBuf::from(format!(
        "/tmp/mo2-vfs-{}",
        rustix::process::getuid().as_raw()
    ))
}

/// `$MO2_VFS_STATE_DIR` if set, else `$XDG_RUNTIME_DIR/mo2-vfs`, else a per-user directory
/// under /tmp (use `ensure_state_dir` to get that one checked).
pub fn state_dir() -> PathBuf {
    if let Some(d) = std::env::var_os("MO2_VFS_STATE_DIR").filter(|d| !d.is_empty()) {
        return PathBuf::from(d);
    }
    match std::env::var_os("XDG_RUNTIME_DIR").filter(|d| !d.is_empty()) {
        Some(d) => PathBuf::from(d).join("mo2-vfs"),
        None => fallback_dir(),
    }
}

/// Creates `dir` with mode 0700 if missing; fails unless it is a real directory owned by the
/// current user with mode 0700 (a world-writable /tmp path may have been planted).
pub fn ensure_private_dir(dir: &Path) -> io::Result<()> {
    use std::os::unix::fs::{DirBuilderExt, MetadataExt};
    match fs::DirBuilder::new().mode(0o700).create(dir) {
        Ok(()) => {}
        Err(e) if e.kind() == io::ErrorKind::AlreadyExists => {}
        Err(e) => return Err(e),
    }
    let md = fs::symlink_metadata(dir)?;
    if !md.is_dir() || md.uid() != rustix::process::getuid().as_raw() || md.mode() & 0o777 != 0o700
    {
        return Err(io::Error::new(
            io::ErrorKind::PermissionDenied,
            format!(
                "{} is not a private (0700) directory owned by the current user",
                dir.display()
            ),
        ));
    }
    Ok(())
}

/// `state_dir()`, verified when it is the /tmp fallback.
pub fn ensure_state_dir() -> io::Result<PathBuf> {
    let dir = state_dir();
    if dir == fallback_dir() {
        ensure_private_dir(&dir)?;
    }
    Ok(dir)
}

/// Why a mount that is `Owned::Covered` stays.
pub(crate) const COVERED: &str = "another file system is mounted over it";

fn file_for(dir: &Path, pid: u32) -> PathBuf {
    dir.join(format!("state-{pid}.json"))
}

impl StateFile {
    pub fn write(pid: u32, roots: &[PathBuf]) -> io::Result<()> {
        Self::write_in(&ensure_state_dir()?, pid, roots)
    }

    pub fn remove(pid: u32) {
        Self::remove_in(&state_dir(), pid)
    }

    pub fn write_in(dir: &Path, pid: u32, roots: &[PathBuf]) -> io::Result<()> {
        fs::create_dir_all(dir)?;
        let body = serde_json::to_vec(&StateFile {
            pid,
            roots: roots.to_vec(),
            source: Some(mount_source().to_string()),
            start_time: start_time(std::process::id()),
        })
        .map_err(io::Error::other)?;
        // Write then rename so a reader never sees half a file.
        let tmp = dir.join(format!(".state-{pid}.json.tmp"));
        fs::write(&tmp, body)?;
        fs::rename(&tmp, file_for(dir, pid))
    }

    pub fn remove_in(dir: &Path, pid: u32) {
        match fs::remove_file(file_for(dir, pid)) {
            Ok(()) => {}
            Err(e) if e.kind() == io::ErrorKind::NotFound => {}
            Err(e) => tracing::warn!(error = %e, "cannot remove the state file"),
        }
    }
}

fn unescape(field: &str) -> PathBuf {
    use std::os::unix::ffi::OsStringExt;
    let b = field.as_bytes();
    let mut out = Vec::with_capacity(b.len());
    let mut i = 0;
    while i < b.len() {
        if b[i] == b'\\'
            && i + 3 < b.len()
            && b[i + 1..i + 4].iter().all(|c| (b'0'..=b'7').contains(c))
        {
            let v = (b[i + 1] - b'0') as u32 * 64
                + (b[i + 2] - b'0') as u32 * 8
                + (b[i + 3] - b'0') as u32;
            out.push(v as u8);
            i += 4;
        } else {
            out.push(b[i]);
            i += 1;
        }
    }
    PathBuf::from(std::ffi::OsString::from_vec(out))
}

/// One line of `mountinfo`.
struct MountEntry<'a> {
    id: &'a str,
    parent: &'a str,
    point: PathBuf,
    source: &'a str,
    /// A mo2-vfs mount, of any process.
    vfs: bool,
}

fn parse_entries(text: &str) -> Vec<MountEntry<'_>> {
    text.lines()
        .filter_map(|line| {
            let (pre, post) = line.split_once(" - ")?;
            let mut post = post.split_whitespace();
            let (fstype, source) = (post.next()?, post.next().unwrap_or_default());
            let mut pre = pre.split_whitespace();
            Some(MountEntry {
                id: pre.next()?,
                parent: pre.next()?,
                point: pre.nth(2).map(unescape)?,
                source,
                // Unprivileged mounts go through fusermount3 and show the subtype
                // ("fuse.mo2-vfs"); as root fuser calls mount(2) itself, which shows plain
                // "fuse" with the filesystem name as the source.
                vfs: fstype == FSTYPE || (fstype == "fuse" && source == FSNAME),
            })
        })
        .collect()
}

/// Mount points of the `fuse.mo2-vfs` entries in a `mountinfo` text.
pub fn parse_mountinfo(text: &str) -> Vec<PathBuf> {
    parse_entries(text)
        .into_iter()
        .filter(|m| m.vfs)
        .map(|m| m.point)
        .collect()
}

/// `/proc/self/mountinfo`, empty when it cannot be read.
fn read_mountinfo() -> String {
    fs::read_to_string("/proc/self/mountinfo").unwrap_or_else(|e| {
        tracing::warn!(error = %e, "cannot read /proc/self/mountinfo");
        String::new()
    })
}

/// Mount points of every `fuse.mo2-vfs` mount of this mount namespace.
pub fn mounted_mo2_vfs() -> Vec<PathBuf> {
    parse_mountinfo(&read_mountinfo())
}

/// The mount source of the mounts of this process: "mo2-vfs-<pid>-<start time>". It tells
/// them from the mounts of other helpers on the same path, by reading `mountinfo` alone: a
/// stat would hang on the mount of a stopped helper, and device numbers and mount ids are
/// handed out again as soon as a mount is gone. As root it is plain "mo2-vfs", since there
/// the source is what tells a mo2-vfs mount from the other FUSE ones; every mo2-vfs mount
/// then counts as this process's.
pub fn mount_source() -> &'static str {
    static SOURCE: OnceLock<String> = OnceLock::new();
    SOURCE.get_or_init(|| {
        if rustix::process::geteuid().is_root() {
            return FSNAME.to_string();
        }
        let pid = std::process::id();
        format!("{FSNAME}-{pid}-{}", start_time(pid).unwrap_or(0))
    })
}

/// Where the mo2-vfs mount of a given owner is on a path.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Owned {
    /// Not mounted; the path may hold the mount of somebody else.
    No,
    /// Mounted, and what an unmount of the path takes down.
    Yes,
    /// Mounted, but under the mount of somebody else, which an unmount would take down.
    Covered,
}

fn owned_in(text: &str, path: &Path, source: Option<&str>) -> Owned {
    let here: Vec<MountEntry> = parse_entries(text)
        .into_iter()
        .filter(|m| m.point == path)
        .collect();
    let ours = |m: &MountEntry| m.vfs && source.is_none_or(|s| s == m.source);
    if !here.iter().any(ours) {
        Owned::No
    } else if source.is_none()
        // a mount made over another one on the same path has it as its parent
        || here
            .iter()
            .filter(|m| !here.iter().any(|o| o.parent == m.id))
            .all(ours)
    {
        Owned::Yes
    } else {
        Owned::Covered
    }
}

/// The mount with this `mount_source` on `path`; without a source, any mo2-vfs mount.
pub fn owned_mount(path: &Path, source: Option<&str>) -> Owned {
    owned_in(&read_mountinfo(), path, source)
}

/// Whether anything is mounted on `path`, without touching it.
pub(crate) fn is_mountpoint(path: &Path) -> bool {
    parse_entries(&read_mountinfo())
        .iter()
        .any(|m| m.point == path)
}

/// When the process started, in clock ticks since boot (field 22 of `/proc/<pid>/stat`).
fn start_time(pid: u32) -> Option<u64> {
    let stat = fs::read(format!("/proc/{pid}/stat")).ok()?;
    let stat = String::from_utf8_lossy(&stat);
    // the name (field 2) may hold spaces and parentheses
    let (_, rest) = stat.rsplit_once(')')?;
    rest.split_whitespace().nth(19)?.parse().ok()
}

/// Whether the process that wrote a state file is alive. A process with its pid that
/// started at another time is a different one; without both times, the pid decides.
fn pid_alive(pid: u32, started: Option<u64>) -> bool {
    let Some(p) = i32::try_from(pid).ok().and_then(Pid::from_raw) else {
        return false;
    };
    match test_kill_process(p) {
        Err(rustix::io::Errno::SRCH) => false,
        _ => match (started, start_time(pid)) {
            (Some(then), Some(now)) => then == now,
            _ => true,
        },
    }
}

pub fn cleanup_stale() -> Vec<(PathBuf, Result<(), String>)> {
    match ensure_state_dir() {
        Ok(d) => cleanup_stale_in(&d),
        Err(e) => {
            tracing::warn!(error = %e, "state directory unusable, no stale cleanup");
            Vec::new()
        }
    }
}

/// Unmounts the roots left by dead processes (state files whose process no longer exists).
/// Only mounts of that process are touched: a mount made since then on the same path, by
/// another helper, is in use. A state file is removed once every one of its roots was
/// handled.
pub fn cleanup_stale_in(dir: &Path) -> Vec<(PathBuf, Result<(), String>)> {
    let mut results = Vec::new();
    let Ok(entries) = fs::read_dir(dir) else {
        return results;
    };
    for entry in entries.flatten() {
        let name = entry.file_name();
        let name = name.to_string_lossy();
        if !(name.starts_with("state-") && name.ends_with(".json")) {
            continue;
        }
        let path = entry.path();
        let Ok(state) = fs::read(&path)
            .map_err(|e| e.to_string())
            .and_then(|b| serde_json::from_slice::<StateFile>(&b).map_err(|e| e.to_string()))
        else {
            tracing::warn!(file = %path.display(), "unreadable state file, leaving it");
            continue;
        };
        if pid_alive(state.pid, state.start_time) {
            continue;
        }
        let mut all_ok = true;
        for root in state.roots {
            let r = match owned_mount(&root, state.source.as_deref()) {
                Owned::Yes => unmount_path(&root),
                Owned::No => Ok(()),
                Owned::Covered => Err(COVERED.to_string()),
            };
            all_ok &= r.is_ok();
            results.push((root, r));
        }
        if all_ok {
            let _ = fs::remove_file(&path);
        }
    }
    results
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn mountinfo_parsing() {
        let text = "\
36 35 98:0 /mnt1 /mnt/with\\040space rw,noatime master:1 - fuse.mo2-vfs mo2-vfs rw,user_id=1000
37 35 0:41 / /other rw - tmpfs tmpfs rw
38 35 0:42 / /x/Data rw - fuse.sshfs host:/ rw
39 35 0:43 / /y/Saves rw shared:3 - fuse.mo2-vfs mo2-vfs rw
";
        assert_eq!(
            parse_mountinfo(text),
            vec![PathBuf::from("/mnt/with space"), PathBuf::from("/y/Saves")]
        );
    }

    #[test]
    fn mountinfo_parsing_root_form() {
        // fuser mounts with mount(2) when running as root: fstype "fuse", source "mo2-vfs"
        let text = "\
4598 3292 0:395 / /tmp/a\\040b rw,nosuid,nodev,relatime shared:2470 - fuse mo2-vfs rw,user_id=0,group_id=0,default_permissions
4599 3292 0:396 / /other rw - fuse sshfs rw
4600 3292 0:397 / /x rw - fuse mo2-vfsx rw
";
        assert_eq!(parse_mountinfo(text), vec![PathBuf::from("/tmp/a b")]);
    }

    #[test]
    fn owned_mounts() {
        let own = "mo2-vfs-10-500";
        let vfs = |id: u32, parent: u32, point: &str, source: &str| {
            format!("{id} {parent} 0:41 / {point} rw - fuse.mo2-vfs {source} rw\n")
        };
        let of = |text: &str, source| owned_in(text, Path::new("/g/Data"), source);
        let ours = vfs(40, 35, "/g/Data", own);
        // same device number and mount id: only the source differs
        let other = vfs(40, 35, "/g/Data", "mo2-vfs-10-900");
        assert_eq!(of(&ours, Some(own)), Owned::Yes);
        assert_eq!(of(&other, Some(own)), Owned::No);
        assert_eq!(of(&vfs(40, 35, "/g/Saves", own), Some(own)), Owned::No);
        assert_eq!(of("", Some(own)), Owned::No);
        // stacked, whatever the order of the lines
        let over = vfs(50, 40, "/g/Data", "mo2-vfs");
        let under = vfs(35, 30, "/g/Data", "mo2-vfs");
        for text in [format!("{ours}{over}"), format!("{over}{ours}")] {
            assert_eq!(of(&text, Some(own)), Owned::Covered);
        }
        for text in [format!("{ours}{under}"), format!("{under}{ours}")] {
            assert_eq!(of(&text, Some(own)), Owned::Yes);
        }
        let tmpfs = "50 40 0:42 / /g/Data rw - tmpfs tmpfs rw\n";
        assert_eq!(of(&format!("{ours}{tmpfs}"), Some(own)), Owned::Covered);
        // a state file of an older version: any mo2-vfs mount, as before
        assert_eq!(of(&other, None), Owned::Yes);
        assert_eq!(of(&format!("{ours}{tmpfs}"), None), Owned::Yes);
        assert_eq!(of(tmpfs, None), Owned::No);
    }

    #[test]
    fn state_file_roundtrip() {
        let d = tempfile::tempdir().unwrap();
        StateFile::write_in(d.path(), 7, &[PathBuf::from("/a")]).unwrap();
        let v: StateFile =
            serde_json::from_slice(&fs::read(d.path().join("state-7.json")).unwrap()).unwrap();
        assert_eq!(v.pid, 7);
        StateFile::remove_in(d.path(), 7);
        StateFile::remove_in(d.path(), 7);
        assert!(!d.path().join("state-7.json").exists());
    }

    #[test]
    fn private_dir_is_checked() {
        use std::os::unix::fs::PermissionsExt;
        let t = tempfile::tempdir().unwrap();
        let d = t.path().join("new");
        ensure_private_dir(&d).unwrap();
        assert_eq!(
            fs::metadata(&d).unwrap().permissions().mode() & 0o777,
            0o700
        );
        ensure_private_dir(&d).unwrap(); // existing and fine
        fs::set_permissions(&d, fs::Permissions::from_mode(0o777)).unwrap();
        assert!(ensure_private_dir(&d).is_err());
        let link = t.path().join("link");
        std::os::unix::fs::symlink(t.path(), &link).unwrap();
        assert!(ensure_private_dir(&link).is_err());
    }

    #[test]
    fn own_pid_is_alive_and_absurd_pid_is_not() {
        assert!(pid_alive(std::process::id(), None));
        assert!(!pid_alive(u32::MAX, None));
    }

    #[test]
    fn a_reused_pid_is_not_the_same_process() {
        let pid = std::process::id();
        let started = start_time(pid).unwrap();
        assert!(pid_alive(pid, Some(started)));
        assert!(!pid_alive(pid, Some(started + 1)));
    }
}
