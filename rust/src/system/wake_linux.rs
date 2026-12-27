// SPDX-License-Identifier: GPL-3.0-or-later
//! A signal from one thread to another that waits for file descriptors.

use std::io;
use std::os::fd::{AsFd, AsRawFd, BorrowedFd, OwnedFd};

use rustix::event::{EventfdFlags, eventfd};

pub struct Wake(OwnedFd);

impl Wake {
    pub fn new() -> io::Result<Self> {
        Ok(Self(eventfd(0, EventfdFlags::CLOEXEC | EventfdFlags::NONBLOCK)?))
    }

    pub fn set(&self) {
        // Can only fail if it has been set very often already.
        let _ = rustix::io::write(&self.0, &1_u64.to_ne_bytes());
    }

    pub fn clear(&self) {
        // Can only fail if it was not set.
        let _ = rustix::io::read(&self.0, &mut [0_u8; 8]);
    }

    pub fn raw(&self) -> i64 {
        self.0.as_raw_fd().into()
    }
}

impl AsFd for Wake {
    fn as_fd(&self) -> BorrowedFd<'_> {
        self.0.as_fd()
    }
}
