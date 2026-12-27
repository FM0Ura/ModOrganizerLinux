//! Ends another `mo2-vfs` that stopped answering (`--kill-helper`): the application may
//! only reach it through a client in a container, whose end the stopped helper never
//! notices.

use rustix::io::Errno;
use rustix::process::{Pid, PidfdFlags, Signal, pidfd_open, pidfd_send_signal};
use std::fs;
use std::time::{Duration, Instant};

/// The state and the start time (clock ticks since the boot, field 22) of a
/// `/proc/<pid>/stat` line; the command name may contain spaces and parentheses.
fn parse_stat(stat: &str) -> Option<(char, u64)> {
    let mut fields = stat[stat.rfind(')')? + 1..].split_ascii_whitespace();
    let state = fields.next()?.chars().next()?;
    Some((state, fields.nth(18)?.parse().ok()?))
}

/// The start time of a process that has not ended (a zombie has).
fn running_since(pid: i32) -> Option<u64> {
    let stat = fs::read_to_string(format!("/proc/{pid}/stat")).ok()?;
    parse_stat(&stat).and_then(|(state, start)| (state != 'Z').then_some(start))
}

/// When this process started; with its pid, no other process of this boot has the same.
pub fn own_start_time() -> u64 {
    running_since(std::process::id() as i32).unwrap_or(0)
}

/// Sends SIGKILL to the `mo2-vfs` process `pid` that started at `start_time` and waits
/// until it ended. `Ok(false)` when that process is already gone (its pid may be another
/// process now, which is left alone).
pub fn kill(pid: i32, start_time: u64, timeout: Duration) -> Result<bool, String> {
    // checked first: from_raw() panics on a negative number in debug builds
    let raw = (pid > 1 && pid != std::process::id() as i32)
        .then(|| Pid::from_raw(pid))
        .flatten()
        .ok_or_else(|| format!("invalid pid {pid}"))?;
    // opened before the checks: the signal goes to the process that was checked, even if
    // it ends meanwhile and its pid is used again
    let fd = match pidfd_open(raw, PidfdFlags::empty()) {
        Ok(fd) => fd,
        Err(Errno::SRCH) => return Ok(false),
        Err(e) => return Err(format!("cannot open process {pid}: {e}")),
    };
    if running_since(pid) != Some(start_time) {
        return Ok(false);
    }
    let name = |p: &str| fs::read_to_string(format!("/proc/{p}/comm")).ok();
    if name(&pid.to_string()) != name("self") {
        return Err(format!("process {pid} is not mo2-vfs"));
    }
    match pidfd_send_signal(&fd, Signal::KILL) {
        Ok(()) => {}
        Err(Errno::SRCH) => return Ok(false),
        Err(e) => return Err(format!("cannot signal process {pid}: {e}")),
    }
    let deadline = Instant::now() + timeout;
    while running_since(pid) == Some(start_time) {
        if Instant::now() > deadline {
            return Err(format!("process {pid} did not end after SIGKILL"));
        }
        std::thread::sleep(Duration::from_millis(10));
    }
    Ok(true)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_hostile_command_names() {
        let tail = "1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 4242 20";
        assert_eq!(
            parse_stat(&format!("7 (a) Z 1) S {tail}")),
            Some(('S', 4242))
        );
        assert_eq!(parse_stat("7 (x) S 1"), None);
        assert_eq!(parse_stat("garbage"), None);
    }

    #[test]
    fn only_the_exact_process_is_signalled() {
        let mut child = std::process::Command::new("sleep")
            .arg("60")
            .spawn()
            .unwrap();
        let pid = child.id() as i32;
        let start = running_since(pid).unwrap();
        let limit = Duration::from_secs(1);
        // the pid of a process that started at another time
        assert_eq!(kill(pid, start + 1, limit), Ok(false));
        // the right time, but not a mo2-vfs
        assert!(kill(pid, start, limit).is_err());
        // never a process group, everything, init or itself
        for bad in [0, -1, -pid, 1, std::process::id() as i32] {
            assert!(kill(bad, start, limit).is_err(), "{bad}");
        }
        assert!(child.try_wait().unwrap().is_none());
        child.kill().unwrap();
        child.wait().unwrap();
        assert_eq!(kill(pid, start, limit), Ok(false));
    }
}
