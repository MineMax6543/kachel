// SPDX-License-Identifier: GPL-3.0-or-later
use std::io;
use std::os::windows::io::{AsRawHandle, FromRawHandle, OwnedHandle};
use std::os::windows::process::CommandExt;
use std::process::{Child, Command};
use std::ptr;

use windows_sys::Win32::System::JobObjects::{
    AssignProcessToJobObject, CreateJobObjectW, JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE, JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK, JOBOBJECT_EXTENDED_LIMIT_INFORMATION,
    JobObjectExtendedLimitInformation, SetInformationJobObject, TerminateJobObject,
};
use windows_sys::Win32::System::Threading::CREATE_NO_WINDOW;

/// Windows ends everything in the job when the app is gone, even if it crashes. Apps that a plugin
/// starts are not in it.
pub struct Handle(OwnedHandle);

pub fn prepare(command: &mut Command) {
    command.creation_flags(CREATE_NO_WINDOW); // or plugins would open a terminal
}

impl Handle {
    pub fn new(child: &Child) -> io::Result<Self> {
        let check = |result: i32| if result == 0 { Err(io::Error::last_os_error()) } else { Ok(()) };
        // SAFETY: both pointers may be null, which stands for the defaults.
        let job = unsafe { CreateJobObjectW(ptr::null(), ptr::null()) };
        if job.is_null() {
            return Err(io::Error::last_os_error());
        }
        // SAFETY: the job was just made, and nobody else owns it.
        let job = unsafe { OwnedHandle::from_raw_handle(job.cast()) };
        let mut limits = JOBOBJECT_EXTENDED_LIMIT_INFORMATION::default();
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
        // SAFETY: both handles are open, and the size is the one of the structure.
        unsafe {
            check(SetInformationJobObject(job.as_raw_handle().cast(), JobObjectExtendedLimitInformation, (&raw const limits).cast(), size_of_val(&limits) as u32))?;
            check(AssignProcessToJobObject(job.as_raw_handle().cast(), child.as_raw_handle().cast()))?;
        }
        Ok(Self(job))
    }

    /// There is no way to ask a program without a window. Plugins quit when their connection closes.
    pub fn ask(&self) {}

    pub fn kill(&self) {
        // SAFETY: the job is open.
        unsafe { TerminateJobObject(self.0.as_raw_handle().cast(), 1) };
    }
}
