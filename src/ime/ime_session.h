#pragma once
#include <stdbool.h>

// Platform-neutral composition state for the InputMethodKit front end.
//
// The daemon (event_tap.c) applies vn_engine results by posting synthetic
// backspaces into the app. An IMK input method can't do that -- instead it
// keeps the word being typed as *marked text* (the underlined preedit the
// client app renders) and only hands finished text to the app via
// insertText. This module owns that preedit buffer: it applies each
// vn_engine result to it, and decides when the word is finished.
//
// All text is UTF-8. ime_session wraps the process-global libunikey state,
// so only one session may be active at a time.

#define IME_SESSION_CAP 512

struct ime_session {
  char composing[IME_SESSION_CAP];
  int composing_len; // bytes
};

struct ime_output {
  bool handled;                 // false = caller lets the key reach the app
  char commit[IME_SESSION_CAP]; // finished text to insert (may be empty)
  int commit_len;               // bytes
};

void ime_session_init(struct ime_session* s);

// True for keys vn_engine should compose: printable ASCII only. Everything
// else (arrows, Return, Tab, non-ASCII from Option layouts) ends the word.
bool ime_session_accepts(unsigned int ch);

// Feeds one printable key. Always handled; commit is non-empty when the key
// finished the word (space, punctuation, a macro expansion, ...).
struct ime_output ime_session_key(struct ime_session* s, unsigned int ch,
                                  bool shift, bool capslock);

// Backspace inside the preedit is handled here; with nothing composing it is
// not handled, so the app deletes already-committed text itself.
struct ime_output ime_session_backspace(struct ime_session* s);

// Commits whatever is composing and resets the engine -- for keys that end
// the word without being composed (Return, arrows, Cmd+...), focus changes
// and mouse clicks.
struct ime_output ime_session_flush(struct ime_session* s);
