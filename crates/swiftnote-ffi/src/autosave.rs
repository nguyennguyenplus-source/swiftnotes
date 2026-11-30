//! Background non-blocking `.swnote` Auto-Save worker thread (100% safe Rust).

use std::path::PathBuf;
use std::sync::{Arc, Condvar, Mutex};
use std::thread::JoinHandle;

use swiftnote_core::{save_swnote_maybe_encrypted_atomic, Document, VaultKeySession};

struct AutoSaveJob {
    doc: Document,
    path: PathBuf,
    rev: u64,
    is_draft: bool,
    crypto: Option<Arc<VaultKeySession>>,
}

struct AutoSaveShared {
    pending: Option<AutoSaveJob>,
    saving: bool,
    last_saved_rev: u64,
    last_saved_was_draft: bool,
    last_failed: bool,
    last_error: String,
    shutdown: bool,
}

pub(crate) struct AutoSaveWorker {
    shared: Arc<(Mutex<AutoSaveShared>, Condvar, Condvar)>,
    handle: Option<JoinHandle<()>>,
}

impl AutoSaveWorker {
    pub(crate) fn new() -> Self {
        let shared = Arc::new((
            Mutex::new(AutoSaveShared {
                pending: None,
                saving: false,
                last_saved_rev: 0,
                last_saved_was_draft: false,
                last_failed: false,
                last_error: String::new(),
                shutdown: false,
            }),
            Condvar::new(),
            Condvar::new(),
        ));
        let worker_shared = Arc::clone(&shared);
        let handle = std::thread::Builder::new()
            .name("swiftnote-autosave".to_string())
            .spawn(move || {
                let (lock, work_cv, done_cv) = &*worker_shared;
                loop {
                    let job = {
                        let Ok(mut guard) = lock.lock() else {
                            return;
                        };
                        while guard.pending.is_none() && !guard.shutdown {
                            let Ok(g) = work_cv.wait(guard) else {
                                return;
                            };
                            guard = g;
                        }
                        if let Some(j) = guard.pending.take() {
                            guard.saving = true;
                            j
                        } else if guard.shutdown {
                            return;
                        } else {
                            continue;
                        }
                    };

                    let save_res = save_swnote_maybe_encrypted_atomic(
                        &job.doc,
                        &job.path,
                        None,
                        job.crypto.as_deref(),
                    );

                    if let Ok(mut guard) = lock.lock() {
                        guard.saving = false;
                        match save_res {
                            Ok(()) => {
                                guard.last_saved_rev = job.rev;
                                guard.last_saved_was_draft = job.is_draft;
                                guard.last_failed = false;
                                guard.last_error.clear();
                            }
                            Err(e) => {
                                guard.last_failed = true;
                                guard.last_error = e.to_string();
                            }
                        }
                        done_cv.notify_all();
                    }
                }
            })
            .ok();
        Self { shared, handle }
    }

    pub(crate) fn enqueue(
        &self,
        doc: Document,
        path: PathBuf,
        rev: u64,
        is_draft: bool,
        crypto: Option<Arc<VaultKeySession>>,
    ) {
        let (lock, work_cv, _) = &*self.shared;
        if let Ok(mut guard) = lock.lock() {
            guard.pending = Some(AutoSaveJob {
                doc,
                path,
                rev,
                is_draft,
                crypto,
            });
            work_cv.notify_one();
        }
    }

    pub(crate) fn flush(&self) {
        let (lock, _, done_cv) = &*self.shared;
        if let Ok(mut guard) = lock.lock() {
            while guard.saving || guard.pending.is_some() {
                let Ok(g) = done_cv.wait(guard) else {
                    break;
                };
                guard = g;
            }
        }
    }

    pub(crate) fn status(&self) -> (bool, u64, bool, bool) {
        let (lock, _, _) = &*self.shared;
        if let Ok(guard) = lock.lock() {
            (
                guard.saving || guard.pending.is_some(),
                guard.last_saved_rev,
                guard.last_saved_was_draft,
                guard.last_failed,
            )
        } else {
            (false, 0, false, false)
        }
    }

    pub(crate) fn last_error(&self) -> String {
        let (lock, _, _) = &*self.shared;
        lock.lock()
            .map(|guard| guard.last_error.clone())
            .unwrap_or_default()
    }
}

impl Drop for AutoSaveWorker {
    fn drop(&mut self) {
        let (lock, work_cv, _) = &*self.shared;
        if let Ok(mut guard) = lock.lock() {
            guard.shutdown = true;
            work_cv.notify_all();
        }
        if let Some(h) = self.handle.take() {
            let _ = h.join();
        }
    }
}
