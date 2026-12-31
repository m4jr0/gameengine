// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

use crate::scene::Editor;
use std::{
    env, fs,
    io::{self, Read, Seek, SeekFrom},
    path::{Path, PathBuf},
    process::{Child, Command, Stdio},
    time::{Duration, Instant},
};
use tempfile::TempDir;

pub const CLIENT: &str = "comet_scene_preview";
const COOKER: &str = "comet_assetc";
const COOK_TIMEOUT: Duration = Duration::from_secs(300);
const START_TIMEOUT: Duration = Duration::from_secs(90);

fn executable(dir: &Path, name: &str) -> io::Result<PathBuf> {
    let path = dir.join(format!("{name}{}", env::consts::EXE_SUFFIX));
    if !path.is_file() {
        return Err(io::Error::other(format!(
            "Missing {}. Configure with -DCOMET_SCENE_PREVIEW=ON and build target {name}. Check COMET_BUILD_DIR.",
            path.display()
        )));
    }
    path.canonicalize()
}

fn tail(path: &Path) -> io::Result<String> {
    const LIMIT: u64 = 8192;
    let mut file = fs::File::open(path)?;
    let len = file.metadata()?.len();
    file.seek(SeekFrom::Start(len.saturating_sub(LIMIT)))?;
    let mut bytes = Vec::new();
    file.take(LIMIT).read_to_end(&mut bytes)?;
    // Remove the logger's ANSI colour sequences for the egui panel.
    let mut escape = false;
    Ok(String::from_utf8_lossy(&bytes)
        .chars()
        .filter(|&ch| {
            if ch == '\x1b' {
                escape = true;
            }
            if escape {
                if ch == 'm' {
                    escape = false;
                }
                return false;
            }
            true
        })
        .collect())
}

pub fn root() -> PathBuf {
    Path::new(env!("CARGO_MANIFEST_DIR")).join("../..")
}

fn build() -> PathBuf {
    env::var_os("COMET_BUILD_DIR")
        .map(PathBuf::from)
        .unwrap_or_else(|| {
            root().join(if cfg!(windows) {
                "build/windows-debug"
            } else {
                "build/linux-debug"
            })
        })
}

fn copy_assets(from: &Path, to: &Path) -> io::Result<()> {
    fs::create_dir(to)?;
    for item in fs::read_dir(from)? {
        let item = item?;
        let path = to.join(item.file_name());
        let kind = item.file_type()?;
        if kind.is_dir() {
            copy_assets(&item.path(), &path)?;
        } else if kind.is_file() {
            fs::copy(item.path(), path)?;
        } else {
            return Err(io::Error::other(
                "Expected regular assets, found a link or special file",
            ));
        }
    }
    Ok(())
}

pub struct Preview {
    // All builds run against a private copy. Dropping this session removes it.
    directory: TempDir,
    child: Option<Child>,
    pub cooking: bool,
    started: Instant,
    last_read: Option<Instant>,
    pub log: String,
    pub phase: String,
    pub session: PathBuf,
    pub binary: PathBuf,
    sequence: u64,
    pub eve: Option<[f32; 3]>,
    pub copies: Vec<[f32; 3]>,
}

impl Preview {
    pub fn start(editor: &Editor) -> io::Result<Self> {
        executable(&build(), CLIENT)?;
        Self::prepare(editor)
    }

    pub fn prepare(editor: &Editor) -> io::Result<Self> {
        executable(&build(), COOKER)?;
        let document = &editor.document;
        let directory = tempfile::Builder::new()
            .prefix("comet-preview-")
            .tempdir()?;
        let work = directory.path();
        let assets = work.join("assets");
        copy_assets(&root().join("assets"), &assets)?;
        fs::write(
            assets.join("scenes/sandbox.cscene"),
            serde_json::to_vec_pretty(document)?,
        )?;
        // Cook a single reusable placement, preserving the edited prefab
        // overrides. Each live copy will have its own Comet entity scope.
        let eve = document.entities.iter().find(|node| {
            node.prefab.as_deref() == Some("prefabs/eve.cprefab") && node.entity.parent_id.is_none()
        });
        if let Some(source) = eve {
            let mut node = source.clone();
            node.entity.id = "00000000-0000-0000-0000-000000000001".into();
            node.extra.remove("entity_ids");
            let mut template = document.clone();
            template.entities = vec![node];
            fs::write(
                assets.join("scenes/live_eve.cscene"),
                serde_json::to_vec_pretty(&template)?,
            )?;
        }
        // Use the game declaration compiled for this editor build.
        fs::write(
            assets.join("schemas/sandbox.schema.json"),
            include_bytes!(concat!(env!("OUT_DIR"), "/sandbox_components.schema.json")),
        )?;
        let config = build().join("comet_config.cfg");
        if config.is_file() {
            let config = fs::read_to_string(config)?;
            let mut lines: Vec<_> = config
                .lines()
                .filter(|l| !l.trim_start().starts_with("resource_root_path"))
                .collect();
            lines.push("resource_root_path = resources");
            fs::write(work.join("comet_config.cfg"), lines.join("\n") + "\n")?;
        }
        let mut preview = Self {
            session: work.to_owned(),
            started: Instant::now(),
            last_read: None,
            log: String::new(),
            phase: String::new(),
            binary: PathBuf::new(),
            directory,
            child: None,
            cooking: true,
            sequence: 0,
            eve: eve.map(|node| node.position(&editor.roots)),
            copies: Vec::new(),
        };
        preview.launch(
            COOKER,
            &["-a", "assets", "-r", "resources", "-m", "metadata"],
        )?;
        Ok(preview)
    }

    pub fn ready(&self) -> bool {
        !self.cooking && self.directory.path().join("live.ready").exists()
    }

    pub fn send(&mut self, op: &str, index: usize, [x, y, z]: [f32; 3]) -> io::Result<()> {
        if ![x, y, z].iter().all(|v| v.is_finite()) {
            return Err(io::Error::other("Coordinates must be finite"));
        }
        let work = self.directory.path();
        // Rename only after the entire command is on disk. Comet consumes
        // commands in order even when Rust sends several in a single frame.
        let temp = work.join("command.tmp");
        fs::write(&temp, format!("{op} {index} {x} {y} {z}\n"))?;
        fs::rename(temp, work.join(format!("command-{}", self.sequence)))?;
        self.sequence += 1;
        Ok(())
    }

    #[cfg(target_os = "linux")]
    pub fn pid(&self) -> Option<u32> {
        self.child.as_ref().map(Child::id)
    }

    pub fn elapsed(&self) -> Duration {
        self.started.elapsed()
    }

    fn log_path(&self) -> PathBuf {
        self.session.join(if self.cooking {
            "assetc.log"
        } else {
            "preview.log"
        })
    }

    fn refresh(&mut self) {
        self.last_read = Some(Instant::now());
        self.log = tail(&self.log_path()).unwrap_or_default();
        if !self.cooking {
            if let Ok(phase) = fs::read_to_string(self.session.join("live.phase")) {
                if !phase.is_empty() {
                    self.phase = phase;
                }
            }
        }
    }

    fn failure(&mut self, reason: &str) -> io::Error {
        self.refresh();
        let message = format!(
            "{} {reason} after {}s — {}",
            self.binary.display(),
            self.elapsed().as_secs(),
            self.phase
        );
        eprintln!("{message}\n{}", self.log);
        io::Error::other(format!("{message}\n{}", self.log))
    }

    fn launch(&mut self, name: &str, args: &[&str]) -> io::Result<()> {
        self.binary = executable(&build(), name)?;
        self.phase = if self.cooking {
            "Cooking assets"
        } else {
            "Starting Comet"
        }
        .into();
        self.started = Instant::now();
        self.log.clear();
        self.last_read = None;
        let path = self.log_path();
        let log = fs::File::create(&path)?;
        let child = Command::new(&self.binary)
            .current_dir(&self.session)
            .args(args)
            .stdout(Stdio::from(log.try_clone()?))
            .stderr(Stdio::from(log))
            .spawn()
            .map_err(|e| {
                io::Error::new(
                    e.kind(),
                    format!("Cannot launch {} — {e}", self.binary.display()),
                )
            })?;
        eprintln!(
            "{} (pid {}) — {}",
            self.binary.display(),
            child.id(),
            path.display()
        );
        self.child = Some(child);
        Ok(())
    }

    pub fn poll(&mut self, client: &str, args: &[&str]) -> io::Result<bool> {
        let Some(child) = self.child.as_mut() else {
            return Ok(false);
        };
        let Some(status) = child.try_wait()? else {
            if self.ready() {
                return Ok(true);
            }
            if self
                .last_read
                .is_none_or(|t| t.elapsed() >= Duration::from_millis(400))
            {
                self.refresh();
            }
            let limit = if self.cooking {
                COOK_TIMEOUT
            } else {
                START_TIMEOUT
            };
            if self.elapsed() >= limit {
                return Err(self.failure("timed out"));
            }
            return Ok(true);
        };
        self.child = None;
        if !status.success() {
            return Err(self.failure(&format!("exited with {status}")));
        }
        if !self.cooking && client == CLIENT && !self.ready() {
            return Err(self.failure("closed before the scene was ready"));
        }
        if self.cooking {
            self.cooking = false;
            self.launch(client, args)?;
            return Ok(true);
        }
        Ok(false)
    }
}

impl Drop for Preview {
    fn drop(&mut self) {
        if let Some(mut child) = self.child.take() {
            if !self.cooking {
                let _ = fs::write(self.directory.path().join("live.stop"), []);
                for _ in 0..50 {
                    if matches!(child.try_wait(), Ok(Some(_))) {
                        return;
                    }
                    std::thread::sleep(std::time::Duration::from_millis(20));
                }
            }
            let _ = child.kill();
            let _ = child.wait();
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::scene::{Components, Editor, Node, SceneTransform};

    #[test]
    fn report_missing_client_and_bound_log_tail() -> io::Result<()> {
        let dir = tempfile::tempdir()?;
        let error = executable(dir.path(), CLIENT).unwrap_err().to_string();
        assert!(error.contains("comet_scene_preview"));
        assert!(error.contains("COMET_SCENE_PREVIEW=ON"));
        let path = dir.path().join("test.log");
        fs::write(&path, format!("{}\x1b[31mfailed\x1b[0m", "x".repeat(9000)))?;
        let output = tail(&path)?;
        assert!(output.len() <= 8192);
        assert!(output.ends_with("failed"));
        Ok(())
    }

    #[test]
    #[ignore = "requires comet_assetc and comet_scene_preview_tests"]
    fn drive_comet_play_session() -> io::Result<()> {
        let assets = root().join("assets");
        let editor = Editor::load(&assets.join("scenes/sandbox.cscene"), &assets)?;
        let before = serde_json::to_vec(&editor.document)?;
        let mut preview = Preview::prepare(&editor)?;
        let path = preview.directory.path().to_owned();
        preview.send("move", 0, [0., 0., 1.])?;
        preview.send("look", 0, [0.2, 0., 0.])?;
        preview.send("fov", 0, [62., 0., 0.])?;
        preview.send("spawn", 0, [0.; 3])?;
        preview.send("position", 0, [3., 2., 1.])?;
        preview.send("spawn", 1, [1.; 3])?;
        preview.send("reset", 0, [0.; 3])?;
        preview.send("remove", 1, [0.; 3])?;
        preview.send("remove", 0, [0.; 3])?;
        while preview.poll("comet_scene_preview_tests", &[])? {
            std::thread::sleep(std::time::Duration::from_millis(50));
        }
        assert!(preview.ready());
        assert!(!path.join("command-8").exists());
        drop(preview);
        assert!(!path.exists());
        assert_eq!(before, serde_json::to_vec(&editor.document)?);
        Ok(())
    }

    #[test]
    #[ignore = "requires comet_assetc and comet_sandbox_scene_tests"]
    fn edited_scene_reaches_comet() -> io::Result<()> {
        let assets = root().join("assets");
        let mut editor = Editor::load(&assets.join("scenes/sandbox.cscene"), &assets)?;
        let mut marker = Node::new("Rust preview marker");
        marker.components = Some(Components {
            scene_transform: Some(SceneTransform {
                position: Some([3., 1., 2.]),
                ..Default::default()
            }),
            ..Default::default()
        });
        editor.append(marker);
        let mut preview = Preview::prepare(&editor)?;
        while preview.poll("comet_sandbox_scene_tests", &["[content]"])? {
            std::thread::sleep(std::time::Duration::from_millis(50));
        }
        Ok(())
    }

    #[test]
    #[ignore = "requires comet_assetc"]
    fn cook_new_prefab_instance_and_light() -> io::Result<()> {
        let assets = root().join("assets");
        let mut editor = Editor::load(&assets.join("scenes/sandbox.cscene"), &assets)?;
        editor.selected = editor
            .document
            .entities
            .iter()
            .position(|n| n.prefab.as_deref() == Some("prefabs/eve.cprefab"))
            .unwrap();
        editor.duplicate_prefab();
        editor.add_light();
        let mut preview = Preview::prepare(&editor)?;
        assert!(
            preview.child.take().unwrap().wait()?.success(),
            "{}",
            fs::read_to_string(preview.log_path())?
        );
        Ok(())
    }

    #[test]
    #[ignore = "requires comet_assetc"]
    fn stop_during_cooking() -> io::Result<()> {
        let assets = root().join("assets");
        let editor = Editor::load(&assets.join("scenes/sandbox.cscene"), &assets)?;
        let mut preview = Preview::prepare(&editor)?;
        let path = preview.directory.path().to_owned();
        preview.started = Instant::now() - COOK_TIMEOUT;
        assert!(preview
            .poll(CLIENT, &[])
            .unwrap_err()
            .to_string()
            .contains("timed out"));
        drop(preview);
        assert!(!path.exists());
        Ok(())
    }
}
