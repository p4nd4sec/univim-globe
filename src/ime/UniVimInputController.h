#pragma once
#import <InputMethodKit/InputMethodKit.h>

// IMKInputController for the "UniVim" input source. One instance exists per
// client text field; they share the process-global vn_engine, which is safe
// because only the focused client receives keys and every focus change
// commits the preedit first (deactivateServer / commitComposition).
@interface UniVimInputController : IMKInputController
@end

// Loads ~/.config/univim/vn_config (+ vn_macros) into vn_engine. Called once
// at startup and again on every activation, so config edits apply the next
// time a text field gains focus -- no restart needed.
void univim_ime_reload_config(void);
