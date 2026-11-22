use portable_pty::{native_pty_system, Child, CommandBuilder, MasterPty, PtySize};
use std::{
    io::{Read, Write},
    path::Path,
    sync::mpsc::{self, Receiver, Sender},
    thread,
};

pub struct Session {
    pub output: Receiver<Vec<u8>>,
    pub input: Sender<Vec<u8>>,
    #[cfg(windows)]
    job: super::win_job::Job, // Stop job members before dropping the ConPTY handle.
    pub master: Box<dyn MasterPty + Send>,
    child: Option<Box<dyn Child + Send + Sync>>,
    #[cfg(unix)]
    shell_image: Option<std::path::PathBuf>,
}

impl Session {
    pub fn start(dir: &Path) -> Result<(Self, String), String> {
        if !dir.is_dir() {
            return Err(dir.display().to_string());
        }
        let shell = CommandBuilder::new_default_prog().get_shell();
        let mut command = CommandBuilder::new(&shell);
        #[cfg(target_os = "linux")]
        for key in [
            "GIO_EXTRA_MODULES",
            "SSL_CERT_FILE",
            "LD_LIBRARY_PATH",
            "XDG_DATA_DIRS",
            "GSETTINGS_SCHEMA_DIR",
        ] {
            let backup = format!("LEDITOR_HOST_{key}");
            if let Some(saved) = std::env::var_os(&backup) {
                command.env_remove(&backup);
                // The private runtime launcher prefixes a set value with "=".
                if let Some(value) = saved.as_encoded_bytes().strip_prefix(b"=") {
                    use std::os::unix::ffi::OsStrExt;
                    command.env(key, std::ffi::OsStr::from_bytes(value));
                } else {
                    command.env_remove(key);
                }
            }
        }
        command.cwd(dir);
        command.env("TERM", "xterm-256color");
        command.env("COLORTERM", "truecolor");
        let size = PtySize {
            rows: 24,
            cols: 80,
            pixel_width: 0,
            pixel_height: 0,
        };
        let pair = native_pty_system()
            .openpty(size)
            .map_err(|e| e.to_string())?;
        let mut reader = pair.master.try_clone_reader().map_err(|e| e.to_string())?;
        let mut writer = pair.master.take_writer().map_err(|e| e.to_string())?;
        let child = pair
            .slave
            .spawn_command(command)
            .map_err(|e| e.to_string())?;
        #[cfg(windows)]
        let job = {
            let mut child = child;
            let job = child
                .as_raw_handle()
                .ok_or_else(|| std::io::Error::other("Shell process handle unavailable"))
                .and_then(super::win_job::Job::new);
            match job {
                Ok(job) => (child, job),
                Err(e) => {
                    let _ = child.kill();
                    let _ = child.wait();
                    return Err(e.to_string());
                }
            }
        };
        #[cfg(windows)]
        let (child, job) = job;
        let (send, output) = mpsc::sync_channel(32);
        thread::spawn(move || {
            let mut bytes = [0; 8192];
            loop {
                match reader.read(&mut bytes) {
                    Ok(0) => break,
                    Ok(n) => {
                        if send.send(bytes[..n].to_vec()).is_err() {
                            break;
                        }
                    }
                    Err(e) if e.kind() == std::io::ErrorKind::Interrupted => continue,
                    Err(_) => break,
                }
            }
        });
        let (input, receive) = mpsc::channel::<Vec<u8>>();
        thread::spawn(move || {
            for bytes in receive {
                if writer
                    .write_all(&bytes)
                    .and_then(|_| writer.flush())
                    .is_err()
                {
                    break;
                }
            }
        });
        let name = Path::new(&shell)
            .file_stem()
            .unwrap_or_default()
            .to_string_lossy()
            .into_owned();
        Ok((
            Self {
                child: Some(child),
                master: pair.master,
                input,
                output,
                #[cfg(windows)]
                job,
                #[cfg(unix)]
                shell_image: std::fs::canonicalize(shell).ok(),
            },
            name,
        ))
    }
    pub fn exited(&mut self) -> bool {
        self.child
            .as_mut()
            .is_none_or(|c| matches!(c.try_wait(), Ok(Some(_))))
    }
    pub fn busy(&self) -> bool {
        #[cfg(windows)]
        {
            self.job.busy()
        }
        #[cfg(unix)]
        {
            let Some(pid) = self.child.as_ref().and_then(|c| c.process_id()) else {
                return true;
            };
            if self
                .master
                .process_group_leader()
                .is_some_and(|fg| fg > 0 && fg as u32 != pid)
            {
                return true;
            }
            // Background jobs share the terminal but do not own its foreground group.
            let children = std::fs::read_to_string(format!("/proc/{pid}/task/{pid}/children"));
            children.is_ok_and(|v| !v.trim().is_empty())
                || self.shell_image.as_ref().is_some_and(|shell| {
                    std::fs::read_link(format!("/proc/{pid}/exe")).is_ok_and(|exe| &exe != shell)
                })
        }
    }
}
impl Drop for Session {
    fn drop(&mut self) {
        if let Some(mut child) = self.child.take() {
            if matches!(child.try_wait(), Ok(Some(_))) {
                return;
            }
            #[cfg(unix)]
            if let Some(group) = self
                .master
                .process_group_leader()
                .and_then(rustix::process::Pid::from_raw)
            {
                let _ = rustix::process::kill_process_group(group, rustix::process::Signal::HUP);
            }
            thread::spawn(move || {
                let _ = child.kill();
                let _ = child.wait();
            });
        }
    }
}
