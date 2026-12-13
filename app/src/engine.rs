//! The GrandOrgue engine, through its C interface (src/bridge/go_engine.h).
//!
//! The engine runs on a thread of its own. Requests are JSON: `call` waits for the answer,
//! `post` doesn't. What changes on the engine side arrives as events (`take_events`), announced
//! by the wake callback. Meters, MIDI activity and panel images have calls of their own that
//! don't wait for the engine thread.

use std::ffi::{c_char, c_int, c_void, CStr, CString};
use std::sync::Arc;

use serde_json::{json, Value};

#[repr(C)]
struct GOEngine {
    _private: [u8; 0],
}

type WakeFn = extern "C" fn(*mut c_void);

unsafe extern "C" {
    fn go_engine_create(options: *const c_char, wake: WakeFn, user: *mut c_void) -> *mut GOEngine;
    fn go_engine_destroy(engine: *mut GOEngine);
    fn go_call(engine: *mut GOEngine, request: *const c_char) -> *mut c_char;
    fn go_post(engine: *mut GOEngine, request: *const c_char);
    fn go_take_events(engine: *mut GOEngine) -> *mut c_char;
    fn go_answer(engine: *mut GOEngine, question: u32, answer: c_int);
    fn go_cancel(engine: *mut GOEngine);
    fn go_meters(
        engine: *mut GOEngine,
        out: *mut f32,
        capacity: usize,
        generation: *mut u32,
    ) -> usize;
    fn go_image(engine: *mut GOEngine, id: u32, w: *mut u32, h: *mut u32) -> *mut u8;
    fn go_midi_activity(engine: *mut GOEngine) -> u32;
    fn go_free(ptr: *mut c_void);
}

/// What the engine calls when events are waiting.
type Wake = Box<dyn Fn() + Send + Sync>;

extern "C" fn on_wake(user: *mut c_void) {
    // SAFETY: `user` is the `Wake` boxed in `Engine::start`, alive until the engine is destroyed.
    let wake = unsafe { &*(user as *const Wake) };
    wake();
}

struct Inner {
    ptr: *mut GOEngine,
    _wake: Box<Wake>,
}

// SAFETY: every function of the C interface may be called from any thread.
unsafe impl Send for Inner {}
unsafe impl Sync for Inner {}

impl Drop for Inner {
    fn drop(&mut self) {
        // SAFETY: `ptr` came from go_engine_create and is destroyed once, here.
        unsafe { go_engine_destroy(self.ptr) }
    }
}

/// A running engine. Cheap to clone; the engine stops when the last clone goes.
#[derive(Clone)]
pub struct Engine(Arc<Inner>);

fn take_string(ptr: *mut c_char) -> String {
    if ptr.is_null() {
        return String::new();
    }
    // SAFETY: the engine returns NUL-terminated strings, freed with go_free.
    let text = unsafe { CStr::from_ptr(ptr) }
        .to_string_lossy()
        .into_owned();
    unsafe { go_free(ptr.cast()) };
    text
}

impl Engine {
    /// Starts the engine: reads the configuration and opens audio and MIDI.
    pub fn start(options: Value, wake: impl Fn() + Send + Sync + 'static) -> Option<Engine> {
        let options = CString::new(options.to_string()).ok()?;
        let wake: Box<Wake> = Box::new(Box::new(wake));
        let user = (&*wake as *const Wake).cast_mut().cast::<c_void>();
        // SAFETY: `user` stays valid as long as the engine: it is owned by `Inner` beside it.
        let ptr = unsafe { go_engine_create(options.as_ptr(), on_wake, user) };
        (!ptr.is_null()).then(|| Engine(Arc::new(Inner { ptr, _wake: wake })))
    }

    fn ptr(&self) -> *mut GOEngine {
        self.0.ptr
    }

    /// Runs a request on the engine thread and returns its answer. While the engine loads an
    /// organ, it answers `{"busy": true}` at once unless the request has `"wait": true`.
    pub fn call(&self, request: Value) -> Value {
        let Ok(text) = CString::new(request.to_string()) else {
            return json!({"error": "bad request"});
        };
        // SAFETY: a valid engine and a NUL-terminated request.
        let answer = take_string(unsafe { go_call(self.ptr(), text.as_ptr()) });
        serde_json::from_str(&answer).unwrap_or_else(|e| json!({"error": e.to_string()}))
    }

    /// Queues a request without waiting for it.
    pub fn post(&self, request: Value) {
        if let Ok(text) = CString::new(request.to_string()) {
            // SAFETY: as in `call`.
            unsafe { go_post(self.ptr(), text.as_ptr()) }
        }
    }

    /// The events since the last call.
    pub fn take_events(&self) -> Vec<Value> {
        // SAFETY: a valid engine.
        let text = take_string(unsafe { go_take_events(self.ptr()) });
        match serde_json::from_str(&text) {
            Ok(Value::Array(events)) => events,
            _ => Vec::new(),
        }
    }

    /// Answers a question the engine asked.
    pub fn answer(&self, question: u32, yes: bool) {
        // SAFETY: a valid engine.
        unsafe { go_answer(self.ptr(), question, yes as c_int) }
    }

    /// Asks a running organ load or cache update to stop.
    pub fn cancel(&self) {
        // SAFETY: a valid engine.
        unsafe { go_cancel(self.ptr()) }
    }

    /// The polyphony in use (0..1), then each output channel's peak since the last read, and a
    /// number that changes when the meters restart.
    pub fn meters(&self, out: &mut Vec<f32>) -> u32 {
        let mut generation = 0;
        out.resize(64, 0.0);
        // SAFETY: `out` has room for its length.
        let n = unsafe { go_meters(self.ptr(), out.as_mut_ptr(), out.len(), &mut generation) };
        out.truncate(n);
        generation
    }

    /// How many MIDI events have arrived so far.
    pub fn midi_activity(&self) -> u32 {
        // SAFETY: a valid engine.
        unsafe { go_midi_activity(self.ptr()) }
    }

    /// A panel image's pixels: straight-alpha RGBA8, its width and its height.
    pub fn image(&self, id: u32) -> Option<(u32, u32, Vec<u8>)> {
        let (mut w, mut h) = (0u32, 0u32);
        // SAFETY: a valid engine; the buffer holds w * h * 4 bytes and is freed with go_free.
        let ptr = unsafe { go_image(self.ptr(), id, &mut w, &mut h) };
        if ptr.is_null() {
            return None;
        }
        let len = w as usize * h as usize * 4;
        let pixels = unsafe { std::slice::from_raw_parts(ptr, len) }.to_vec();
        unsafe { go_free(ptr.cast()) };
        Some((w, h, pixels))
    }
}
