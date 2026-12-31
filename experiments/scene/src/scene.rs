// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

use serde::{Deserialize, Serialize};
use std::{collections::BTreeMap, fs, io, path::Path};
use uuid::Uuid;

include!(concat!(env!("OUT_DIR"), "/scene.rs"));

// Prefabs are authoring syntax. Leave child mappings and unrelated overrides
// untouched and let assetc derive the IDs when instantiating a fresh prefab.
#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct Node {
    #[serde(flatten)]
    pub entity: SceneEntity,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub prefab: Option<String>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub components: Option<Components>,
    #[serde(default, skip_serializing_if = "BTreeMap::is_empty")]
    pub overrides: BTreeMap<String, Components>,
    #[serde(flatten)]
    pub extra: serde_json::Map<String, serde_json::Value>,
}

pub struct Editor {
    pub document: SceneDocument,
    pub selected: usize,
    pub roots: BTreeMap<String, String>,
}

fn read(path: &Path) -> io::Result<SceneDocument> {
    serde_json::from_slice(&fs::read(path)?).map_err(Into::into)
}

impl Editor {
    pub fn load(path: &Path, assets: &Path) -> io::Result<Self> {
        let document = read(path)?;
        let mut roots = BTreeMap::new();
        // This preview edits ordinary entities and top-level prefab placements.
        // Never guess that the instance UUID is the prefab's local root UUID.
        let assets = assets.canonicalize()?;
        for prefab in document.entities.iter().filter_map(|n| n.prefab.as_ref()) {
            if roots.contains_key(prefab) {
                continue;
            }
            let source = assets.join(prefab).canonicalize()?;
            if !source.starts_with(&assets) {
                return Err(io::Error::other("Prefab outside assets"));
            }
            let template = read(&source)?;
            let root = template
                .entities
                .iter()
                .find(|e| e.entity.parent_id.is_none())
                .ok_or_else(|| io::Error::other("Prefab has no root"))?;
            roots.insert(prefab.clone(), root.entity.id.clone());
        }
        Ok(Self {
            document,
            selected: 0,
            roots,
        })
    }

    pub fn append(&mut self, node: Node) {
        self.selected = self.document.entities.len();
        self.document.entities.push(node);
    }

    pub fn add_light(&mut self) {
        let mut node = Node::new("Point light");
        node.components = Some(Components {
            scene_transform: Some(SceneTransform {
                position: Some([0., 2., 0.]),
                ..Default::default()
            }),
            scene_light: Some(SceneLight {
                r#type: Some(LightType::Point),
                intensity: Some(5.),
                range: Some(8.),
                color: Some([1., 0.65, 0.28]),
                ..Default::default()
            }),
            ..Default::default()
        });
        self.append(node);
    }

    pub fn duplicate_prefab(&mut self) {
        let mut node = self.document.entities[self.selected].clone();
        if node.prefab.is_none() {
            return;
        }
        node.entity.id = Uuid::new_v4().to_string();
        node.extra.remove("entity_ids");
        let mut position = node.position(&self.roots);
        position[0] += 1.;
        node.move_to(&self.roots, position);
        self.append(node);
    }
}

impl Node {
    pub fn new(name: &str) -> Self {
        Self {
            entity: SceneEntity {
                id: Uuid::new_v4().to_string(),
                name: Some(name.into()),
                ..Default::default()
            },
            ..Default::default()
        }
    }

    pub fn label(&self) -> &str {
        self.entity
            .name
            .as_deref()
            .or(self.prefab.as_deref())
            .unwrap_or("Entity")
    }

    pub fn position(&self, roots: &BTreeMap<String, String>) -> [f32; 3] {
        let fields = match &self.prefab {
            Some(p) => self.overrides.get(&roots[p]),
            None => self.components.as_ref(),
        };
        fields
            .and_then(|v| v.scene_transform.as_ref())
            .and_then(|v| v.position)
            .unwrap_or_default()
    }

    pub fn fields(&mut self, roots: &BTreeMap<String, String>) -> &mut Components {
        match &self.prefab {
            Some(p) => self.overrides.entry(roots[p].clone()).or_default(),
            None => self.components.get_or_insert_default(),
        }
    }

    pub fn move_to(&mut self, roots: &BTreeMap<String, String>, position: [f32; 3]) {
        self.fields(roots)
            .scene_transform
            .get_or_insert_default()
            .position = Some(position);
    }
}
