// SPDX-License-Identifier: GPL-3.0-or-later
use std::io;
use std::process::{Child, Command};

use rustix::process::{Pid, Signal, kill_process};

/// Nothing here ends a plugin if the app crashes, but it loses its connection, and then plugins quit.
pub struct Handle(Pid);

pub fn prepare(_command: &mut Command) {}

impl Handle {
    pub fn new(child: &Child) -> io::Result<Self> {
        Ok(Self(Pid::from_child(child)))
    }

    /// Asks it to end. Neither is called once it has ended.
    pub fn ask(&self) {
        let _ = kill_process(self.0, Signal::TERM);
    }

    pub fn kill(&self) {
        let _ = kill_process(self.0, Signal::KILL);
    }
}
