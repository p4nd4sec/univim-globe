#pragma once
#include <stdbool.h>

// TISInputSourceID of UniVim's own InputMethodKit front end (src/ime/). The
// selected source is one of its modes ("<id>.VI"), so match both forms.
#define UNIVIM_INPUT_SOURCE_ID "org.univim.inputmethod.UniVim"

// Distributed notifications the IMK controller posts on focus changes, so
// the daemon knows whether the controller is composing (marked text) for the
// focused client or passing keys through (terminal apps; see
// src/ime/ime_terminals.h). The daemon composes only during passthrough.
#define UNIVIM_IMK_COMPOSE_NOTIFICATION "org.univim.imk.compose"
#define UNIVIM_IMK_PASSTHROUGH_NOTIFICATION "org.univim.imk.passthrough"

enum input_source_kind {
  INPUT_SOURCE_LAYOUT, // plain keyboard layout (US, AZERTY, ...) -- UniVim active
  INPUT_SOURCE_UNIVIM, // UniVim's own input source -- UniVim active, VI on
  INPUT_SOURCE_IME,    // any other composing IME -- UniVim steps aside
};

// Pure classification from kTISPropertyInputSourceType / kTISPropertyInputSourceID.
// Anything not positively identified as a layout or as UniVim is treated as
// a composing IME (suppress-on-doubt).
enum input_source_kind input_source_classify(const char* type, const char* id);

// Classifies TISCopyCurrentKeyboardInputSource(). With no source info at all
// it reports a layout (stay active -- preserve pre-feature behavior).
// Intended for input-source-change notifications and startup, NOT per keystroke.
enum input_source_kind input_source_current(void);

// The Vietnamese on/off state to use after an input-source change: selecting
// UniVim's source turns it on, leaving that source turns it off, and any
// other switch keeps whatever the toggle hotkey last set.
bool input_source_follow(bool enabled, bool was_univim, bool is_univim);
