// SPDX-License-Identifier: GPL-3.0-or-later
//! Detect child jobs independently of terminal output (including silent and
//! background jobs). A prompt redraw alone must not trigger a close warning.
use alacritty_terminal::tty;
use std::path::PathBuf;

#[cfg(unix)]
pub fn shell() -> Option<PathBuf> {
    // None lets the PTY resolve the login shell from the account database.
    std::env::var_os("SHELL")
        .map(PathBuf::from)
        .filter(|p| p.is_absolute() && p.is_file())
}

#[cfg(windows)]
pub fn shell() -> Option<PathBuf> {
    // ConPTY has no Windows Terminal profile. Respect a native SHELL override,
    // then the Windows command interpreter. Never search the project for it.
    ["SHELL", "ComSpec"]
        .into_iter()
        .filter_map(std::env::var_os)
        .map(PathBuf::from)
        .find(|p| p.is_absolute() && p.is_file())
        .or_else(|| Some(PathBuf::from(std::env::var_os("SystemRoot")?).join("System32/cmd.exe")))
}

#[cfg(unix)]
pub fn pid(pty: &tty::Pty) -> u32 {
    pty.child().id()
}

#[cfg(windows)]
pub fn pid(pty: &tty::Pty) -> u32 {
    pty.child_watcher().pid().map_or(0, |id| id.get())
}

#[cfg(unix)]
pub fn executable(pid: u32) -> Option<PathBuf> {
    std::fs::read_link(format!("/proc/{pid}/exe")).ok()
}

#[cfg(unix)]
pub fn busy(pid: u32, initial: &std::path::Path) -> bool {
    let children = format!("/proc/{pid}/task/{pid}/children");
    std::fs::read_to_string(children).map_or_else(|_| has_children(pid), |s| !s.trim().is_empty())
        || executable(pid).is_some_and(|path| path != initial)
}

// Some Linux kernels omit task/*/children (CONFIG_CHECKPOINT_RESTORE).
// In that case check the parent field instead, including for background jobs.
#[cfg(unix)]
fn has_children(pid: u32) -> bool {
    let Ok(entries) = std::fs::read_dir("/proc") else {
        return true;
    };
    entries.flatten().any(|entry| {
        if entry.file_name().to_string_lossy().parse::<u32>().is_err() {
            return false;
        }
        let Ok(stat) = std::fs::read_to_string(entry.path().join("stat")) else {
            return false;
        };
        stat.rsplit_once(')')
            .and_then(|(_, fields)| fields.split_whitespace().nth(1))
            .and_then(|parent| parent.parse::<u32>().ok())
            == Some(pid)
    })
}

#[cfg(windows)]
pub fn busy(pid: u32, _: &std::path::Path) -> bool {
    use windows_sys::Win32::{
        Foundation::{CloseHandle, INVALID_HANDLE_VALUE},
        System::Diagnostics::ToolHelp::{
            CreateToolhelp32Snapshot, Process32FirstW, Process32NextW, PROCESSENTRY32W,
            TH32CS_SNAPPROCESS,
        },
    };
    // Read-only snapshot. The structure is initialized per ToolHelp's ABI
    // and the snapshot is closed even on a partial enumeration.
    unsafe {
        let snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if snapshot == INVALID_HANDLE_VALUE || pid == 0 {
            if snapshot != INVALID_HANDLE_VALUE {
                CloseHandle(snapshot);
            }
            return true;
        }
        let mut entry: PROCESSENTRY32W = std::mem::zeroed();
        entry.dwSize = std::mem::size_of_val(&entry) as u32;
        let mut more = Process32FirstW(snapshot, &mut entry);
        while more != 0 && entry.th32ParentProcessID != pid {
            more = Process32NextW(snapshot, &mut entry);
        }
        CloseHandle(snapshot);
        more != 0
    }
}
