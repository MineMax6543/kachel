// SPDX-License-Identifier: GPL-3.0-or-later
//! Runs the program of a plugin. HTML plugins run in a small browser of their own.

use std::env;
use std::fs::File;
use std::io::{self, Read};
use std::path::{Path, PathBuf};
use std::process::{Child, Command, Stdio};
use std::sync::{Arc, Condvar, Mutex, OnceLock, PoisonError, mpsc};
use std::thread;
use std::time::Duration;

use crate::files;
use crate::manifest::{Manifest, PluginKind};
use crate::server::{News, Reporter};
use crate::system::child::{self, Handle};

pub const REGISTER_EVENT: &str = "registerPlugin";

/// How long a plugin gets to end by itself.
const STOP_TIMEOUT: Duration = Duration::from_millis(1500);
/// Children of the plugin may keep its output open after it has ended.
const LAST_OUTPUT_TIMEOUT: Duration = Duration::from_millis(200);

pub enum StartError {
    /// Node.js is not installed.
    NoNode,
    Other(String),
}

/// What a plugin is told when it starts.
pub struct Launch<'a> {
    pub folder: &'a str,
    pub manifest: &'a Manifest,
    pub port: u16,
    /// The ID the plugin registers with.
    pub id: &'a str,
    pub info: String,
    /// The program that runs HTML plugins.
    pub web_host: &'a str,
}

impl Launch<'_> {
    fn code(&self) -> String {
        files::clean(&format!("{}/{}", self.folder, self.manifest.code_path))
    }

    pub fn arguments(&self) -> Vec<String> {
        let mut arguments = match self.manifest.kind {
            // Nodejs.Debug is ignored on purpose: it would open a debugger port for every plugin.
            PluginKind::Node => {
                let mut options = vec!["--enable-source-maps".to_owned(), "--no-global-search-paths".to_owned()];
                options.extend(option_for_websocket(&node_version()).map(str::to_owned));
                options.push(self.code());
                options
            }
            PluginKind::Html => vec![self.manifest.uuid.clone(), self.code()],
            _ => Vec::new(),
        };
        for (name, value) in [("-port", self.port.to_string().as_str()), ("-pluginUUID", self.id), ("-registerEvent", REGISTER_EVENT), ("-info", &self.info)] {
            arguments.extend([name.to_owned(), value.to_owned()]);
        }
        arguments
    }

    fn program(&self) -> Result<String, StartError> {
        match self.manifest.kind {
            PluginKind::Node => find_node().map(|path| files::text(&path)).ok_or(StartError::NoNode),
            PluginKind::Html => Ok(self.web_host.to_owned()),
            _ => {
                // Zip files made on Windows lose the executable bit.
                let program = self.code();
                if let Ok(file) = File::open(&program) {
                    let _ = files::make_executable(&file); // starting it tells
                }
                Ok(program)
            }
        }
    }
}

#[derive(Default)]
struct End {
    reached: Mutex<bool>,
    changed: Condvar,
}

impl End {
    fn reach(&self) {
        *self.reached.lock().unwrap_or_else(PoisonError::into_inner) = true;
        self.changed.notify_all();
    }

    /// Returns whether the process has ended.
    fn wait(&self, time: Duration) -> bool {
        let reached = self.reached.lock().unwrap_or_else(PoisonError::into_inner);
        *self.changed.wait_timeout_while(reached, time, |reached| !*reached).unwrap_or_else(PoisonError::into_inner).0
    }
}

pub struct Process {
    handle: Arc<Handle>,
    end: Arc<End>,
    stopping: bool,
}

/// Passes on everything that comes, until all writers are gone.
fn read_output(mut output: impl Read, id: &str, reporter: &Reporter) {
    let mut buffer = vec![0; 16 * 1024];
    loop {
        match output.read(&mut buffer) {
            Ok(0) => return,
            Ok(length) => reporter.send_blocking(News::Output(id.to_owned(), buffer.get(..length).unwrap_or_default().to_vec())),
            Err(error) if error.kind() == io::ErrorKind::Interrupted => {}
            Err(_) => return,
        }
    }
}

impl Process {
    /// Reports output and the end under the ID of @p launch.
    pub fn start(launch: &Launch, reporter: Reporter) -> Result<Self, StartError> {
        let program = launch.program()?;
        let failed = |error: io::Error| StartError::Other(format!("{program}: {error}"));
        let (output, input) = io::pipe().map_err(failed)?;
        let mut command = Command::new(&program);
        command
            .args(launch.arguments())
            // Elgato's SDK finds manifest.json, translations and its log folder through this.
            .current_dir(Path::new(launch.folder))
            .stdin(Stdio::null())
            .stdout(input.try_clone().map_err(failed)?)
            .stderr(input);
        child::prepare(&mut command);
        let mut child = command.spawn().map_err(failed)?;
        drop(command); // or its copies of the pipe would keep the output open
        let handle = match Handle::new(&child) {
            Ok(handle) => Arc::new(handle),
            Err(error) => {
                let _ = child.kill();
                let _ = child.wait();
                return Err(failed(error));
            }
        };

        let end = Arc::new(End::default());
        let (reached, id) = (Arc::clone(&end), launch.id.to_owned());
        thread::spawn(move || Self::watch(child, output, &id, &reporter, &reached));
        Ok(Self { handle, end, stopping: false })
    }

    fn watch(mut child: Child, output: impl Read + Send + 'static, id: &str, reporter: &Reporter, end: &End) {
        let (done, finished) = mpsc::channel::<()>();
        let (name, to) = (id.to_owned(), reporter.clone());
        thread::spawn(move || {
            read_output(output, &name, &to);
            drop(done);
        });
        let status = child.wait();
        end.reach();
        let _ = finished.recv_timeout(LAST_OUTPUT_TIMEOUT); // what it said last comes before its end
        reporter.send_blocking(News::Finished(id.to_owned(), !status.is_ok_and(|status| status.success())));
    }

    /// Asks the plugin to end and kills it a moment later if it does not.
    pub fn request_stop(&mut self) {
        if std::mem::replace(&mut self.stopping, true) {
            return;
        }
        if !self.end.wait(Duration::ZERO) {
            self.handle.ask();
        }
        let (handle, end) = (Arc::clone(&self.handle), Arc::clone(&self.end));
        thread::spawn(move || {
            if !end.wait(STOP_TIMEOUT) {
                handle.kill();
            }
        });
    }
}

impl Drop for Process {
    /// Stops the plugin and waits until it is gone.
    fn drop(&mut self) {
        self.request_stop();
        self.end.wait(STOP_TIMEOUT + Duration::from_secs(1));
    }
}

/// Newer versions than 21 have `WebSocket` by themselves, which plugins without dependencies need.
/// Older ones, such as in Debian 13, only have it if asked.
fn option_for_websocket(version: &str) -> Option<&'static str> {
    let mut numbers = version.split('.').map_while(|number| number.parse::<u32>().ok());
    let version = (numbers.next()?, numbers.next()?);
    ((20, 10)..(22, 0)).contains(&version).then_some("--experimental-websocket")
}

/// The package for systems with an old Node.js brings its own, next to the folder of the app.
fn find_node() -> Option<PathBuf> {
    let own = env::current_exe().ok()?.parent()?.join(format!("../libexec/kachel-node{}", env::consts::EXE_SUFFIX));
    if own.is_file() { Some(own) } else { files::find_program("node") }
}

/// Version of the installed Node.js, or an empty string.
pub fn node_version() -> String {
    static VERSION: OnceLock<String> = OnceLock::new();
    let ask = || {
        let output = Command::new(find_node()?).arg("--version").stdin(Stdio::null()).stderr(Stdio::null()).output().ok()?;
        Some(String::from_utf8_lossy(&output.stdout).trim().trim_start_matches('v').to_owned())
    };
    VERSION.get_or_init(|| ask().unwrap_or_default()).clone()
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used)]
    use super::*;
    use crate::server::Inbox;
    use std::fs;
    use std::time::Instant;

    #[test]
    fn websocket_of_older_versions() {
        for (version, needed) in [("18.19.1", false), ("20.9.0", false), ("20.19.2", true), ("21.0.0", true), ("22.0.0", false), ("26.15.0", false), ("", false), ("x", false)] {
            assert_eq!(option_for_websocket(version).is_some(), needed, "{version}");
        }
    }

    /// Runs @p script as a plugin.
    fn start(folder: &Path, script: &str) -> (Process, Inbox) {
        let (name, start) = if cfg!(windows) { ("run.cmd", "@echo off\r\n") } else { ("run", "#!/bin/sh\n") };
        fs::write(folder.join(name), format!("{start}{script}")).unwrap(); // not executable
        let manifest = Manifest { kind: PluginKind::Native, code_path: name.into(), ..Manifest::default() };
        let (reporter, inbox) = Inbox::new().unwrap();
        let folder = files::text(folder);
        let launch = Launch { folder: &folder, manifest: &manifest, port: 1234, id: "ID", info: "{}".into(), web_host: "" };
        let process = Process::start(&launch, reporter);
        assert!(process.is_ok());
        (process.ok().unwrap(), inbox)
    }

    /// Everything the plugin writes, and whether it crashed.
    fn finish(inbox: &mut Inbox) -> (String, bool) {
        let (mut text, start) = (Vec::new(), Instant::now());
        while start.elapsed() < Duration::from_secs(10) {
            match inbox.take() {
                Some(News::Output(_, output)) => text.extend(output),
                Some(News::Finished(id, crashed)) => {
                    assert_eq!(id, "ID");
                    return (String::from_utf8(text).unwrap(), crashed);
                }
                _ => thread::sleep(Duration::from_millis(2)),
            }
        }
        panic!("still running");
    }

    #[cfg(unix)]
    #[test]
    fn reports_output_and_end() {
        let dir = tempfile::tempdir().unwrap();
        let (_process, mut inbox) = start(dir.path(), "pwd; echo $* >&2; exit 3");
        let folder = fs::canonicalize(dir.path()).unwrap();
        assert_eq!(finish(&mut inbox), (format!("{}\n-port 1234 -pluginUUID ID -registerEvent registerPlugin -info {{}}\n", files::text(&folder)), true));
        let (_process, mut inbox) = start(dir.path(), "sleep 5 & exit 0"); // keeps the output open
        assert_eq!(finish(&mut inbox), (String::new(), false));
    }

    #[cfg(unix)]
    #[test]
    fn stops() {
        let dir = tempfile::tempdir().unwrap();
        let (mut process, mut inbox) = start(dir.path(), "exec sleep 60");
        let begin = Instant::now();
        process.request_stop();
        finish(&mut inbox);
        assert!(begin.elapsed() < STOP_TIMEOUT);

        // Ignores the request, so it has to be killed.
        let (process, mut inbox) = start(dir.path(), "trap '' TERM; echo ready; while :; do sleep 0.05; done");
        while !matches!(inbox.take(), Some(News::Output(..))) {
            thread::sleep(Duration::from_millis(2));
        }
        let begin = Instant::now();
        drop(process);
        assert!(begin.elapsed() >= STOP_TIMEOUT);
        finish(&mut inbox);
    }

    #[cfg(windows)]
    #[test]
    fn runs_and_ends_on_windows() {
        let dir = tempfile::tempdir().unwrap();
        let (_process, mut inbox) = start(dir.path(), "echo %2 %4\r\nexit 3");
        assert_eq!(finish(&mut inbox), ("1234 ID\r\n".to_owned(), true));
        let (_process, mut inbox) = start(dir.path(), "exit 0");
        assert_eq!(finish(&mut inbox), (String::new(), false));

        // Never ends by itself.
        let (process, mut inbox) = start(dir.path(), "echo ready\r\n:again\r\ngoto again");
        while !matches!(inbox.take(), Some(News::Output(..))) {
            thread::sleep(Duration::from_millis(2));
        }
        let begin = Instant::now();
        drop(process);
        assert!((STOP_TIMEOUT..STOP_TIMEOUT + Duration::from_secs(1)).contains(&begin.elapsed()));
        finish(&mut inbox);
    }

    #[test]
    fn tells_why_it_cannot_start() {
        let dir = tempfile::tempdir().unwrap();
        let manifest = Manifest { kind: PluginKind::Native, code_path: "missing".into(), ..Manifest::default() };
        let (reporter, _inbox) = Inbox::new().unwrap();
        let folder = files::text(dir.path());
        let launch = Launch { folder: &folder, manifest: &manifest, port: 1, id: "ID", info: String::new(), web_host: "" };
        assert!(matches!(Process::start(&launch, reporter), Err(StartError::Other(detail)) if detail.contains("missing")));
    }
}
