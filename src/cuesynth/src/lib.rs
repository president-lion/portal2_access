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
    queue: Mutex<Vec<Played>>,
    events: Vec<Event>,
}

fn load(text: &str, sample_rate: f64) -> Result<Synth, String> {
    let saved = calmsynth_patchfile::from_text(text)?;
    let document = calmsynth_patchfile::load(&saved)?;
    let mut engine = Engine::new();
    let mut planner = Planner::with_tasks(EngineConfig::at(sample_rate), 1);
    drop(engine.install(planner.plan(&document)));
    Ok(Synth { engine, planner, document, queue: Mutex::new(Vec::new()), events: Vec::new() })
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
        q.push(p);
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
        for p in q.drain(..) {
            s.events.push(Event { at: 0, played: p });
        }
    }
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
