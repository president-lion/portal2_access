//! CalmSynth's engine behind a small C interface (x86, cdecl), for the mod's live sound cues.
//!
//! One handle is one patch playing. Control calls (notes, macros, rests) may come from any thread;
//! they are queued and take effect at the start of the next `cs_process`, which the mixer's thread
//! calls. Nothing here unwinds into C: a panic aborts (release profile), and every entry point checks
//! its pointers.

use calmsynth_engine::{Document, Engine, EngineConfig, Event, Planner, Played};
use std::ffi::{CStr, c_char};
use std::sync::Mutex;

pub struct Synth {
    engine: Engine,
    planner: Planner,
    document: Document,
    /// What was played, each with the frame of the next block it falls on (0 for most calls).
    queue: Mutex<Vec<(usize, Played)>>,
    events: Vec<Event>,
    /// Pitch bend and macros glide to where they were set over the next block, in steps of
    /// [`STEP`] samples, so a value moved once a block does not step audibly.
    bend: Glide,
    macros: Vec<(usize, Glide)>,
    rate: f64,
}

const STEP: usize = 16;
const GLIDE_SECONDS: f64 = 0.03;

#[derive(Clone, Copy)]
struct Glide {
    now: f32,
    target: f32,
}

impl Glide {
    fn new(v: f32) -> Self {
        Glide { now: v, target: v }
    }
}

fn load(text: &str, sample_rate: f64) -> Result<Synth, String> {
    let saved = calmsynth_patchfile::from_text(text)?;
    let document = calmsynth_patchfile::load(&saved)?;
    let mut engine = Engine::new();
    let mut planner = Planner::with_tasks(EngineConfig::at(sample_rate), 1);
    drop(engine.install(planner.plan(&document)));
    Ok(Synth {
        engine,
        planner,
        document,
        queue: Mutex::new(Vec::new()),
        events: Vec::new(),
        bend: Glide::new(0.0),
        macros: Vec::new(),
        rate: sample_rate,
    })
}

/// Opens a patch from its file text (UTF-8, a .calmsynth file). Returns null on failure; when
/// `error` is given (and `error_len` > 0) the reason is written there, NUL-terminated.
#[unsafe(no_mangle)]
pub extern "C" fn cs_open(patch_text: *const c_char, sample_rate: f64, error: *mut c_char, error_len: usize) -> *mut Synth {
    if patch_text.is_null() {
        return std::ptr::null_mut();
    }
    let text = unsafe { CStr::from_ptr(patch_text) }.to_string_lossy();
    match load(&text, sample_rate) {
        Ok(s) => Box::into_raw(Box::new(s)),
        Err(e) => {
            if !error.is_null() && error_len > 0 {
                let bytes = e.as_bytes();
                let n = bytes.len().min(error_len - 1);
                unsafe {
                    std::ptr::copy_nonoverlapping(bytes.as_ptr(), error as *mut u8, n);
                    *error.add(n) = 0;
                }
            }
            std::ptr::null_mut()
        }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn cs_close(s: *mut Synth) {
    if !s.is_null() {
        drop(unsafe { Box::from_raw(s) });
    }
}

fn push(s: *mut Synth, p: Played) {
    if s.is_null() {
        return;
    }
    let s = unsafe { &*s };
    if let Ok(mut q) = s.queue.lock() {
        q.push((0, p));
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn cs_note_on(s: *mut Synth, key: u8, velocity: f32) {
    push(s, Played::Pressed { key: key.min(127), velocity: velocity.clamp(0.0, 1.0) });
}

#[unsafe(no_mangle)]
pub extern "C" fn cs_note_off(s: *mut Synth, key: u8) {
    push(s, Played::Released { key: key.min(127) });
}

/// A macro (0-based index) to a value from 0 to 1.
#[unsafe(no_mangle)]
pub extern "C" fn cs_macro(s: *mut Synth, index: u32, value: f32) {
    push(s, Played::Macro { index: index as usize, value: value.clamp(0.0, 1.0) });
}

/// The pitch wheel, -1 to 1.
#[unsafe(no_mangle)]
pub extern "C" fn cs_bend(s: *mut Synth, value: f32) {
    push(s, Played::Bend { value: value.clamp(-1.0, 1.0) });
}

/// Renders `frames` samples of each channel, replacing what is in `left` and `right`.
#[unsafe(no_mangle)]
pub extern "C" fn cs_process(s: *mut Synth, left: *mut f32, right: *mut f32, frames: usize) {
    if s.is_null() || left.is_null() || right.is_null() || frames == 0 {
        return;
    }
    let s = unsafe { &mut *s };
    let (l, r) = unsafe { (std::slice::from_raw_parts_mut(left, frames), std::slice::from_raw_parts_mut(right, frames)) };
    s.events.clear();
    if let Ok(mut q) = s.queue.lock() {
        for (at, p) in q.drain(..) {
            match p {
                Played::Bend { value } => s.bend.target = value,
                Played::Macro { index, value } => match s.macros.iter_mut().find(|(i, _)| *i == index) {
                    Some((_, g)) => g.target = value,
                    None => s.macros.push((index, Glide { now: value, target: value })),
                },
                _ => s.events.push(Event { at: at.min(frames - 1), played: p }),
            }
        }
    }
    // Bend and macros follow their targets with a 30 ms one-pole glide, a value every STEP
    // samples: the game moves the view in steps once a frame, and this smooths them out.
    let k = 1.0 - (-(STEP as f64) / (GLIDE_SECONDS * s.rate)).exp() as f32;
    let mut at = 0;
    while at < frames {
        let b = &mut s.bend;
        if b.now != b.target || at == 0 {
            b.now += (b.target - b.now) * k;
            if (b.target - b.now).abs() < 1e-5 {
                b.now = b.target;
            }
            s.events.push(Event { at, played: Played::Bend { value: b.now } });
        }
        for (index, g) in &mut s.macros {
            if g.now != g.target || at == 0 {
                g.now += (g.target - g.now) * k;
                if (g.target - g.now).abs() < 1e-5 {
                    g.now = g.target;
                }
                s.events.push(Event { at, played: Played::Macro { index: *index, value: g.now } });
            }
        }
        at += STEP;
    }
    s.events.sort_by_key(|e| e.at);
    s.engine.process(&s.events, l, r);
    // A module whose state ran away is built anew, as the plugin does.
    let unsound: Vec<_> = s.engine.take_unsound().collect();
    if !unsound.is_empty() {
        for m in unsound {
            s.planner.renew(m);
        }
        drop(s.engine.install(s.planner.plan(&s.document)));
    }
    let _ = s.engine.take_readings();
}

/// Voices still sounding: 0 once everything played has died away.
#[unsafe(no_mangle)]
pub extern "C" fn cs_sounding(s: *mut Synth) -> u32 {
    if s.is_null() {
        return 0;
    }
    unsafe { &*s }.engine.sounding() as u32
}

/// True when nothing is queued and nothing sounds, so a block may be skipped.
#[unsafe(no_mangle)]
pub extern "C" fn cs_idle(s: *mut Synth) -> bool {
    if s.is_null() {
        return true;
    }
    let s = unsafe { &*s };
    let queued = s.queue.lock().map(|q| !q.is_empty()).unwrap_or(false);
    !queued && s.engine.sounding() == 0
}

/// A key pressed (velocity above 0) or released (0) at a frame of the next `cs_process` block, for
/// rhythms that must not wait for the block's start. A frame past the block's end is its last.
#[unsafe(no_mangle)]
pub extern "C" fn cs_note_at(s: *mut Synth, key: u8, velocity: f32, frame: u32) {
    if s.is_null() {
        return;
    }
    let key = key.min(127);
    let p = if velocity > 0.0 { Played::Pressed { key, velocity: velocity.min(1.0) } } else { Played::Released { key } };
    let s = unsafe { &*s };
    if let Ok(mut q) = s.queue.lock() {
        q.push((frame as usize, p));
    }
}
