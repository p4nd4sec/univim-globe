#include "ime_app_list.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char* IME_COMPOSE_DEFAULTS[] = {
  "com.apple.Spotlight",
  "com.apple.campo", // Spotlight's bundle id on macOS 27
  "com.raycast.macos",
  "com.runningwithcrayons.Alfred",
  "com.apple.Safari",
  "com.google.Chrome",
  "org.mozilla.firefox",
  "com.microsoft.edgemac",
  "company.thebrowser.Browser", // Arc
  "com.brave.Browser",
};
const int IME_COMPOSE_DEFAULTS_COUNT =
    (int)(sizeof(IME_COMPOSE_DEFAULTS) / sizeof(IME_COMPOSE_DEFAULTS[0]));

static char* dup_string(const char* s) {
  size_t n = strlen(s) + 1;
  char* out = malloc(n);
  if (out) memcpy(out, s, n);
  return out;
}

struct ime_app_list ime_app_list_load(const char* path,
                                      const char** defaults, int defaults_count) {
  struct ime_app_list l = { .items = NULL, .count = 0 };

  FILE* file = path ? fopen(path, "r") : NULL;
  if (!file) {
    l.items = malloc((size_t) defaults_count * sizeof(char*));
    if (!l.items) return l;
    for (int i = 0; i < defaults_count; i++)
      l.items[l.count++] = dup_string(defaults[i]);
    return l;
  }

  int cap = 8;
  l.items = malloc(cap * sizeof(char*));
  char line[256];
  while (l.items && fgets(line, sizeof(line), file)) {
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
    if (len == 0 || line[0] == '#') continue;
    if (l.count == cap) {
      cap *= 2;
      char** grown = realloc(l.items, cap * sizeof(char*));
      if (!grown) break;
      l.items = grown;
    }
    l.items[l.count++] = dup_string(line);
  }
  fclose(file);
  return l;
}

bool ime_app_list_contains(const struct ime_app_list* l, const char* bundle_id) {
  if (!bundle_id) return false;
  for (int i = 0; i < l->count; i++)
    if (l->items[i] && strcmp(l->items[i], bundle_id) == 0) return true;
  return false;
}
