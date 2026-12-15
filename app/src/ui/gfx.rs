//! The window's lighting: Rune draws the window as usual, then this compositor lights it with
//! rune-light (a warm desk lamp over the console) and adds rune-fx's static fills (gold rims,
//! a fine grain over the case).
//!
//! Elements opt in with [`El::mark`](rune::El::mark): a mark names a [`mat`] (how the element
//! stands on the window: raised, a drawknob, unlit) and a [`node`] (an effect drawn over it).
//! Unmarked elements are lit as the flat case they sit on. Nothing here animates, so a window at
//! rest draws no frames.
//!
//! The frame plumbing is adapted from Rune's `examples/cursed-settings/src/gfx.rs` (MIT License,
//! Copyright (c) 2026 Anomaly).

mod gpu;

use rune::compose::{is_glyph, Compositor, Frame};
use rune::render::{Instance, KIND_LAYER, KIND_LAYER_END, KIND_RECT};
use rune_fx::{Fx, FxFrame, FxLayer, GrainParams, LiquidMetalParams, Shape};
use rune_light::{Light, LightRenderer, Prim, Scene, Settings, TextPolicy};

use gpu::{pass, Res, HDR};

/// A mark: how an element stands on the window, and the effect drawn over it. Bit 31 keeps
/// every explicit mark non-zero (a zero mark inherits the parent's).
pub fn mk(material: u8, node: u16) -> u32 {
    (1 << 31) | ((material as u32) << 16) | node as u32
}

fn mark_node(m: u32) -> u16 {
    (m & 0xFFFF) as u16
}

fn mark_material(m: u32) -> u8 {
    ((m >> 16) & 0xFF) as u8
}

/// How a marked element stands on the window.
pub mod mat {
    /// Flat: lit as the case it sits on (stops a parent's mark from reaching it).
    pub const FLAT: u8 = 0;
    /// A group of rows, a card: a low slab.
    pub const PANEL: u8 = 1;
    /// A drawn stop's knob, standing out of the jamb.
    pub const KNOB_ON: u8 = 2;
    /// A stop's knob pushed in.
    pub const KNOB_OFF: u8 = 3;
    /// A drawn stop tablet.
    pub const TAB_ON: u8 = 4;
    /// A stop tablet that's off.
    pub const TAB_OFF: u8 = 5;
    /// An engraved nameplate.
    pub const PLAQUE: u8 = 6;
    /// A small status light: glows.
    pub const LED: u8 = 7;
    /// Drawn at its own colours, unlit: the organ's panel pictures.
    pub const UNLIT: u8 = 8;
}

/// Effects drawn over a marked element.
pub mod node {
    pub const NONE: u16 = 0;
    /// A thin rim of brushed gold.
    pub const GOLD: u16 = 1;
}

/// How a marked rect stands on the window (device px).
fn prim(ins: &Instance, material: u8, s: f32) -> Option<Prim> {
    if ins.fill[3] < 0.02 {
        return None;
    }
    let a = ins.fill[3].max(1e-4);
    let albedo = [ins.fill[0] / a, ins.fill[1] / a, ins.fill[2] / a];
    let p = Prim::from_rune(ins.rect, ins.radii).albedo(albedo);
    Some(match material {
        mat::PANEL => p.raised(2.5 * s).bevel(4.0 * s, 1.2 * s).gloss(0.3, 0.5),
        mat::KNOB_ON => p
            .floating(4.0 * s, 13.0 * s)
            .bevel(22.0 * s, 7.0 * s)
            .gloss(0.85, 0.26),
        mat::KNOB_OFF => p.raised(2.5 * s).bevel(22.0 * s, 5.0 * s).gloss(0.55, 0.36),
        mat::TAB_ON => p.raised(5.0 * s).bevel(5.0 * s, 1.8 * s).gloss(0.6, 0.36),
        mat::TAB_OFF => p.raised(1.5 * s).bevel(4.0 * s, 1.0 * s).gloss(0.35, 0.5),
        mat::PLAQUE => p.raised(2.0 * s).bevel(3.0 * s, 1.0 * s).gloss(0.9, 0.2),
        mat::LED => p
            .on(1.0 * s)
            .emissive([albedo[0] * 2.5, albedo[1] * 2.5, albedo[2] * 2.5]),
        mat::UNLIT => p.unlit(),
        _ => return None,
    })
}

fn linear(rgb: u32) -> [f32; 3] {
    let f = rune::color::srgb_decode;
    let c = |shift: u32| f(((rgb >> shift) & 0xFF) as f32 / 255.0);
    [c(16), c(8), c(0)]
}

/// The lights: a warm desk lamp above the window's top edge in the dark (ebony) look, soft
/// daylight from the upper left in the light one. Positions in device px.
fn lighting(dark: bool, w: f32, h: f32, s: f32) -> (Vec<Light>, Settings) {
    if dark {
        let lamp = Light::point(w * 0.5, -h * 0.04, 380.0 * s)
            .color(linear(0xFFDDB0))
            .intensity(1.6)
            .radius(60.0 * s)
            .range(2400.0 * s)
            .specular(1.2);
        let settings = Settings {
            ambient: [0.8, 0.78, 0.76],
            albedo_floor: 0.2,
            rim: 0.8,
            contact_ao: 0.4,
            background_gloss: 0.1,
            text: TextPolicy {
                floor: 0.94,
                ceiling: 1.08,
                lit: 0.4,
                specular: 0.03,
            },
            ..Default::default()
        };
        (vec![lamp], settings)
    } else {
        let window = Light::point(-w * 0.1, -h * 0.2, 900.0 * s)
            .color(linear(0xFFF8EE))
            .intensity(0.45)
            .radius(260.0 * s)
            .range(6000.0 * s)
            .specular(0.6);
        let settings = Settings {
            ambient: [0.97, 0.96, 0.95],
            rim: 0.35,
            contact_ao: 0.25,
            text: TextPolicy {
                floor: 0.96,
                ceiling: 1.04,
                lit: 0.25,
                specular: 0.0,
            },
            ..Default::default()
        };
        (vec![window], settings)
    }
}

/// The lighting compositor; one per window.
#[derive(Default)]
pub struct Gfx {
    res: Option<Res>,
}

impl<S: 'static> Compositor<S> for Gfx {
    fn animating(&self) -> bool {
        false
    }

    fn release_gpu(&mut self) {
        self.res = None;
    }

    fn render(&mut self, f: &mut Frame<'_, S>) {
        let device_key = f.device_key();
        if self
            .res
            .as_ref()
            .is_none_or(|r| r.device_key != device_key || r.size != f.size || r.format != f.format)
        {
            self.res = None;
            self.res = Some(Res::new(f.device, device_key, f.size, f.format, f.ui));
        }
        let res = self.res.as_mut().expect("built above");
        let rt = &mut *f.rt;
        let env = rt.env();
        let scale = env.scale;
        let t = rt.t as f32;
        let (w, h) = f.size;
        let clear = rt.clear_color();

        // ---- the lit input and the marked surfaces. Text stays in the frame, lit as the surface
        // it's on: a separate text layer would draw text that a dialog or menu covers over it.
        let paint = rt.paint_buffers_mut();
        let mut base = Vec::new();
        let mut prims: Vec<Prim> = Vec::new();
        let mut layers: Vec<FxLayer> = Vec::new();
        let mut opacity = 1.0f32;
        let mut stack = Vec::new();
        for (i, ins) in paint.instances.iter().enumerate() {
            if ins.params[1] == KIND_LAYER {
                stack.push(opacity);
                opacity *= if ins.fill[3].is_finite() {
                    ins.fill[3].clamp(0.0, 1.0)
                } else {
                    1.0
                };
                continue;
            }
            if ins.params[1] == KIND_LAYER_END {
                opacity = stack.pop().unwrap_or(1.0);
                continue;
            }
            let mut ins = *ins;
            ins.scale_opacity(opacity);
            base.push(ins);
            if is_glyph(&ins) || ins.params[1] != KIND_RECT {
                continue;
            }
            let m = paint.marks.get(i).copied().unwrap_or(0);
            if let Some(p) = prim(&ins, mark_material(m), scale) {
                prims.push(p);
            }
            if mark_node(m) == node::GOLD && ins.fill[3] > 0.02 {
                let r = ins.rect;
                let shape = Shape::rounded(
                    r[0] / scale,
                    r[1] / scale,
                    r[2] / scale,
                    r[3] / scale,
                    ins.radii[0] / scale,
                );
                // still satin brass: no flow, so it never animates
                let gold = LiquidMetalParams {
                    flow: 0.0,
                    speed: 0.0,
                    dome: 0.22,
                    bevel: 2.0,
                    contrast: 1.05,
                    ..LiquidMetalParams::gold()
                };
                layers.push(
                    Fx::fill(gold.border(1.5))
                        .on(shape)
                        .reduced(true)
                        .seed(i as u32)
                        .at(t),
                );
            }
        }
        if env.system_dark {
            // a fine static grain, so the large dark areas read as a material, not a flat fill
            let (vw, vh) = (w as f32 / scale, h as f32 / scale);
            layers.push(
                Fx::grain(GrainParams {
                    amount: 0.007,
                    fps: 0.0,
                    feather: 0.0,
                })
                .on(Shape::rounded(0.0, 0.0, vw, vh, 0.0))
                .reduced(true)
                .at(t),
            );
        }

        // ---- upload, light, draw, resolve
        let ranges =
            f.ui.prepare_lists(f.device, f.queue, paint.atlas, &[&base], f.size);
        res.fx.prepare_with_encoder(
            f.device,
            f.queue,
            &mut *f.encoder,
            &FxFrame {
                viewport: [w, h],
                scale,
                layers: &layers,
                backdrop: None,
                sources: &[],
            },
            &[],
        );
        let enc = &mut *f.encoder;
        let a = clear[3].max(1e-4);
        {
            let mut p = pass(
                enc,
                &res.base.view,
                Some([clear[0] / a, clear[1] / a, clear[2] / a, 1.0]),
            );
            f.ui.draw_range(&mut p, HDR, ranges[0].clone());
        }
        // no separate text: an empty layer
        drop(pass(enc, &res.text.view, Some([0.0; 4])));
        let (lights, mut settings) = lighting(env.system_dark, w as f32, h as f32, scale);
        settings.time = t;
        let light = res
            .light
            .get_or_insert_with(|| LightRenderer::new(f.device, f.queue, w, h, HDR));
        let lit = light.render(
            f.device,
            f.queue,
            enc,
            &Scene {
                prims: &prims,
                lights: &lights,
                settings,
                emission: None,
            },
            &res.base.view,
            &res.text.view,
            &res.lit.view,
        );
        {
            let mut rp = pass(enc, &res.scene.view, Some(clear));
            if lit {
                rp.set_pipeline(&res.blit.pipeline);
                rp.set_bind_group(0, &res.blit_bg, &[]);
                rp.draw(0..3, 0..1);
            } else {
                f.ui.draw_range(&mut rp, HDR, ranges[0].clone());
            }
            for i in 0..layers.len() {
                res.fx.draw_layer(&mut rp, i);
            }
        }
        let mut p = pass(enc, f.target, Some([0.0, 0.0, 0.0, 1.0]));
        p.set_pipeline(&res.resolve.pipeline);
        p.set_bind_group(0, &res.resolve_bg, &[]);
        p.draw(0..3, 0..1);
    }
}
