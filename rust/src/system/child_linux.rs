// SPDX-License-Identifier: GPL-3.0-or-later
use std::io;
use std::os::fd::OwnedFd;
use std::os::unix::process::CommandExt;
use std::process::{Child, Command};

use rustix::process::{Pid, PidfdFlags, Signal, pidfd_open, pidfd_send_signal, set_parent_process_death_signal};

/// Refers to this very process, even after another one got its number.
pub struct Handle(OwnedFd);

pub fn prepare(command: &mut Command) {
    // SAFETY: only makes a system call, which is allowed between fork and exec.
    unsafe {
        // Plugins must not outlive the app, even if it crashes.
        command.pre_exec(|| Ok(set_parent_process_death_signal(Some(Signal::TERM))?));
    }
}

impl Handle {
    pub fn new(child: &Child) -> io::Result<Self> {
        Ok(Self(pidfd_open(Pid::from_child(child), PidfdFlags::empty())?))
    }

    /// Asks it to end. Both do nothing if it has ended already.
    pub fn ask(&self) {
        let _ = pidfd_send_signal(&self.0, Signal::TERM);
    }

    pub fn kill(&self) {
        let _ = pidfd_send_signal(&self.0, Signal::KILL);
    }
}
