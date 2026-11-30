//! Panic boundary guard (`catch_unwind`) and C-string conversion helpers.

#![allow(unsafe_code, clippy::not_unsafe_ptr_arg_deref)]

use std::any::Any;
use std::cell::RefCell;
use std::ffi::{c_char, CStr};
use std::panic::{catch_unwind, AssertUnwindSafe};

use crate::engine::SnEngine;
use crate::types::{SnColor, SnCommitResult, SnDirtyResult, SnEraseResult};

thread_local! {
    pub(crate) static LAST_FFI_PANIC: RefCell<String> = const { RefCell::new(String::new()) };
}

pub(crate) trait FfiErrorDefault {
    fn ffi_error_default() -> Self;
}

impl FfiErrorDefault for () {
    fn ffi_error_default() -> Self {}
}
impl FfiErrorDefault for bool {
    fn ffi_error_default() -> Self {
        false
    }
}
impl FfiErrorDefault for usize {
    fn ffi_error_default() -> Self {
        0
    }
}
impl FfiErrorDefault for u32 {
    fn ffi_error_default() -> Self {
        0
    }
}
impl FfiErrorDefault for u64 {
    fn ffi_error_default() -> Self {
        0
    }
}
impl FfiErrorDefault for i32 {
    fn ffi_error_default() -> Self {
        -1
    }
}
impl FfiErrorDefault for f64 {
    fn ffi_error_default() -> Self {
        0.0
    }
}
impl FfiErrorDefault for *mut SnEngine {
    fn ffi_error_default() -> Self {
        std::ptr::null_mut()
    }
}
impl FfiErrorDefault for SnColor {
    fn ffi_error_default() -> Self {
        SnColor::default()
    }
}
impl FfiErrorDefault for SnDirtyResult {
    fn ffi_error_default() -> Self {
        SnDirtyResult::default()
    }
}
impl FfiErrorDefault for SnCommitResult {
    fn ffi_error_default() -> Self {
        SnCommitResult::default()
    }
}
impl FfiErrorDefault for SnEraseResult {
    fn ffi_error_default() -> Self {
        SnEraseResult::default()
    }
}

fn panic_payload_to_string(payload: &(dyn Any + Send)) -> String {
    if let Some(s) = payload.downcast_ref::<&str>() {
        format!("FFI panic: {s}")
    } else if let Some(s) = payload.downcast_ref::<String>() {
        format!("FFI panic: {s}")
    } else {
        "FFI panic: unexpected panic across FFI boundary".to_string()
    }
}

#[inline]
pub(crate) fn ffi_guard<T: FfiErrorDefault, F: FnOnce() -> T>(f: F) -> T {
    LAST_FFI_PANIC.with(|slot| slot.borrow_mut().clear());
    match catch_unwind(AssertUnwindSafe(f)) {
        Ok(val) => val,
        Err(payload) => {
            let msg = panic_payload_to_string(&*payload);
            LAST_FFI_PANIC.with(|slot| *slot.borrow_mut() = msg);
            T::ffi_error_default()
        }
    }
}

pub(crate) fn cstr_to_str<'a>(ptr: *const c_char) -> Option<&'a str> {
    if ptr.is_null() {
        return None;
    }
    // SAFETY: Caller passes a valid NUL-terminated UTF-8 C string.
    unsafe { CStr::from_ptr(ptr) }.to_str().ok()
}
