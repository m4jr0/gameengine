// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Prototype generator for the authored JSON representation. Prism owns the
// declarations. The scene reader's JSON envelope and native adapters live here.
use serde_json::Value;
use std::{
    collections::BTreeMap,
    env, fs,
    path::{Path, PathBuf},
    process::Command,
};

fn schema(compiler: &Path, root: &Path, input: &Path) -> Value {
    let output = PathBuf::from(env::var_os("OUT_DIR").unwrap())
        .join(input.file_stem().unwrap())
        .with_extension("schema.json");
    let status = Command::new(compiler)
        .arg("-i")
        .arg(input)
        .arg("-I")
        .arg(root.join("src/comet/data/include/comet/data"))
        .arg("-I")
        .arg(root.join("src/comet/prism/types"))
        .args(["-g", "schema", "-o"])
        .arg(&output)
        .status()
        .expect("Build prismc first or set COMET_BUILD_DIR");
    assert!(status.success(), "Cannot compile {}", input.display());
    serde_json::from_slice(&fs::read(output).unwrap()).unwrap()
}

fn rust_type(ty: &Value) -> &str {
    // Prism keeps the target type in the schema. Authored JSON stores just the path.
    if ty["name"] == "comet.AssetRef" {
        return "String";
    }
    let Some(name) = ty.as_str() else {
        panic!("Missing authored adapter for {ty}");
    };
    match name {
        "comet.scene.SceneEntityId" | "comet.TString" => "String",
        "comet.math.Vec3" => "[f32; 3]",
        "comet.math.Quat" => "[f32; 4]",
        // SceneReader represents Inherit by omission, Once/Loop by false/true.
        "comet.scene.SceneLoopMode" => "bool",
        "comet.light.LightType" => "LightType",
        "f32" | "u32" | "bool" => name,
        _ => panic!("Missing authored adapter for {ty}"),
    }
}

fn field(code: &mut String, name: &str, key: &str, ty: &str) {
    // Omission is meaningful for defaults, overrides and conditional @required rules.
    code.push_str(&format!("#[serde(rename={key:?}, skip_serializing_if=\"Option::is_none\")] pub r#{name}: Option<{ty}>,\n"));
}

fn main() {
    println!("cargo:rerun-if-env-changed=COMET_BUILD_DIR");
    let root = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../..");
    let build = env::var_os("COMET_BUILD_DIR")
        .map(PathBuf::from)
        .unwrap_or_else(|| {
            root.join(if cfg!(windows) {
                "build/windows-debug"
            } else {
                "build/linux-debug"
            })
        });
    let compiler = build.join(format!("prismc{}", env::consts::EXE_SUFFIX));
    println!("cargo:rerun-if-changed={}", compiler.display());
    let data = root.join("src/comet/data/include/comet/data");
    let scene = data.join("scene");
    let game = root.join("src/sandbox/components/sandbox_components.prism");
    for path in [
        &scene,
        &game,
        &data.join("light"),
        &root.join("src/comet/prism/types"),
    ] {
        println!("cargo:rerun-if-changed={}", path.display());
    }
    let mut inputs = vec![
        scene.join("scene_entity.prism"),
        scene.join("scene_document.prism"),
        game,
    ];
    for entry in fs::read_dir(scene.join("component")).unwrap() {
        let path = entry.unwrap().path();
        if path.extension().is_some_and(|ext| ext == "prism") {
            inputs.push(path);
        }
    }
    inputs.sort();
    let mut records = BTreeMap::new();
    for input in inputs {
        let doc = schema(&compiler, &root, &input);
        for record in doc["types"]
            .as_array()
            .unwrap()
            .iter()
            .chain(doc["imports"].as_array().unwrap())
        {
            if record["kind"] == "enum"
                || record["metadata"]["scene.component"].is_string()
                || ((record["name"] == "comet.scene.SceneEntity"
                    || record["name"] == "comet.scene.SceneDocument")
                    && record["properties"].is_array())
            {
                records.insert(record["name"].as_str().unwrap().to_owned(), record.clone());
            }
        }
    }

    let mut code = String::new();
    let mut components = String::new();
    for (qualified, record) in records {
        let name = qualified.rsplit('.').next().unwrap();
        if record["kind"] == "enum" {
            if name == "SceneLoopMode" {
                continue;
            }
            code.push_str(&format!("#[derive(Debug,Clone,Copy,PartialEq,serde::Serialize,serde::Deserialize)] pub enum {name} {{\n"));
            for member in record["members"].as_array().unwrap() {
                if member["reserved"] == true {
                    continue;
                }
                let variant = member["name"].as_str().unwrap();
                let alias = member["alias"].as_str().unwrap_or(variant);
                code.push_str(&format!("#[serde(rename={alias:?})] {variant},\n"));
            }
            code.push_str("}\n");
            continue;
        }
        code.push_str(&format!("#[derive(Debug,Clone,Default,serde::Serialize,serde::Deserialize)] pub struct {name} {{\n"));
        for prop in record["properties"].as_array().unwrap() {
            let id = prop["name"].as_str().unwrap();
            if name == "SceneDocument" {
                // In authored JSON the sparse tables are grouped under each entity.
                match id {
                    "entities" => code.push_str("pub entities: Vec<Node>,\n"),
                    "version" | "name" => field(&mut code, id, id, rust_type(&prop["type"])),
                    _ => {}
                }
                continue;
            }
            let ty = rust_type(&prop["type"]);
            if name == "SceneEntity" && id == "id" {
                code.push_str("pub id: String,\n");
                continue;
            }
            let key =
                prop["alias"]
                    .as_str()
                    .unwrap_or(if id == "parent_id" { "parent" } else { id });
            field(&mut code, id, key, ty);
        }
        if name == "SceneDocument" {
            code.push_str(
                "#[serde(flatten)] pub extra: serde_json::Map<String,serde_json::Value>,\n",
            );
        } else if name != "SceneEntity" {
            code.push_str(
                "#[serde(flatten)] pub extra: serde_json::Map<String,serde_json::Value>,\n",
            );
            let alias = record["metadata"]["scene.component"].as_str().unwrap();
            let key = if alias.is_empty() { &qualified } else { alias };
            let mut member = String::new();
            for c in name.chars() {
                if c.is_ascii_uppercase() && !member.is_empty() {
                    member.push('_');
                }
                member.push(c.to_ascii_lowercase());
            }
            field(&mut components, &member, key, name);
        }
        code.push_str("}\n");
    }
    code.push_str("#[derive(Debug,Clone,Default,serde::Serialize,serde::Deserialize)] pub struct Components {\n");
    code.push_str(&components);
    code.push_str("#[serde(flatten)] pub extra: serde_json::Map<String,serde_json::Value>,\n}\n");
    fs::write(
        PathBuf::from(env::var_os("OUT_DIR").unwrap()).join("scene.rs"),
        code,
    )
    .unwrap();
}
