// SPDX-License-Identifier: GPL-3.0-or-later
//! Notices when apps start and quit, for plugins that want to know.

use std::collections::BTreeSet;
#[cfg(target_os = "linux")]
use std::{fs, path::Path};
use std::time::Duration;

use crate::server::{News, Reporter};

const INTERVAL: Duration = Duration::from_secs(2);

/// The name of a program without its folder and the ending that it has on Windows.
fn plain(name: &str) -> String {
    let name = name.rsplit(['/', '\\']).next().unwrap_or(name).trim().to_lowercase();
    name.strip_suffix(".exe").map(str::to_owned).unwrap_or(name)
}

/// The names of all running programs. @p root is /proc, except in tests.
#[cfg(target_os = "linux")]
fn running(root: &Path) -> BTreeSet<String> {
    let mut names = BTreeSet::new();
    let processes = fs::read_dir(root).into_iter().flatten().flatten().filter(|entry| entry.file_name().to_string_lossy().bytes().all(|c| c.is_ascii_digit()));
    for process in processes.map(|entry| entry.path()) {
        // Each can be missing or misleading: the first is cut to 15 letters, the second names the
        // interpreter of a script or Wine, and the third is whatever the program likes.
        if let Ok(name) = fs::read(process.join("comm")) {
            names.insert(plain(&String::from_utf8_lossy(&name)));
        }
        if let Ok(program) = fs::read_link(process.join("exe")) {
            names.insert(plain(&program.to_string_lossy()));
        }
        if let Ok(line) = fs::read(process.join("cmdline")) {
            let program = line.split(|byte| *byte == 0).next().unwrap_or_default();
            names.insert(plain(&String::from_utf8_lossy(program)));
        }
    }
    names
}

#[cfg(target_os = "linux")]
fn running_now() -> BTreeSet<String> {
    running(Path::new("/proc"))
}

#[cfg(not(target_os = "linux"))]
fn running_now() -> BTreeSet<String> {
    use sysinfo::{ProcessRefreshKind, ProcessesToUpdate, System};
    let mut system = System::new();
    system.refresh_processes_specifics(ProcessesToUpdate::All, true, ProcessRefreshKind::nothing());
    system.processes().values().map(|process| plain(&process.name().to_string_lossy())).collect()
}

/// Which of the @p wanted programs are among @p names, spelled the same way.
fn find(wanted: &BTreeSet<String>, names: &BTreeSet<String>) -> BTreeSet<String> {
    wanted.iter().filter(|name| names.contains(&plain(name))).cloned().collect()
}

/// Reports which of the @p wanted programs are running, now and with every change.
pub async fn watch(wanted: BTreeSet<String>, reporter: Reporter) {
    let mut last = None;
    loop {
        let names = wanted.clone();
        let found = tokio::task::spawn_blocking(move || find(&names, &running_now())).await.unwrap_or_default();
        if last.as_ref() != Some(&found) {
            last = Some(found.clone());
            reporter.report(News::Apps(found)).await;
        }
        tokio::time::sleep(INTERVAL).await;
    }
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used)]
    use super::*;

    #[test]
    fn finds_itself() {
        let own = std::env::current_exe().unwrap().to_string_lossy().into_owned();
        assert_eq!(find(&[own.clone(), "nobody".to_owned()].into(), &running_now()), [own].into());
    }

    #[cfg(target_os = "linux")]
    #[test]
    fn names() {
        let dir = tempfile::tempdir().unwrap();
        let add = |id: &str, comm: &str, line: &[u8], exe: &str| {
            let folder = dir.path().join(id);
            fs::create_dir(&folder).unwrap();
            fs::write(folder.join("comm"), comm).unwrap();
            fs::write(folder.join("cmdline"), line).unwrap();
            std::os::unix::fs::symlink(exe, folder.join("exe")).unwrap();
        };
        add("1", "obs\n", b"/usr/bin/obs\0--x\0", "/usr/bin/obs");
        add("20", "a-very-long-nam\n", b"python\0", "/opt/a-very-long-name-indeed");
        add("3", "Game.exe\n", b"C:\\Games\\My Game.exe\0", "/usr/bin/wine64");
        fs::create_dir(dir.path().join("self")).unwrap();
        fs::write(dir.path().join("self/comm"), "nobody").unwrap();
        let wanted = ["OBS.exe", "a-very-long-name-indeed", "my game.exe", "nobody", "com.example.app", "/usr/bin/obs"].map(str::to_owned).into();
        let found: Vec<String> = find(&wanted, &running(dir.path())).into_iter().collect();
        assert_eq!(found, ["/usr/bin/obs", "OBS.exe", "a-very-long-name-indeed", "my game.exe"]);
    }
}
