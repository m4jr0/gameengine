// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Keep the native swapchain in Comet. X11 can display its window as a child
// of the editor without copying any framebuffer pixels between processes.
use crate::play::Preview;
use eframe::egui;
use raw_window_handle::{HasWindowHandle, RawWindowHandle};
use x11rb::{
    protocol::xproto::{AtomEnum, ConfigureWindowAux, ConnectionExt, InputFocus, Window},
    rust_connection::RustConnection,
    CURRENT_TIME,
};

type Result<T> = std::result::Result<T, Box<dyn std::error::Error>>;

pub fn parent(frame: &eframe::Frame) -> Option<Window> {
    match frame.window_handle().ok()?.as_raw() {
        RawWindowHandle::Xlib(h) => u32::try_from(h.window).ok(),
        RawWindowHandle::Xcb(h) => Some(h.window.get()),
        _ => None,
    }
}

pub struct Dock {
    connection: RustConnection,
    child: Window,
    last: Option<[i32; 4]>,
}

impl Dock {
    pub fn attach(parent: Window, player: &Preview) -> Result<Self> {
        let id = std::fs::read_to_string(player.session.join("live.x11"))
            .map_err(|_| "Comet has no X11 window. Check the preview build and display backend.")?;
        let child = id.trim().parse::<Window>()?;
        let (connection, _) = x11rb::connect(None)?;
        let pid = connection.intern_atom(true, b"_NET_WM_PID")?.reply()?.atom;
        let owner = connection
            .get_property(false, child, pid, AtomEnum::CARDINAL, 0, 1)?
            .reply()?;
        let Some(expected) = player.pid() else {
            return Err("Preview closed".into());
        };
        if owner.value32().and_then(|mut values| values.next()) != Some(expected) {
            return Err("Cannot verify the preview window owner".into());
        }

        // ReparentWindow remaps a visible child automatically. Leave the
        // standalone window alone whenever the ownership check fails.
        connection.reparent_window(child, parent, 0, 0)?.check()?;
        Ok(Self {
            connection,
            child,
            last: None,
        })
    }

    pub fn draw(&mut self, ui: &mut egui::Ui) -> Result<()> {
        ui.horizontal(|ui| -> Result<()> {
            ui.heading("Game");
            if ui.button("Focus game input").clicked() {
                self.connection
                    .set_input_focus(InputFocus::PARENT, self.child, CURRENT_TIME)?
                    .check()?;
            }
            Ok(())
        })
        .inner?;
        let rect = ui.available_rect_before_wrap().intersect(ui.clip_rect());
        let scale = ui.ctx().pixels_per_point();
        let bounds = [
            rect.left(),
            rect.top(),
            rect.width().max(1.),
            rect.height().max(1.),
        ]
        .map(|v| (v * scale).round() as i32);
        if self.last != Some(bounds) {
            let [x, y, w, h] = bounds;
            let layout = ConfigureWindowAux::new()
                .x(x)
                .y(y)
                .width(w.max(1) as u32)
                .height(h.max(1) as u32);
            self.connection
                .configure_window(self.child, &layout)?
                .check()?;
            if self.last.is_none() {
                self.connection.map_window(self.child)?.check()?;
            }
            self.last = Some(bounds);
        }
        Ok(())
    }
}
