#pragma once
#include <stdbool.h>
#include <stddef.h>

// The daemon's single-instance lock file, shared with the IMK front end
// (src/ime/) which probes it to learn whether the daemon is running.
//
// It lives under ~/.config/univim, NOT /tmp: macOS's periodic cleanup
// unlinks /tmp entries untouched for 3 days, and a daemon that has been up
// longer than that keeps its fcntl lock on the orphaned inode while the
// path vanishes -- so the IMK probe stopped seeing it and took over
// composing in every app (observed: Delete needing two presses in Telegram).

// Writes the lock path into buf. False when $HOME is unset or buf is too small.
bool daemon_lock_path(const char* home, char* buf, size_t n);

// Creates the lock file's directory (and its parent) if missing.
// True when the directory exists afterwards.
bool daemon_lock_prepare_dir(const char* home);

// True when another process currently holds the write lock at `path`.
// A missing file means no daemon.
bool daemon_lock_is_held(const char* path);
