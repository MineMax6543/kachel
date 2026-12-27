// SPDX-License-Identifier: GPL-3.0-or-later
//! Reaches a deck through the interfaces of Windows and macOS for such devices.

use std::collections::BTreeMap;
use std::ffi::CString;
use std::io;
use std::sync::{Mutex, MutexGuard, PoisonError};
use std::thread;
use std::time::Duration;

use hidapi::{HidApi, HidDevice, HidError};

use super::wake::Wake;
use crate::deck::{self, Model};

/// How long new pictures can have to wait for a key press that does not come.
const PATIENCE: Duration = Duration::from_millis(10);

/// The same for the whole app, because macOS allows no second one.
fn with_api<T>(ask: impl FnOnce(&mut HidApi) -> Result<T, HidError>) -> Result<T, HidError> {
    static API: Mutex<Option<HidApi>> = Mutex::new(None);
    let mut api = API.lock().unwrap_or_else(PoisonError::into_inner);
    if api.is_none() {
        HidApi::disable_device_discovery(); // find_nodes() does it, for less than everything
        *api = Some(HidApi::new()?);
    }
    api.as_mut().map_or(Err(HidError::InitializationError), ask)
}

fn failed(error: HidError) -> io::Error {
    io::Error::other(error.to_string())
}

/// Paths of all supported decks that are plugged in.
pub fn find_nodes() -> Vec<String> {
    let found = with_api(|api| {
        api.reset_devices()?;
        api.add_devices(deck::VENDOR, 0)?;
        // A deck can show up more than once.
        let mut nodes = BTreeMap::new();
        for device in api.device_list().filter(|device| deck::by_product(device.product_id()).is_some()) {
            nodes.entry((device.product_id(), device.serial_number().unwrap_or_default().to_owned())).or_insert_with(|| device.path().to_string_lossy().into_owned());
        }
        Ok(nodes.into_values().collect())
    });
    found.unwrap_or_default()
}

pub struct Line(Mutex<HidDevice>);

/// Returns the model and product ID as well.
pub fn open(node: &str) -> Result<(Line, &'static Model, u16), String> {
    let path = CString::new(node).map_err(|error| error.to_string())?;
    let opened = with_api(|api| {
        let product = api.device_list().find(|device| device.path() == path.as_c_str()).map_or(0, |device| device.product_id());
        Ok((api.open_path(&path)?, product))
    });
    let (device, product) = opened.map_err(|error| format!("Cannot open {node}: {error}"))?;
    let model = deck::by_product(product).ok_or_else(|| format!("{node} is no known deck"))?;
    Ok((Line(Mutex::new(device)), model, product))
}

impl Line {
    fn device(&self) -> MutexGuard<'_, HidDevice> {
        self.0.lock().unwrap_or_else(PoisonError::into_inner)
    }

    pub fn send_feature(&self, report: &mut [u8]) -> io::Result<()> {
        self.device().send_feature_report(report).map_err(failed)
    }

    /// The first byte of @p report says which one. Returns the length.
    pub fn read_feature(&self, report: &mut [u8]) -> io::Result<usize> {
        self.device().get_feature_report(report).map_err(failed)
    }

    pub fn write(&self, report: &[u8]) -> io::Result<()> {
        self.device().write(report).map(|_| ()).map_err(failed)
    }

    /// Waits for a report, but not if there is @p work, and never long. Returns the length of the report, which
    /// can be 0, and whether there is work. Fails if the device is gone.
    pub fn wait(&self, work: &Wake, report: &mut [u8]) -> io::Result<(usize, bool)> {
        let length = self.device().read_timeout(report, if work.is_set() { 0 } else { PATIENCE.as_millis() as i32 }).map_err(failed)?;
        thread::yield_now(); // somebody else may wait for the device
        Ok((length, work.is_set()))
    }
}

/// Name of another program that uses the deck. These systems do not tell.
pub fn user_of(_node: &str) -> String {
    String::new()
}
