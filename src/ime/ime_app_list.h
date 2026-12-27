#pragma once
#include <stdbool.h>

// A list of app bundle ids loaded from a config file, with built-in
// defaults when the file doesn't exist. A present file REPLACES the
// defaults entirely (one bundle id per line, '#' comments).
struct ime_app_list {
  char** items;
  int count;
};

struct ime_app_list ime_app_list_load(const char* path,
                                      const char** defaults, int defaults_count);
bool ime_app_list_contains(const struct ime_app_list* l, const char* bundle_id);

// Default contents of ~/.config/univim/vn_ime_compose: the clients the IMK
// controller composes for itself (silent insertText:replacementRange -- no
// underline) instead of handing the keys to the daemon. Two groups the
// daemon fundamentally cannot type into:
//  - launcher overlays: their panels never become the frontmost application,
//    so the daemon's pid-targeted corrections go to whatever app is
//    "frontmost" underneath (observed: Spotlight "sirri" -> corrections
//    landed in the app behind it);
//  - browsers: address-bar autocomplete races the daemon's synthetic
//    backspaces and swallows them (observed: "as" -> "a\xc3\xa1").
// Everywhere else the daemon path wins -- the UX Unikey/OpenKey users expect.
extern const char* IME_COMPOSE_DEFAULTS[];
extern const int IME_COMPOSE_DEFAULTS_COUNT;
