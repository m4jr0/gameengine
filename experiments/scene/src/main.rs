// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#[cfg(target_os = "linux")]
mod dock;
mod play;
mod scene;

use eframe::egui::{self, pos2, vec2, Color32, RichText, Vec2};
use play::{root, Preview};
use scene::{Editor, LightType, Node};
use std::{env, fs, io, path::PathBuf, time::Duration};

struct App {
    editor: Editor,
    path: String,
    status: String,
    play: Option<Preview>,
    error: Option<String>,
    #[cfg(target_os = "linux")]
    parent: Option<u32>,
    #[cfg(target_os = "linux")]
    dock_requested: bool,
    #[cfg(target_os = "linux")]
    dock: Option<dock::Dock>,
    zoom: f32,
    pan: Vec2,
}

fn number(
    ui: &mut egui::Ui,
    label: &str,
    field: &mut Option<f32>,
    default: f32,
    min: f32,
    max: f32,
) {
    ui.horizontal(|ui| {
        ui.label(label);
        let mut v = field.unwrap_or(default);
        if ui
            .add(egui::DragValue::new(&mut v).speed(0.01).range(min..=max))
            .changed()
        {
            *field = Some(v);
        }
    });
}

fn vector(ui: &mut egui::Ui, label: &str, v: &mut [f32; 3]) -> bool {
    ui.label(label);
    let mut changed = false;
    ui.horizontal(|ui| {
        for (x, axis) in v.iter_mut().zip(["X", "Y", "Z"]) {
            changed |= ui
                .add(
                    egui::DragValue::new(x)
                        .prefix(format!("{axis} "))
                        .speed(0.05),
                )
                .changed();
        }
    });
    changed
}

fn inspect(ui: &mut egui::Ui, editor: &mut Editor) {
    let Some(node) = editor.document.entities.get_mut(editor.selected) else {
        return;
    };
    ui.heading(node.label());
    ui.small(&node.entity.id);
    ui.separator();
    if let Some(name) = &mut node.entity.name {
        ui.text_edit_singleline(name);
    }
    if node.prefab.is_some() {
        ui.label("Prefab root override");
    }
    if node.entity.parent_id.is_some() {
        ui.label("Local coordinates relative to parent");
    }
    let mut position = node.position(&editor.roots);
    if vector(ui, "Position", &mut position) {
        node.move_to(&editor.roots, position);
    }
    let fields = if let Some(prefab) = &node.prefab {
        node.overrides.get_mut(&editor.roots[prefab])
    } else {
        node.components.as_mut()
    };
    if let Some(c) = fields {
        if let Some(t) = &mut c.scene_transform {
            let mut scale = t.scale.unwrap_or([1.; 3]);
            if vector(ui, "Scale", &mut scale) {
                t.scale = Some(scale);
            }
        }
        if let Some(light) = &mut c.scene_light {
            ui.separator();
            ui.strong(format!(
                "{:?} light",
                light.r#type.unwrap_or(LightType::Directional)
            ));
            let mut color = light.color.unwrap_or([1.; 3]);
            if ui.color_edit_button_rgb(&mut color).changed() {
                light.color = Some(color);
            }
            number(ui, "Intensity", &mut light.intensity, 1., 0., 10000.);
            number(ui, "Range", &mut light.range, 10., 0.01, 10000.);
        }
        if let Some(camera) = &mut c.scene_camera {
            ui.separator();
            ui.strong("Camera");
            number(ui, "Field of view", &mut camera.fov, 45., 1., 179.);
            number(ui, "Near", &mut camera.near_plane, 0.1, 0.001, 1000.);
            number(ui, "Far", &mut camera.far_plane, 1000., 0.01, 100000.);
        }
        if let Some(controls) = &mut c.camera_controls {
            ui.separator();
            ui.strong("Sandbox / Camera controls");
            number(
                ui,
                "Keyboard movement",
                &mut controls.keyboard_movement,
                0.05,
                0.,
                10.,
            );
            number(ui, "Mouse scroll", &mut controls.mouse_scroll, 1., 0., 100.);
        }
        if let Some(sun) = &mut c.sun_orientation {
            ui.separator();
            ui.strong("Sandbox / Sun");
            number(
                ui,
                "Azimuth",
                &mut sun.azimuth_offset_degrees,
                0.,
                -180.,
                180.,
            );
        }
    }
    if node.prefab.is_some() && ui.button("Duplicate prefab").clicked() {
        editor.duplicate_prefab();
    }
}

fn live_controls(ui: &mut egui::Ui, player: &mut Preview) -> io::Result<()> {
    ui.heading("Comet camera");
    ui.horizontal_wrapped(|ui| -> io::Result<()> {
        for (label, delta) in [
            ("Left", [-0.5, 0., 0.]),
            ("Right", [0.5, 0., 0.]),
            ("Up", [0., 0.5, 0.]),
            ("Down", [0., -0.5, 0.]),
            ("Forward", [0., 0., 0.5]),
            ("Back", [0., 0., -0.5]),
        ] {
            if ui.button(label).clicked() {
                player.send("move", 0, delta)?;
            }
        }
        if ui.button("Reset pose").clicked() {
            player.send("reset", 0, [0.; 3])?;
        }
        Ok(())
    })
    .inner?;
    let pad = ui.add_sized(
        [300., 86.],
        egui::Label::new("Drag to look around").sense(egui::Sense::drag()),
    );
    ui.painter()
        .rect_stroke(pad.rect, 5., (1., Color32::GRAY), egui::StrokeKind::Inside);
    if pad.dragged() {
        let d = pad.drag_delta();
        player.send("look", 0, [-d.x * 0.005, -d.y * 0.005, 0.])?;
    }
    ui.horizontal(|ui| -> io::Result<()> {
        ui.label("Field of view");
        for degrees in [30., 45., 60., 90.] {
            if ui.button(format!("{degrees}°")).clicked() {
                player.send("fov", 0, [degrees, 0., 0.])?;
            }
        }
        Ok(())
    })
    .inner?;
    ui.separator();
    ui.heading("Runtime copies");
    let Some(mut spawn) = player.eve else {
        ui.label("Load a scene with a top-level Eve prefab to duplicate her.");
        return Ok(());
    };
    let count = player.copies.len();
    if ui
        .add_enabled(count < 16, egui::Button::new("Duplicate Eve"))
        .clicked()
    {
        spawn[2] += (count + 1) as f32 * 1.5;
        player.send("spawn", count, spawn)?;
        player.copies.push(spawn);
    }
    if !player.copies.is_empty() && ui.button("Remove last copy").clicked() {
        player.send("remove", player.copies.len() - 1, [0.; 3])?;
        player.copies.pop();
    }
    egui::ScrollArea::vertical()
        .show(ui, |ui| -> io::Result<()> {
            for index in 0..player.copies.len() {
                let mut p = player.copies[index];
                if vector(ui, &format!("Eve {} · position", index + 1), &mut p) {
                    player.send("position", index, p)?;
                    player.copies[index] = p;
                }
            }
            Ok(())
        })
        .inner
}

impl App {
    fn new(path: PathBuf) -> io::Result<Self> {
        Ok(Self {
            editor: Editor::load(&path, &root().join("assets"))?,
            path: path.display().to_string(),
            status: "Ready".into(),
            play: None,
            error: None,
            #[cfg(target_os = "linux")]
            parent: None,
            #[cfg(target_os = "linux")]
            dock_requested: false,
            #[cfg(target_os = "linux")]
            dock: None,
            zoom: 1.,
            pan: Vec2::ZERO,
        })
    }

    fn save_copy(&self) -> io::Result<String> {
        let file = PathBuf::from(env!("CARGO_MANIFEST_DIR"))
            .join(format!("preview-{}.cscene", uuid::Uuid::new_v4()));
        let target = fs::File::create_new(&file)?;
        serde_json::to_writer_pretty(target, &self.editor.document)?;
        Ok(format!("Saved {}", file.display()))
    }

    fn toolbar(&mut self, ui: &mut egui::Ui) {
        ui.horizontal(|ui| {
            ui.heading("Comet");
            ui.label("Scene preview");
            ui.separator();
            if let Some(player) = &self.play {
                ui.label(if player.ready() {
                    "Playing"
                } else {
                    &player.phase
                });
                if ui.button("Stop").clicked() {
                    self.play = None;
                    self.status = "Stopped".into();
                }
            } else {
                if ui
                    .button(RichText::new("▶  Play").color(Color32::LIGHT_GREEN))
                    .clicked()
                {
                    self.error = None;
                    match Preview::start(&self.editor) {
                        Ok(player) => {
                            self.play = Some(player);
                            ui.ctx().request_repaint();
                            self.status = "Play changes are discarded on Stop.".into();
                        }
                        Err(e) => self.report_failure(e),
                    }
                }
                #[cfg(target_os = "linux")]
                if self.parent.is_some() {
                    ui.checkbox(&mut self.dock_requested, "Dock Game (X11)")
                        .on_hover_text("Experimental. Leave off for a separate game window.");
                }
                if ui.button("Save copy").clicked() {
                    self.status = self.save_copy().unwrap_or_else(|e| e.to_string());
                }
            }
            ui.separator();
            if self.play.is_some() {
                return;
            }
            if ui.button("+ Point light").clicked() {
                self.editor.add_light();
            }
            if ui.button("+ Entity").clicked() {
                let mut node = Node::new("Empty");
                node.move_to(&self.editor.roots, [0.; 3]);
                self.editor.append(node);
            }
        });
        if self.play.is_some() {
            return;
        }
        ui.horizontal(|ui| {
            if ui
                .button("Load / reset")
                .on_hover_text("Replaces unsaved edits")
                .clicked()
            {
                match Self::new(PathBuf::from(&self.path)) {
                    Ok(app) => *self = app,
                    Err(e) => self.status = e.to_string(),
                }
            }
            ui.add(egui::TextEdit::singleline(&mut self.path).desired_width(f32::INFINITY));
        });
    }

    fn map(&mut self, ui: &mut egui::Ui) {
        ui.horizontal(|ui| {
            ui.strong("Scene · XZ");
            ui.label(if self.play.is_some() {
                "Drag Eve copies"
            } else {
                "Drag markers to move • Drag grid to pan"
            });
            ui.add(
                egui::Slider::new(&mut self.zoom, 0.25..=5.)
                    .show_value(false)
                    .logarithmic(true),
            );
            if ui.button("Fit").clicked() {
                self.zoom = 1.;
                self.pan = Vec2::ZERO;
            }
        });
        let (r, painter) = ui.allocate_painter(ui.available_size(), egui::Sense::drag());
        let rect = r.rect;
        painter.rect_filled(rect, 4., Color32::from_rgb(20, 25, 33));
        let scene = &mut self.editor;
        let mut extent = vec2(10., 6.);
        for node in &scene.document.entities {
            let [x, _, z] = node.position(&scene.roots);
            extent = extent.max(vec2(x.abs() + 2., z.abs() + 2.));
        }
        if let Some(player) = &self.play {
            for &[x, _, z] in &player.copies {
                extent = extent.max(vec2(x.abs() + 2., z.abs() + 2.));
            }
        }
        // Keep the scale fixed during drags even as a point crosses the edge.
        let dragging = ui.input(|i| i.pointer.any_down());
        let extent = ui.ctx().data_mut(|d| {
            if !dragging {
                d.insert_temp(r.id, extent);
            }
            d.get_temp::<Vec2>(r.id).unwrap_or(extent)
        });
        let scale = (rect.width() / extent.x)
            .min(rect.height() / extent.y)
            .max(0.01)
            * 0.5
            * self.zoom;
        self.pan += r.drag_delta();
        let center = rect.center() + self.pan;
        let step = scale * (30. / scale).ceil().max(1.);
        for i in -50..=50 {
            let delta = i as f32 * step;
            let stroke = (1., Color32::from_gray(if i == 0 { 80 } else { 43 }));
            painter.vline(center.x + delta, rect.y_range(), stroke);
            painter.hline(rect.x_range(), center.y + delta, stroke);
        }
        for (i, node) in scene.document.entities.iter_mut().enumerate() {
            // Child transforms are local. Do not plot them as world positions.
            if node.entity.parent_id.is_some() {
                continue;
            }
            let fields = node.components.as_ref();
            if node.prefab.is_none()
                && fields.is_none_or(|v| {
                    v.scene_transform.is_none()
                        && v.scene_light.is_none()
                        && v.scene_camera.is_none()
                })
            {
                continue;
            }
            let mut position = node.position(&scene.roots);
            let xy = center + vec2(position[0], position[2]) * scale;
            if !rect.expand(12.).contains(xy) {
                continue;
            }
            let tint = if fields.is_some_and(|v| v.scene_light.is_some()) {
                Color32::from_rgb(255, 195, 91)
            } else if fields.is_some_and(|v| v.scene_camera.is_some()) {
                Color32::LIGHT_GREEN
            } else {
                Color32::from_rgb(122, 190, 255)
            };
            let target = ui.interact(
                egui::Rect::from_center_size(xy, Vec2::splat(22.)),
                r.id.with(i),
                egui::Sense::click_and_drag(),
            );
            if target.clicked() || target.dragged() {
                scene.selected = i;
            }
            if target.dragged() && self.play.is_none() {
                let delta = target.drag_delta() / scale;
                position[0] += delta.x;
                position[2] += delta.y;
                node.move_to(&scene.roots, position);
            }
            painter.circle_filled(xy, 6., tint);
            if i == scene.selected || target.hovered() {
                painter.circle_stroke(xy, 10., (2., Color32::WHITE));
            }
            painter.text(
                xy + vec2(0., 14.),
                egui::Align2::CENTER_TOP,
                node.label()
                    .rsplit('/')
                    .next()
                    .unwrap()
                    .trim_end_matches(".cprefab"),
                egui::FontId::proportional(13.),
                tint,
            );
        }
        if let Some(player) = &mut self.play {
            for index in 0..player.copies.len() {
                let mut p = player.copies[index];
                let xy = center + vec2(p[0], p[2]) * scale;
                let marker = ui.interact(
                    egui::Rect::from_center_size(xy, Vec2::splat(18.)),
                    r.id.with(("live", index)),
                    egui::Sense::drag(),
                );
                if marker.dragged() {
                    let delta = marker.drag_delta() / scale;
                    p[0] += delta.x;
                    p[2] += delta.y;
                    match player.send("position", index, p) {
                        Ok(()) => player.copies[index] = p,
                        Err(e) => self.status = e.to_string(),
                    }
                }
                painter.circle_filled(xy, 7., Color32::LIGHT_RED);
                painter.text(
                    xy + vec2(0., -12.),
                    egui::Align2::CENTER_BOTTOM,
                    format!("Eve {}", index + 1),
                    egui::FontId::proportional(13.),
                    Color32::LIGHT_RED,
                );
            }
        }
        painter.text(
            pos2(rect.left() + 12., rect.bottom() - 12.),
            egui::Align2::LEFT_BOTTOM,
            format!("+X right   +Z down    Grid {:.0} m", step / scale),
            egui::FontId::monospace(12.),
            Color32::GRAY,
        );
    }

    fn report_failure(&mut self, error: io::Error) {
        self.status = "Play failed".into();
        self.error = Some(error.to_string());
        self.play = None;
    }

    fn draw(&mut self, ctx: &egui::Context) {
        if let Some(preview) = &mut self.play {
            ctx.request_repaint_after(Duration::from_millis(100));
            match preview.poll(play::CLIENT, &[]) {
                Ok(true) => {}
                Ok(false) => {
                    self.status = "Sandbox closed".into();
                    self.play = None;
                }
                Err(e) => self.report_failure(e),
            }
        }
        egui::TopBottomPanel::top("actions").show(ctx, |ui| self.toolbar(ui));
        egui::TopBottomPanel::bottom("status").show(ctx, |ui| {
            ui.label(&self.status);
        });
        #[cfg(target_os = "linux")]
        if self.play.is_none() {
            self.dock = None;
        }
        if let Some(error) = &self.error {
            let mut open = true;
            egui::Window::new("Play failed")
                .open(&mut open)
                .default_width(650.)
                .show(ctx, |ui| {
                    if ui.button("Copy details").clicked() {
                        ctx.copy_text(error.clone());
                    }
                    egui::ScrollArea::vertical()
                        .max_height(380.)
                        .show(ui, |ui| {
                            ui.monospace(error);
                        });
                });
            if !open {
                self.error = None;
            }
        }
        if self.play.is_some() {
            egui::SidePanel::left("scene")
                .default_width(420.)
                .resizable(true)
                .show(ctx, |ui| self.map(ui));
            let player = self.play.as_mut().unwrap();
            if !player.ready() {
                egui::CentralPanel::default().show(ctx, |ui| {
                    ui.heading(format!("{} · {} s", player.phase, player.elapsed().as_secs()));
                    ui.spinner();
                    if player.cooking {
                        ui.label("A private copy of the assets is being cooked. The game launches when this finishes.");
                    }
                    ui.monospace(player.binary.display().to_string());
                    ui.monospace(player.session.display().to_string());
                    egui::ScrollArea::vertical().stick_to_bottom(true).show(ui, |ui| {
                        ui.monospace(&player.log);
                    });
                });
                return;
            }
            #[cfg(target_os = "linux")]
            if self.dock_requested && self.dock.is_none() {
                if let Some(parent) = self.parent {
                    match dock::Dock::attach(parent, player) {
                        Ok(view) => self.dock = Some(view),
                        Err(error) => {
                            self.dock_requested = false;
                            self.status = format!("Using the separate Comet window — {error}");
                        }
                    }
                }
            }
            #[cfg(target_os = "linux")]
            if let Some(view) = &mut self.dock {
                egui::SidePanel::right("play-controls")
                    .default_width(305.)
                    .show(ctx, |ui| {
                        if let Err(e) = live_controls(ui, player) {
                            self.status = e.to_string();
                        }
                    });
                egui::CentralPanel::default().show(ctx, |ui| {
                    if let Err(e) = view.draw(ui) {
                        self.status = e.to_string();
                    }
                });
                return;
            }
            egui::CentralPanel::default().show(ctx, |ui| {
                ui.label("Game · separate Comet window");
                if let Err(e) = live_controls(ui, player) {
                    self.status = e.to_string();
                }
            });
            return;
        }
        egui::SidePanel::left("entities")
            .default_width(195.)
            .show(ctx, |ui| {
                ui.heading("Entities");
                egui::ScrollArea::vertical().show(ui, |ui| {
                    for (i, node) in self.editor.document.entities.iter().enumerate() {
                        if ui
                            .selectable_label(self.editor.selected == i, node.label())
                            .clicked()
                        {
                            self.editor.selected = i;
                        }
                    }
                });
            });
        egui::SidePanel::right("inspect")
            .default_width(260.)
            .show(ctx, |ui| {
                egui::ScrollArea::vertical().show(ui, |ui| inspect(ui, &mut self.editor));
            });
        egui::CentralPanel::default().show(ctx, |ui| self.map(ui));
    }
}

impl eframe::App for App {
    fn update(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        #[cfg(target_os = "linux")]
        {
            self.parent = dock::parent(_frame);
        }
        self.draw(ctx);
    }
}

fn main() -> eframe::Result<()> {
    let path = env::args_os()
        .nth(1)
        .map(PathBuf::from)
        .unwrap_or_else(|| root().join("assets/scenes/sandbox.cscene"));
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default().with_inner_size([1250., 760.]),
        ..Default::default()
    };
    eframe::run_native(
        "Comet · Scene preview",
        options,
        Box::new(move |_| Ok(Box::new(App::new(path)?))),
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn typed_model_reference_keeps_its_authored_path() {
        let authored = serde_json::json!({"asset": "models/eve/eve.gltf"});
        let skeleton: scene::SceneSkeleton = serde_json::from_value(authored.clone()).unwrap();
        assert_eq!(skeleton.asset_path.as_deref(), Some("models/eve/eve.gltf"));
        assert_eq!(serde_json::to_value(skeleton).unwrap(), authored);
    }

    #[test]
    fn inspect_edit_and_reload() -> io::Result<()> {
        let path = root().join("assets/scenes/sandbox.cscene");
        let mut app = App::new(path.clone())?;
        let original = serde_json::to_value(&app.editor.document)?;
        let ctx = egui::Context::default();
        for i in 0..app.editor.document.entities.len() {
            app.editor.selected = i;
            let frame = ctx.run(
                egui::RawInput {
                    screen_rect: Some(egui::Rect::from_min_size(
                        egui::Pos2::ZERO,
                        vec2(1250., 760.),
                    )),
                    ..Default::default()
                },
                |ctx| app.draw(ctx),
            );
            assert!(!frame.shapes.is_empty());
        }
        let editor = &mut app.editor;
        assert_eq!(serde_json::to_value(&editor.document)?, original);
        let mut components = editor
            .document
            .entities
            .iter()
            .filter_map(|n| n.components.as_ref());
        assert!(components.any(|c| c.camera_controls.is_some() && c.scene_camera.is_some()));

        let eve = editor
            .document
            .entities
            .iter()
            .position(|n| n.prefab.as_deref() == Some("prefabs/eve.cprefab"))
            .unwrap();
        editor.selected = eve;
        editor.duplicate_prefab();
        let copy = editor.selected;
        editor.document.entities[copy].move_to(&editor.roots, [5., 0., 1.]);
        editor.add_light();

        let dir = tempfile::tempdir()?;
        let edited = dir.path().join("edited.cscene");
        fs::write(&edited, serde_json::to_vec(&editor.document)?)?;
        let saved = App::new(edited)?.editor;
        let nodes = &saved.document.entities;
        assert_ne!(nodes[eve].entity.id, nodes[copy].entity.id);
        assert!(nodes[eve].extra.contains_key("entity_ids"));
        assert!(!nodes[copy].extra.contains_key("entity_ids"));
        assert_eq!(nodes[copy].position(&saved.roots), [5., 0., 1.]);
        assert_eq!(nodes[eve].position(&saved.roots), [1.53, 0., 0.]);
        assert_eq!(
            nodes
                .last()
                .unwrap()
                .components
                .as_ref()
                .unwrap()
                .scene_light
                .as_ref()
                .unwrap()
                .r#type,
            Some(LightType::Point)
        );
        Ok(())
    }
}
