// SPDX-License-Identifier: GPL-3.0-or-later
//! A signal from one thread to another. Qt can wait for nothing but sockets on Windows, so this is
//! one that talks to itself.

use std::io;
use std::net::{Ipv4Addr, UdpSocket};

pub struct Wake(UdpSocket);

impl Wake {
    pub fn new() -> io::Result<Self> {
        let socket = UdpSocket::bind((Ipv4Addr::LOCALHOST, 0))?;
        socket.connect(socket.local_addr()?)?; // now it hears nobody else
        socket.set_nonblocking(true)?;
        Ok(Self(socket))
    }

    pub fn set(&self) {
        // Can only fail if it has been set very often already.
        let _ = self.0.send(&[1]);
    }

    pub fn clear(&self) {
        while self.0.recv(&mut [0; 1]).is_ok() {}
    }

    /// Whether it was set and not cleared since.
    pub fn is_set(&self) -> bool {
        self.0.peek(&mut [0; 1]).is_ok()
    }

    pub fn raw(&self) -> i64 {
        #[cfg(windows)]
        return std::os::windows::io::AsRawSocket::as_raw_socket(&self.0) as i64;
        #[cfg(unix)]
        return std::os::fd::AsRawFd::as_raw_fd(&self.0).into();
    }
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used)]
    use super::*;

    #[test]
    fn sets_and_clears() {
        let wake = Wake::new().unwrap();
        assert!(!wake.is_set());
        wake.set();
        wake.set();
        std::thread::sleep(std::time::Duration::from_millis(20));
        assert!(wake.is_set());
        wake.clear();
        assert!(!wake.is_set());
    }
}
