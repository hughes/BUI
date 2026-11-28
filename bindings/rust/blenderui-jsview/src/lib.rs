//! The JavaScript view of a BUI window, shared by the JavaScript runtimes
//! (`blenderui-node`: Node.js / Bun through napi-rs; `blenderui-qjs`: the
//! embedded QuickJS runtime).
//!
//! JavaScript keeps a retained tree and sends what changed as ops (an `i32`
//! array plus a string table); [`JsView`] applies them to its mirror of the
//! tree and renders it. Events go back through a [`Sink`]. The functions at
//! the end run the window operations both runtimes expose (open, commit,
//! frame, close, screenshot, bounds, click) on the UI thread.
//!
//! SPDX-License-Identifier: GPL-2.0-or-later

use std::collections::HashMap;
use std::sync::Arc;

use blenderui::prelude::*;

pub mod motion;
pub mod shell;

/// An event from a window (`kind`: the DOM name of an `ev` bit, such as click,
/// mousedown, pointermove, wheel, keydown, focus, scroll, pressdrag, change,
/// input, pinch, rotate or pan; or frame, close).
#[derive(Clone, Debug, Default)]
pub struct Event {
    pub kind: String,
    pub window: u32,
    /// The node whose listener fired.
    pub target: u32,
    pub x: f64,
    pub y: f64,
    /// 0 left, 1 middle, 2 right (DOM numbering).
    pub button: u32,
    pub click_count: u32,
    /// The DOM `buttons` bits held (1 left, 2 right, 4 middle).
    pub buttons: u32,
    /// `pressdrag`: the compass direction; `pointer*`: the pointer type.
    pub direction: Option<String>,
    /// `pressdrag`: where the press started; `scroll`: the scroll offsets.
    pub dx: f64,
    pub dy: f64,
    /// `wheel`: lines (positive scrolls the content up); `pinch`: the scale change (0.1 = 10%
    /// larger); `rotate`: degrees, positive counter-clockwise.
    pub delta: f64,
    /// `pan`: logical pixels the content follows the fingers, x right, y down.
    pub delta_x: f64,
    pub delta_y: f64,
    /// `pan`: "drag" while a finger is down, "fling" as the content coasts on, "end" when it lifted.
    pub phase: Option<&'static str>,
    pub key: Option<String>,
    pub key_char: Option<String>,
    pub value: Option<String>,
    pub checked: bool,
    pub number: f64,
    pub shift: bool,
    pub ctrl: bool,
    pub alt: bool,
    /// `motion`: a plain object's values, for `onUpdate`
    pub values: Option<Vec<f64>>,
}

/// `Event::target` of the window own `focus` and `blur` (an element gets its node).
pub const WINDOW: u32 = u32::MAX;

/// Where a window's events go (called on the UI thread).
pub type Sink = Arc<dyn Fn(Event)>;

/// A window as JavaScript opens it.
#[derive(Clone, Debug, Default)]
pub struct WindowConfig {
    pub title: Option<String>,
    pub width: Option<f64>,
    pub height: Option<f64>,
    pub resizable: Option<bool>,
    pub gpu: Option<bool>,
    /// Per-pixel alpha, only the elements show.
    pub transparent: Option<bool>,
    /// Above other windows.
    pub always_on_top: Option<bool>,
    /// `false`: no frame.
    pub frame: Option<bool>,
    pub layer_shell: Option<LayerShellConfig>,
}

/// A layer-shell surface as JavaScript asks for it: the names of `index.d.ts`, checked there.
#[derive(Clone, Debug, Default)]
pub struct LayerShellConfig {
    pub layer: Option<String>,
    pub anchor: Option<Vec<String>>,
    pub exclusive_zone: Option<f64>,
    pub keyboard: Option<String>,
}

impl From<&LayerShellConfig> for LayerShellOptions {
    fn from(c: &LayerShellConfig) -> Self {
        let edge = |name: &str| match name {
            "top" => Anchor::TOP,
            "bottom" => Anchor::BOTTOM,
            "left" => Anchor::LEFT,
            "right" => Anchor::RIGHT,
            _ => Anchor::default(),
        };
        LayerShellOptions {
            layer: match c.layer.as_deref() {
                Some("background") => Layer::Background,
                Some("bottom") => Layer::Bottom,
                Some("top") => Layer::Top,
                _ => Layer::Overlay,
            },
            anchor: c.anchor.iter().flatten().fold(Anchor::default(), |a, e| a | edge(e)),
            exclusive_zone: c.exclusive_zone.map(|z| px(z as f32)),
            keyboard_interactivity: match c.keyboard.as_deref() {
                Some("exclusive") => KeyboardInteractivity::Exclusive,
                Some("on-demand") => KeyboardInteractivity::OnDemand,
                _ => KeyboardInteractivity::None,
            },
        }
    }
}

/// The window kind: a layer surface wins over `alwaysOnTop`.
fn window_kind(config: &WindowConfig) -> WindowKind {
    match (&config.layer_shell, config.always_on_top) {
        (Some(l), _) => WindowKind::LayerShell(l.into()),
        (None, Some(true)) => WindowKind::Floating,
        (None, _) => WindowKind::Normal,
    }
}

/// A layout box, logical pixels.
#[derive(Clone, Copy, Debug)]
pub struct Rect {
    pub x: f64,
    pub y: f64,
    pub width: f64,
    pub height: f64,
}

/// Ops (`commit`): opcode, then its arguments; `s` = index into the strings.
pub mod op {
    pub const CREATE: i32 = 0; // id, s(tag)
    pub const TEXT: i32 = 1; // id, s(text)
    pub const SET_ATTR: i32 = 2; // id, s(name), s(value)
    pub const REMOVE_ATTR: i32 = 3; // id, s(name)
    pub const APPEND: i32 = 4; // parent, child
    pub const INSERT: i32 = 5; // parent, child, before
    pub const REMOVE: i32 = 6; // parent, child
    pub const SET_TEXT: i32 = 7; // id, s(text)
    pub const LISTEN: i32 = 8; // id, event bits low 31, high bits (replaces)
    pub const FREE: i32 = 9; // id
    pub const MOTION: i32 = 10; // id, which (motion::MotionProp::parse), index into the commit motion props
    pub const CAPTURE: i32 = 11; // id, 1 hold the pointer for it / 0 let go
}

/// Event bits (`LISTEN`), matching `bindings/node/index.js`.
pub mod ev {
    pub const CLICK: u64 = 1 << 0;
    pub const MOUSE_DOWN: u64 = 1 << 1;
    pub const MOUSE_UP: u64 = 1 << 2;
    pub const MOUSE_MOVE: u64 = 1 << 3;
    pub const HOVER: u64 = 1 << 4;
    pub const WHEEL: u64 = 1 << 5;
    pub const KEY_DOWN: u64 = 1 << 6;
    pub const KEY_UP: u64 = 1 << 7;
    pub const CHANGE: u64 = 1 << 8;
    pub const INPUT: u64 = 1 << 9;
    pub const PINCH: u64 = 1 << 10;
    pub const ROTATE: u64 = 1 << 11;
    pub const PAN: u64 = 1 << 12;
    pub const DOUBLE_CLICK: u64 = 1 << 13;
    pub const AUX_CLICK: u64 = 1 << 14;
    pub const CONTEXT_MENU: u64 = 1 << 15;
    pub const MOUSE_OVER: u64 = 1 << 16;
    pub const MOUSE_OUT: u64 = 1 << 17;
    pub const POINTER_DOWN: u64 = 1 << 18;
    pub const POINTER_UP: u64 = 1 << 19;
    pub const POINTER_MOVE: u64 = 1 << 20;
    pub const POINTER_ENTER: u64 = 1 << 21;
    pub const POINTER_LEAVE: u64 = 1 << 22;
    pub const POINTER_OVER: u64 = 1 << 23;
    pub const POINTER_OUT: u64 = 1 << 24;
    pub const POINTER_CANCEL: u64 = 1 << 25;
    pub const GOT_CAPTURE: u64 = 1 << 26;
    pub const LOST_CAPTURE: u64 = 1 << 27;
    pub const KEY_PRESS: u64 = 1 << 28;
    pub const FOCUS: u64 = 1 << 29;
    pub const BLUR: u64 = 1 << 30;
    pub const FOCUS_IN: u64 = 1 << 31;
    pub const FOCUS_OUT: u64 = 1 << 32;
    pub const PRESS_DRAG: u64 = 1 << 33;
    pub const SCROLL: u64 = 1 << 34;
}

// ==========================================================================
// The retained tree (UI thread)

struct JsNode {
    tag: &'static str,
    key: SharedString,
    text: Option<SharedString>,
    attrs: Vec<(SharedString, SharedString)>,
    /// The `style` attribute, parsed once when set (renders reuse it).
    style: Option<Box<[blenderui::css::Decl]>>,
    children: Vec<u32>,
    events: u64,
    /// Motion's props (`initial`, `animate` ...), when it has any.
    motion: Option<Box<motion::NodeMotion>>,
    /// JavaScript removed it, and its `exit` animation runs first: the presence it goes with (0: none).
    exiting: u64,
}

/// `style="..."` parsed into declarations whose values are shared.
fn parse_style(css: &str) -> Box<[blenderui::css::Decl]> {
    blenderui::css::parse_declarations(css).into_iter().map(|d| blenderui::css::Decl {
        value: blenderui::css::Value::Shared(std::sync::Arc::from(&*d.value)),
        ..d
    }).collect()
}

/// Hashes a node id as itself: ids are unique, increasing integers.
#[derive(Default, Clone, Copy)]
struct IdHasher(u64);

impl std::hash::Hasher for IdHasher {
    fn finish(&self) -> u64 {
        self.0
    }
    fn write(&mut self, bytes: &[u8]) {
        for &b in bytes {
            self.0 = (self.0 << 8) | u64::from(b);
        }
    }
    fn write_u32(&mut self, n: u32) {
        self.0 = u64::from(n);
    }
}

type NodeMap = HashMap<u32, JsNode, std::hash::BuildHasherDefault<IdHasher>>;

/// One window's tree; node ids are per window, never reused (root = 0).
struct JsView {
    window: u32,
    nodes: NodeMap,
    sink: Sink,
    /// JS asked for an animation frame: tell it when this one renders.
    raf: bool,
    /// The next vsync frame is already scheduled (changes just wait for it).
    frame_scheduled: bool,
    /// Removed nodes whose `exit` animation runs: (parent, child, presence).
    leaving: Vec<(u32, u32, u64)>,
    /// Nodes JavaScript freed while some were leaving (a leaving subtree needs its nodes).
    freed: Vec<u32>,
}

/// Tag names as the `&'static str` elements need: HTML tags from the
/// table, others interned once.
fn intern_tag(tag: &str, custom: &mut HashMap<String, &'static str>) -> &'static str {
    if let Some((t, _)) = blenderui::html::TAGS.iter().find(|(t, _)| *t == tag) {
        return t;
    }
    *custom.entry(tag.to_string()).or_insert_with(|| Box::leak(tag.to_string().into_boxed_str()))
}

impl JsView {
    fn node(&mut self, id: i32) -> Option<&mut JsNode> {
        self.nodes.get_mut(&u32::try_from(id).ok()?)
    }

    fn put(&mut self, id: i32, n: JsNode) {
        if let Ok(i) = u32::try_from(id) {
            self.nodes.insert(i, n);
        }
    }

    fn apply(&mut self, ops: &[i32], strings: &[String], motion: &mut [Option<motion::MotionProp>],
             tags: &mut HashMap<String, &'static str>, capture: &mut Vec<(i32, bool)>) {
        let s = |k: i32| strings.get(k as usize).map(String::as_str).unwrap_or("");
        let mut i = 0;
        while i < ops.len() {
            let a = |k: usize| ops.get(i + k).copied().unwrap_or(-1);
            match ops[i] {
                op::CREATE => {
                    let tag = intern_tag(s(a(2)), tags);
                    self.put(a(1), JsNode { tag, key: format!("n{}", a(1)).into(), text: None, attrs: Vec::new(),
                                            style: None, children: Vec::new(), events: 0, motion: None, exiting: 0 });
                    i += 3;
                }
                op::TEXT => {
                    let text = s(a(2)).to_string();
                    self.put(a(1), JsNode { tag: "", key: SharedString::Borrowed(""), text: Some(text.into()),
                                            attrs: Vec::new(), style: None, children: Vec::new(), events: 0, motion: None, exiting: 0 });
                    i += 3;
                }
                op::SET_ATTR => {
                    let (name, value) = (s(a(2)).to_string(), s(a(3)).to_string());
                    if let Some(n) = self.node(a(1)) {
                        if name == "style" {
                            n.style = Some(parse_style(&value));
                        }
                        match n.attrs.iter_mut().find(|(k, _)| *k == name) {
                            Some((_, v)) => *v = value.into(),
                            None => n.attrs.push((name.into(), value.into())),
                        }
                    }
                    i += 4;
                }
                op::REMOVE_ATTR => {
                    let name = s(a(2));
                    if let Some(n) = self.node(a(1)) {
                        if name == "style" {
                            n.style = None;
                        }
                        n.attrs.retain(|(k, _)| k != name);
                    }
                    i += 3;
                }
                op::APPEND => {
                    let child = a(2) as u32;
                    self.stay(child);
                    if let Some(n) = self.node(a(1)) {
                        n.children.retain(|&c| c != child);
                        n.children.push(child);
                    }
                    i += 3;
                }
                op::INSERT => {
                    let (child, before) = (a(2) as u32, a(3) as u32);
                    self.stay(child);
                    if let Some(n) = self.node(a(1)) {
                        n.children.retain(|&c| c != child);
                        let at = n.children.iter().position(|&c| c == before).unwrap_or(n.children.len());
                        n.children.insert(at, child);
                    }
                    i += 4;
                }
                op::REMOVE => {
                    let (parent, child) = (a(1) as u32, a(2) as u32);
                    if self.nodes.get(&child).is_some_and(|c| c.motion.as_ref().is_some_and(|m| m.has_exit())) {
                        // animates out first, where it is (Motion's AnimatePresence)
                        let id = blenderui::motion::presence_id();
                        if let Some(c) = self.nodes.get_mut(&child) {
                            c.exiting = id;
                        }
                        self.leaving.push((parent, child, id));
                    } else if let Some(n) = self.node(a(1)) {
                        n.children.retain(|&c| c != child);
                    }
                    i += 3;
                }
                op::SET_TEXT => {
                    let text = s(a(2)).to_string();
                    if let Some(n) = self.node(a(1)) {
                        n.text = Some(text.into());
                    }
                    i += 3;
                }
                op::LISTEN => {
                    let bits = u64::from(a(2) as u32) | (u64::from(a(3) as u32) << 31);
                    if let Some(n) = self.node(a(1)) {
                        n.events = bits;
                    }
                    i += 4;
                }
                op::CAPTURE => {
                    capture.push((a(1), a(2) != 0));
                    i += 3;
                }
                op::MOTION => {
                    let p = usize::try_from(a(3)).ok().and_then(|k| motion.get_mut(k)?.take());
                    if let (Some(n), Some(p)) = (self.node(a(1)), p) {
                        n.motion.get_or_insert_with(Box::default).set(p);
                    }
                    i += 4;
                }
                op::FREE => {
                    if let Ok(k) = u32::try_from(a(1)) {
                        if self.leaving.is_empty() {
                            self.nodes.remove(&k);
                        } else {
                            self.freed.push(k);
                        }
                    }
                    i += 2;
                }
                _ => break, // malformed: stop rather than misread
            }
        }
    }

    /// A node put back in the tree while it was leaving stays.
    fn stay(&mut self, child: u32) {
        if let Some(k) = self.leaving.iter().position(|l| l.1 == child) {
            let (parent, _, _) = self.leaving.swap_remove(k);
            if let Some(c) = self.nodes.get_mut(&child) {
                c.exiting = 0;
            }
            if let Some(p) = self.nodes.get_mut(&parent) {
                p.children.retain(|&c| c != child);
            }
        }
    }

    /// Nodes whose exit animations ended go now (and the nodes JavaScript freed meanwhile).
    fn reap(&mut self) {
        let mut k = 0; // (nothing leaving still drains `freed` below)
        while k < self.leaving.len() {
            let (parent, child, id) = self.leaving[k];
            if blenderui::motion::exit_done(id) {
                self.leaving.swap_remove(k);
                if let Some(p) = self.nodes.get_mut(&parent) {
                    p.children.retain(|&c| c != child);
                }
            } else {
                k += 1;
            }
        }
        if self.leaving.is_empty() {
            for k in std::mem::take(&mut self.freed) {
                self.nodes.remove(&k);
            }
        }
    }

    fn build(&self, id: u32) -> AnyElement {
        let Some(n) = self.nodes.get(&id) else {
            return String::new().into_any_element();
        };
        if n.exiting != 0 {
            // taken away: its `exit` is its only target
            return blenderui::motion::exiting_scope(n.exiting, || self.build_node(id, n)).0;
        }
        self.build_node(id, n)
    }

    fn build_node(&self, id: u32, n: &JsNode) -> AnyElement {
        if let Some(t) = &n.text {
            return t.clone().into_any_element();
        }
        let mut d = Div::new(n.tag).key(n.key.clone());
        for (k, v) in &n.attrs {
            d = match &**k {
                "class" | "className" => d.class(v.clone()),
                "style" => d, // parsed: below
                "id" => d.id(v.clone()),
                _ => d.attr(k.clone(), v.clone()),
            };
        }
        if let Some(s) = &n.style {
            d = d.style(&s[..]);
        }
        if n.events != 0 {
            d = self.listeners(d, id, n.events);
        }
        if let Some(m) = &n.motion {
            d = m.apply(d);
        }
        for &c in &n.children {
            d = d.child(self.build(c));
        }
        if n.tag == "bui-screen" {
            d = blenderui::screen::screen_element(d); // Blender's screen: the kit lays its areas out
        }
        d.into_any_element()
    }

    fn listeners(&self, mut d: Div, id: u32, bits: u64) -> Div {
        fn at(e: &mut Event, p: Point<Pixels>) {
            (e.x, e.y) = (f64::from(p.x.0), f64::from(p.y.0));
        }
        let base = Event { window: self.window, target: id, ..Default::default() };
        let send = {
            let t = self.sink.clone();
            move |e: Event| t(e)
        };
        fn mods(e: &mut Event, m: &Modifiers) {
            (e.shift, e.ctrl, e.alt) = (m.shift, m.control, m.alt);
        }
        fn button(b: &MouseButton) -> u32 {
            match b {
                MouseButton::Left => 0,
                MouseButton::Middle => 1,
                MouseButton::Right => 2,
            }
        }
        // The deepest listening node gets the event, and native propagation
        // stops there: JavaScript bubbles it through its own tree, so
        // stopPropagation() works. Hover (mouseenter / mouseleave) doesn't bubble.
        macro_rules! on {
            ($bit:expr, $method:ident $(($arg:expr))?, |$e:ident, $ev:ident| $body:block) => {
                on!(@ true, $bit, $method $(($arg))?, |$e, $ev| $body)
            };
            (@ $stop:expr, $bit:expr, $method:ident $(($arg:expr))?, |$e:ident, $ev:ident| $body:block) => {
                if bits & $bit != 0 {
                    let (send, base) = (send.clone(), base.clone());
                    d = d.$method($($arg,)? move |$ev, _, app| {
                        let mut $e = base.clone();
                        $body
                        send($e);
                        if $stop {
                            app.stop_propagation();
                        }
                    });
                }
            };
        }
        on!(ev::CLICK, on_click, |e, c| {
            e.kind = "click".into();
            at(&mut e, c.up.position);
            e.button = button(&c.up.button);
            e.click_count = c.down.click_count as u32;
            mods(&mut e, &c.up.modifiers);
        });
        on!(ev::MOUSE_DOWN, on_any_mouse_down, |e, m| {
            e.kind = "mousedown".into();
            at(&mut e, m.position);
            e.button = button(&m.button);
            e.click_count = m.click_count as u32;
            mods(&mut e, &m.modifiers);
        });
        for b in [MouseButton::Left, MouseButton::Middle, MouseButton::Right] {
            on!(ev::MOUSE_UP, on_mouse_up(b.clone()), |e, m| {
                e.kind = "mouseup".into();
                at(&mut e, m.position);
                e.button = button(&m.button);
                mods(&mut e, &m.modifiers);
            });
        }
        on!(ev::MOUSE_MOVE, on_mouse_move, |e, m| {
            e.kind = "mousemove".into();
            at(&mut e, m.position);
            mods(&mut e, &m.modifiers);
        });
        on!(@ false, ev::HOVER, on_hover, |e, h| {
            e.kind = if *h { "mouseenter" } else { "mouseleave" }.into();
        });
        on!(ev::WHEEL, on_scroll_wheel, |e, w| {
            e.kind = "wheel".into();
            at(&mut e, w.position);
            e.delta = w.delta as f64;
            mods(&mut e, &w.modifiers);
        });
        on!(ev::PINCH, on_pinch, |e, p| {
            e.kind = "pinch".into();
            at(&mut e, p.position);
            e.delta = f64::from(p.delta);
            mods(&mut e, &p.modifiers);
        });
        on!(ev::ROTATE, on_rotate, |e, r| {
            e.kind = "rotate".into();
            at(&mut e, r.position);
            e.delta = f64::from(r.degrees);
            mods(&mut e, &r.modifiers);
        });
        // Stopping the propagation here takes the drag (nothing scrolls under an element listening
        // for `pan`, CSS's `touch-action: none`): JavaScript hears of it later, on its own thread.
        on!(ev::PAN, on_pan, |e, p| {
            e.kind = "pan".into();
            at(&mut e, p.position);
            (e.delta_x, e.delta_y) = (f64::from(p.delta.x.0), f64::from(p.delta.y.0));
            e.phase = Some(match p.phase {
                ScrollPhase::Wheel => "wheel",
                ScrollPhase::Drag => "drag",
                ScrollPhase::Fling => "fling",
                ScrollPhase::End => "end",
            });
            mods(&mut e, &p.modifiers);
        });
        on!(ev::KEY_DOWN, on_key_down, |e, k| {
            e.kind = "keydown".into();
            e.key = Some(k.keystroke.key.clone());
            e.key_char = k.keystroke.key_char.clone();
            mods(&mut e, &k.keystroke.modifiers);
        });
        on!(ev::KEY_UP, on_key_up, |e, k| {
            e.kind = "keyup".into();
            e.key = Some(k.keystroke.key.clone());
            e.key_char = k.keystroke.key_char.clone();
            mods(&mut e, &k.keystroke.modifiers);
        });
        on!(ev::CHANGE, on_change, |e, c| {
            e.kind = "change".into();
            (e.value, e.checked, e.number) = (Some(c.value.clone()), c.checked, c.number);
        });
        on!(ev::INPUT, on_input, |e, c| {
            e.kind = "input".into();
            (e.value, e.checked, e.number) = (Some(c.value.clone()), c.checked, c.number);
        });
        // the rest of HTML events, as tables: the Rust method, the DOM name
        macro_rules! pointer {
            ($($bit:ident, $method:ident, $name:expr;)*) => {$(
                on!(ev::$bit, $method, |e, p| {
                    e.kind = $name.into();
                    at(&mut e, p.position);
                    e.button = p.button.as_ref().map_or(0, button);
                    e.buttons = u32::from(p.buttons);
                    e.click_count = p.click_count as u32;
                    e.direction = Some("mouse".into());
                    mods(&mut e, &p.modifiers);
                });
            )*};
        }
        pointer! {
            POINTER_DOWN, on_pointer_down, "pointerdown";
            POINTER_UP, on_pointer_up, "pointerup";
            POINTER_MOVE, on_pointer_move, "pointermove";
            POINTER_OVER, on_pointer_over, "pointerover";
            POINTER_OUT, on_pointer_out, "pointerout";
            POINTER_CANCEL, on_pointer_cancel, "pointercancel";
            GOT_CAPTURE, on_got_pointer_capture, "gotpointercapture";
            LOST_CAPTURE, on_lost_pointer_capture, "lostpointercapture";
        }
        on!(@ false, ev::POINTER_ENTER, on_pointer_enter, |e, p| {
            e.kind = "pointerenter".into();
            at(&mut e, p.position);
            e.direction = Some("mouse".into());
        });
        on!(@ false, ev::POINTER_LEAVE, on_pointer_leave, |e, p| {
            e.kind = "pointerleave".into();
            at(&mut e, p.position);
            e.direction = Some("mouse".into());
        });
        macro_rules! hover {
            ($($bit:ident, $method:ident, $name:expr;)*) => {$(
                on!(ev::$bit, $method, |e, m| {
                    e.kind = $name.into();
                    at(&mut e, m.position);
                    mods(&mut e, &m.modifiers);
                });
            )*};
        }
        hover! {
            MOUSE_OVER, on_mouse_over, "mouseover";
            MOUSE_OUT, on_mouse_out, "mouseout";
        }
        macro_rules! click {
            ($($bit:ident, $method:ident, $name:expr;)*) => {$(
                on!(ev::$bit, $method, |e, c| {
                    e.kind = $name.into();
                    at(&mut e, c.up.position);
                    e.button = button(&c.up.button);
                    e.click_count = c.down.click_count as u32;
                    mods(&mut e, &c.up.modifiers);
                });
            )*};
        }
        click! {
            DOUBLE_CLICK, on_double_click, "dblclick";
            AUX_CLICK, on_aux_click, "auxclick";
        }
        on!(ev::CONTEXT_MENU, on_context_menu, |e, c| {
            e.kind = "contextmenu".into();
            at(&mut e, c.position);
            e.button = 2;
            mods(&mut e, &c.modifiers);
        });
        on!(ev::KEY_PRESS, on_key_press, |e, k| {
            e.kind = "keypress".into();
            e.key = Some(k.keystroke.key.clone());
            e.key_char = k.keystroke.key_char.clone();
            mods(&mut e, &k.keystroke.modifiers);
        });
        on!(@ false, ev::FOCUS, on_focus, |e, _f| { e.kind = "focus".into(); });
        on!(@ false, ev::BLUR, on_blur, |e, _f| { e.kind = "blur".into(); });
        on!(ev::FOCUS_IN, on_focus_in, |e, _f| { e.kind = "focusin".into(); });
        on!(ev::FOCUS_OUT, on_focus_out, |e, _f| { e.kind = "focusout".into(); });
        on!(ev::PRESS_DRAG, on_press_drag, |e, p| {
            e.kind = "pressdrag".into();
            at(&mut e, p.position);
            (e.dx, e.dy) = (p.start.x.0 as f64, p.start.y.0 as f64);
            e.button = button(&p.button);
            e.direction = Some(format!("{:?}", p.direction).to_lowercase());
            mods(&mut e, &p.modifiers);
        });
        on!(@ false, ev::SCROLL, on_scroll, |e, sc| {
            e.kind = "scroll".into();
            (e.dx, e.dy) = (sc.offset.x.0 as f64, sc.offset.y.0 as f64);
        });
        d
    }
}

impl Render for JsView {
    fn render(&mut self, window: &mut Window, _: &mut Context<Self>) -> impl IntoElement {
        self.frame_scheduled = false;
        self.reap();
        if self.raf {
            // requestAnimationFrame: JS runs its callbacks while this frame
            // presents, and the next vsync frame is scheduled now (as a
            // browser does), so their changes make it into that frame
            self.raf = false;
            self.frame_scheduled = true;
            window.request_animation_frame();
            (self.sink)(Event { kind: "frame".into(), window: self.window, ..Default::default() });
        }
        self.build(0)
    }
}

/// UI-thread state: JS window ids -> windows.
#[derive(Default)]
pub struct UiState {
    windows: HashMap<u32, WindowHandle<JsView>>,
    by_native: HashMap<usize, u32>,
    tags: HashMap<String, &'static str>,
}

impl JsView {
    /// A view of window `window` (JavaScript's id) with an empty `<body>` as node 0.
    pub fn new(window: u32, sink: Sink) -> JsView {
        let mut v = JsView { window, nodes: NodeMap::default(), sink, raf: false, frame_scheduled: false, leaving: Vec::new(), freed: Vec::new() };
        v.put(0, JsNode { tag: "body", key: "n0".into(), text: None, attrs: Vec::new(),
                          style: None, children: Vec::new(), events: 0, motion: None, exiting: 0 });
        v
    }
}

// ==========================================================================
// Window operations (UI thread)

/// Set up the UI-thread state; `sink` also gets `close`, `focus` and `blur` events.
pub fn init(cx: &mut App, sink: Sink) {
    cx.set_global(UiState::default());
    cx.set_global(WindowSink(sink));
    cx.on_window_activation(|id, active, cx| {
        let Some(w) = cx.global::<UiState>().by_native.get(&id.0).copied() else { return };
        let kind = if active { "focus" } else { "blur" };
        cx.global::<WindowSink>().0(Event { kind: kind.into(), window: w, target: WINDOW, ..Default::default() });
    });
    cx.on_window_closed(|id, cx| {
        let Some(w) = cx.global::<UiState>().by_native.get(&id.0).copied() else { return };
        let st = cx.global_mut::<UiState>();
        st.windows.remove(&w);
        st.by_native.remove(&id.0);
        let sink = cx.global::<WindowSink>().0.clone();
        sink(Event { kind: "close".into(), window: w, ..Default::default() });
    });
}

struct WindowSink(Sink);

/// Open window `id` (chosen by JavaScript); its events go to `sink`.
pub fn open_window(cx: &mut App, id: u32, config: WindowConfig, sink: Sink) {
    let kind = window_kind(&config);
    let opts = blenderui::WindowOptions {
        window_bounds: Some(WindowBounds::Windowed(Bounds {
            origin: point(px(0.0), px(0.0)),
            size: size(px(config.width.unwrap_or(800.0) as f32), px(config.height.unwrap_or(600.0) as f32)),
        })),
        titlebar: config.title.map(|t| TitlebarOptions { title: Some(t.into()) }),
        is_resizable: config.resizable,
        gpu: config.gpu,
        window_background: if config.transparent == Some(true) {
            WindowBackgroundAppearance::Transparent
        } else {
            WindowBackgroundAppearance::Opaque
        },
        kind,
        window_decorations: if config.frame == Some(false) {
            WindowDecorations::Client
        } else {
            WindowDecorations::Server
        },
        ..Default::default()
    };
    let handle = cx.open_window(opts, |_, cx| cx.new(|_| JsView::new(id, sink.clone())));
    match handle {
        Ok(handle) => {
            let st = cx.global_mut::<UiState>();
            st.by_native.insert(handle.id.0, id);
            st.windows.insert(id, handle);
        }
        Err(e) => {
            // Say why, then close the window for JavaScript: with quitOnLastWindowClosed the app
            // ends instead of running with nothing to see.
            eprintln!("blenderui: could not open window {id}: {e}. Is there a display? Check \
                       DISPLAY (X11) or WAYLAND_DISPLAY and XDG_RUNTIME_DIR (Wayland).");
            sink(Event { kind: "close".into(), window: id, ..Default::default() });
        }
    }
}

/// Apply a batch of ops to window `window` and re-render it: right away, or
/// (`animated`, during requestAnimationFrame) on the next vsync. `motion`:
/// the Motion props the batch's `MOTION` ops set.
pub fn commit(cx: &mut App, window: u32, ops: &[i32], strings: &[String], mut props: Vec<Option<motion::MotionProp>>,
              animated: bool) {
    let Some(handle) = cx.global::<UiState>().windows.get(&window).cloned() else { return };
    if !props.is_empty() {
        let m = motion::motions(cx);
        for p in props.iter_mut().flatten() {
            p.resolve(m);
        }
    }
    let mut tags = std::mem::take(&mut cx.global_mut::<UiState>().tags);
    handle.update(cx, |v, w, app| {
        let mut capture = Vec::new();
        v.apply(ops, strings, &mut props, &mut tags, &mut capture);
        for (id, on) in capture {
            let Some(n) = v.nodes.get(&(id as u32)) else { continue };
            // its key: an `id` attribute value, else "n<node>" (as `build` gives it)
            let key = n.attrs.iter().find(|(k, _)| k == "id").map_or_else(|| n.key.clone(), |(_, v)| v.clone());
            if on { w.capture_pointer_for(app, &key) } else { w.release_pointer_capture(app) }
        }
        if !animated {
            w.refresh(); // this window only
        } else if !v.frame_scheduled {
            v.frame_scheduled = true;
            w.request_animation_frame();
        }
    });
    cx.global_mut::<UiState>().tags = tags;
}

/// Send a `frame` event when window `window` next renders (vsync).
pub fn request_frame(cx: &mut App, window: u32) {
    if let Some(handle) = cx.global::<UiState>().windows.get(&window).cloned() {
        handle.update(cx, |v, w, _| {
            v.raf = true;
            if !v.frame_scheduled {
                v.frame_scheduled = true;
                w.request_animation_frame();
            }
        });
    }
}

/// Start a view transition in window `window` (`Window::start_view_transition`): its page as it is
/// now animates to what the next commit renders.
pub fn start_view_transition(cx: &mut App, window: u32) {
    if let Some(handle) = cx.global::<UiState>().windows.get(&window).cloned() {
        handle.update(cx, |_, w, cx| w.start_view_transition(cx));
    }
}

pub fn close_window(cx: &mut App, window: u32) {
    let st = cx.global_mut::<UiState>();
    if let Some(h) = st.windows.remove(&window) {
        st.by_native.remove(&h.id.0);
        cx.close_window(h.id);
    }
}

/// How many windows are open.
pub fn window_count(cx: &App) -> usize {
    cx.try_global::<UiState>().map_or(0, |s| s.windows.len())
}

/// Close every window.
pub fn close_all(cx: &mut App) {
    let ids: Vec<WindowId> = cx.global::<UiState>().windows.values().map(|h| h.id).collect();
    for id in ids {
        cx.close_window(id);
    }
    let st = cx.global_mut::<UiState>();
    st.windows.clear();
    st.by_native.clear();
}

/// Render window `window`: `(width, height, RGBA bytes)` in device pixels.
pub fn screenshot(cx: &mut App, window: u32) -> Option<(u32, u32, Vec<u8>)> {
    let handle = cx.global::<UiState>().windows.get(&window).cloned()?;
    let (w, h, px) = cx.draw(handle.id);
    let mut rgba = Vec::with_capacity(px.len() * 4);
    for p in px {
        rgba.extend_from_slice(&[(p >> 16) as u8, (p >> 8) as u8, p as u8, 255]);
    }
    Some((w as u32, h as u32, rgba))
}

/// The native window's actual GPU backend; None for software, startup or a closed window.
pub fn gpu_api(cx: &mut App, window: u32) -> Option<&'static str> {
    let handle = cx.global::<UiState>().windows.get(&window).cloned()?;
    handle.update(cx, |_, w, _| {
        w.gpu_api().map(|api| match api {
            blenderui::GpuApi::D3d11 => "d3d11",
            blenderui::GpuApi::D3d12 => "d3d12",
            blenderui::GpuApi::OpenGl => "opengl",
            blenderui::GpuApi::Vulkan => "vulkan",
        })
    })?
}

/// Bounds of node `node` of window `window`, after rendering it.
pub fn bounds(cx: &mut App, window: u32, node: u32) -> Option<Rect> {
    let h = cx.global::<UiState>().windows.get(&window).cloned()?;
    // its key: an `id` attribute's value, else "n<node>" (as `build` gives it)
    let key = h.update(cx, |v, _, _| {
        let n = v.nodes.get(&node)?;
        Some(n.attrs.iter().find(|(k, _)| k == "id").map_or_else(|| n.key.clone(), |(_, v)| v.clone()))
    })??;
    cx.layout(h.id);
    cx.element_bounds(h.id, &key).map(|b| Rect {
        x: b.origin.x as f64,
        y: b.origin.y as f64,
        width: b.size.width as f64,
        height: b.size.height as f64,
    })
}

/// Click at (x, y) in window `window` (tests; logical pixels).
pub fn simulate_click(cx: &mut App, window: u32, x: f64, y: f64) {
    if let Some(h) = cx.global::<UiState>().windows.get(&window).cloned() {
        cx.simulate_click(h.id, x as f32, y as f32);
    }
}

/// The pointer at (x, y) in window `window` (tests; logical pixels): 0 moves it, 1 presses the left button, 2 lets go.
pub fn simulate_pointer(cx: &mut App, window: u32, kind: u32, x: f64, y: f64) {
    if let Some(h) = cx.global::<UiState>().windows.get(&window).cloned() {
        let (x, y) = (x as f32, y as f32);
        match kind {
            0 => cx.simulate_mouse_move(h.id, x, y),
            1 => cx.simulate_press(h.id, x, y),
            _ => cx.simulate_release(h.id, x, y),
        }
    }
}

/// A touch screen contact at (x, y) in window `window` (tests; logical pixels): `id` tells the
/// fingers apart, `phase` 0 down, 1 move, 2 up, 3 cancel.
pub fn simulate_touch(cx: &mut App, window: u32, id: i32, phase: u32, x: f64, y: f64) {
    if let Some(h) = cx.global::<UiState>().windows.get(&window).cloned() {
        let phase = match phase {
            0 => TouchPhase::Down,
            1 => TouchPhase::Move,
            2 => TouchPhase::Up,
            _ => TouchPhase::Cancel,
        };
        cx.simulate_touch(h.id, id, phase, x as f32, y as f32);
    }
}

/// A trackpad gesture at (x, y) in window `window` (tests; logical pixels): `kind` 0 pinches by
/// `amount` (the scale change), 1 turns by `amount` degrees.
pub fn simulate_gesture(cx: &mut App, window: u32, kind: u32, x: f64, y: f64, amount: f64) {
    if let Some(h) = cx.global::<UiState>().windows.get(&window).cloned() {
        let (x, y, amount) = (x as f32, y as f32, amount as f32);
        match kind {
            0 => cx.simulate_magnify(h.id, x, y, amount),
            _ => cx.simulate_rotate(h.id, x, y, amount),
        }
    }
}

// ==========================================================================
// Measuring (benchmarks): the same counters as bench/common/measure.rs.

#[cfg(windows)]
#[link(name = "kernel32")]
unsafe extern "system" {
    fn GetCurrentProcess() -> isize;
    fn QueryProcessCycleTime(p: isize, cycles: *mut u64) -> i32;
}

/// CPU cycles used by every thread of this process (Windows; otherwise None).
pub fn process_cpu_cycles() -> Option<f64> {
    #[cfg(windows)]
    {
        let mut c = 0u64;
        // SAFETY: the current-process pseudo handle and a valid out pointer.
        unsafe { QueryProcessCycleTime(GetCurrentProcess(), &mut c) };
        Some(c as f64)
    }
    #[cfg(not(windows))]
    {
        None
    }
}

/// The time-stamp counter (x86-64; otherwise None).
pub fn timestamp_counter() -> Option<f64> {
    #[cfg(target_arch = "x86_64")]
    {
        // SAFETY: rdtsc has no preconditions on x86-64.
        Some(unsafe { core::arch::x86_64::_rdtsc() } as f64)
    }
    #[cfg(not(target_arch = "x86_64"))]
    {
        None
    }
}
