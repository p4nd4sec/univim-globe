#pragma once
#include <stdbool.h>
#include "../vn_engine.h"

// The subset of ~/.config/univim/vn_config the input method uses. Hotkeys,
// blacklists and vim settings belong to the daemon and are ignored here --
// with an IMK input method, switching on/off is the system's own input
// source switcher (Ctrl+Space / the menu bar / Globe key).
struct ime_config {
  vn_method method;
  bool modern_style;
};

struct ime_config ime_config_defaults(void);

// Applies `key=value` lines from `text` on top of `base`. Unknown keys and
// invalid values are skipped, keeping base's value.
struct ime_config ime_config_parse(struct ime_config base, const char* text);

// Reads and parses `path`; returns defaults when the file doesn't exist.
struct ime_config ime_config_load(const char* path);
