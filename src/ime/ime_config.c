#include "ime_config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct ime_config ime_config_defaults(void) {
  struct ime_config cfg = { .method = VN_METHOD_SIMPLETELEX, .modern_style = true };
  return cfg;
}

static bool parse_method(const char* value, vn_method* out) {
  if (strcmp(value, "vni") == 0) *out = VN_METHOD_VNI;
  else if (strcmp(value, "telex") == 0) *out = VN_METHOD_TELEX;
  else if (strcmp(value, "simpletelex") == 0) *out = VN_METHOD_SIMPLETELEX;
  else return false;
  return true;
}

static bool parse_bool(const char* value, bool* out) {
  if (strcmp(value, "1") == 0 || strcmp(value, "on") == 0) *out = true;
  else if (strcmp(value, "0") == 0 || strcmp(value, "off") == 0) *out = false;
  else return false;
  return true;
}

static struct ime_config apply_line(struct ime_config cfg, char* line) {
  size_t len = strlen(line);
  while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n')) line[--len] = '\0';
  if (len == 0 || line[0] == '#') return cfg;

  char* eq = strchr(line, '=');
  if (!eq) return cfg;
  *eq = '\0';
  const char* key = line;
  const char* value = eq + 1;

  struct ime_config next = cfg;
  if (strcmp(key, "method") == 0) {
    if (!parse_method(value, &next.method)) return cfg;
  } else if (strcmp(key, "modern_style") == 0) {
    if (!parse_bool(value, &next.modern_style)) return cfg;
  }
  return next;
}

struct ime_config ime_config_parse(struct ime_config base, const char* text) {
  struct ime_config cfg = base;
  const char* p = text;
  while (*p) {
    const char* nl = strchr(p, '\n');
    size_t n = nl ? (size_t) (nl - p) : strlen(p);
    char line[256];
    if (n < sizeof(line)) {
      memcpy(line, p, n);
      line[n] = '\0';
      cfg = apply_line(cfg, line);
    }
    p += n;
    if (*p == '\n') p++;
  }
  return cfg;
}

struct ime_config ime_config_load(const char* path) {
  struct ime_config cfg = ime_config_defaults();
  FILE* file = fopen(path, "r");
  if (!file) return cfg;

  char line[256];
  while (fgets(line, sizeof(line), file)) cfg = apply_line(cfg, line);
  fclose(file);
  return cfg;
}
