// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

use crate::scene::Editor;
use std::{
    env, fs, io,
    path::{Path, PathBuf},
    process::{Child, Command, Stdio},
};
use tempfile::TempDir;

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
    sequence: u64,
    pub eve: Option<[f32; 3]>,
    pub copies: Vec<[f32; 3]>,
}

impl Preview {
    pub fn prepare(editor: &Editor) -> io::Result<Self> {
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
            directory,
            child: None,
            cooking: true,
            sequence: 0,
            eve: eve.map(|node| node.position(&editor.roots)),
            copies: Vec::new(),
        };
        preview.launch(
            "comet_assetc",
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

    fn launch(&mut self, name: &str, args: &[&str]) -> io::Result<()> {
        let binary = build()
            .join(format!("{name}{}", env::consts::EXE_SUFFIX))
            .canonicalize()?;
        let log = fs::File::create(self.directory.path().join("preview.log"))?;
        self.child = Some(
            Command::new(binary)
                .current_dir(self.directory.path())
                .args(args)
                .stdout(Stdio::from(log.try_clone()?))
                .stderr(Stdio::from(log))
                .spawn()?,
        );
        Ok(())
    }

    pub fn poll(&mut self, client: &str, args: &[&str]) -> io::Result<bool> {
        let Some(child) = self.child.as_mut() else {
            return Ok(false);
        };
        let Some(status) = child.try_wait()? else {
            return Ok(true);
        };
        self.child = None;
        if !status.success() {
            let log =
                fs::read_to_string(self.directory.path().join("preview.log")).unwrap_or_default();
            eprintln!("{log}");
            let tail = log
                .lines()
                .rev()
                .take(6)
                .collect::<Vec<_>>()
                .into_iter()
                .rev()
                .collect::<Vec<_>>()
                .join("\n");
            let tool = if self.cooking { "assetc" } else { "Sandbox" };
            return Err(io::Error::other(format!(
                "{tool} exited with {status}\n{tail}"
            )));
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
            fs::read_to_string(preview.directory.path().join("preview.log"))?
        );
        Ok(())
    }

    #[test]
    #[ignore = "requires comet_assetc"]
    fn stop_during_cooking() -> io::Result<()> {
        let assets = root().join("assets");
        let editor = Editor::load(&assets.join("scenes/sandbox.cscene"), &assets)?;
        let preview = Preview::prepare(&editor)?;
        let path = preview.directory.path().to_owned();
        drop(preview);
        assert!(!path.exists());
        Ok(())
    }
}
