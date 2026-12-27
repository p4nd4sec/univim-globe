#include "ime_session.h"
#include "ime_config.h"
#include "ime_app_list.h"
#include "../vn_engine.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct ime_output type(struct ime_session* s, const char* keys) {
  struct ime_output out = { .handled = false, .commit_len = 0 };
  for (const char* p = keys; *p; p++) {
    bool shift = *p >= 'A' && *p <= 'Z';
    out = ime_session_key(s, (unsigned char) *p, shift, false);
    assert(out.handled);
  }
  return out;
}

static void assert_composing(const struct ime_session* s, const char* expected) {
  if (strcmp(s->composing, expected) != 0) {
    fprintf(stderr, "composing: got '%s', want '%s'\n", s->composing, expected);
    abort();
  }
  assert(s->composing_len == (int) strlen(expected));
}

static void assert_commit(const struct ime_output* out, const char* expected) {
  if (strcmp(out->commit, expected) != 0) {
    fprintf(stderr, "commit: got '%s', want '%s'\n", out->commit, expected);
    abort();
  }
  assert(out->commit_len == (int) strlen(expected));
}

static void test_accepts(void) {
  assert(ime_session_accepts('a'));
  assert(ime_session_accepts(' '));
  assert(ime_session_accepts('~'));
  assert(!ime_session_accepts('\r'));
  assert(!ime_session_accepts('\t'));
  assert(!ime_session_accepts(0x7F));
  assert(!ime_session_accepts(0xE9)); // é from an Option layout
}

static void test_composes_word_in_preedit(void) {
  struct ime_session s;
  ime_session_init(&s);
  struct ime_output out = type(&s, "vieejt");
  assert_commit(&out, "");
  assert_composing(&s, "vi\xe1\xbb\x87t"); // "việt"
}

static void test_word_break_commits(void) {
  struct ime_session s;
  ime_session_init(&s);
  type(&s, "chaof");
  struct ime_output out = type(&s, " ");
  assert_commit(&out, "ch\xc3\xa0o "); // "chào "
  assert_composing(&s, "");
}

static void test_uppercase(void) {
  struct ime_session s;
  ime_session_init(&s);
  type(&s, "Ddaay");
  assert_composing(&s, "\xc4\x90\xc3\xa2y"); // "Đây"
}

static void test_backspace_in_preedit(void) {
  struct ime_session s;
  ime_session_init(&s);
  type(&s, "ab");
  struct ime_output out = ime_session_backspace(&s);
  assert(out.handled);
  assert_commit(&out, "");
  assert_composing(&s, "a");
}

static void test_backspace_removes_whole_multibyte_char(void) {
  struct ime_session s;
  ime_session_init(&s);
  type(&s, "aa"); // "â"
  struct ime_output out = ime_session_backspace(&s);
  assert(out.handled);
  assert_composing(&s, "");
}

static void test_backspace_with_empty_preedit_passes_through(void) {
  struct ime_session s;
  ime_session_init(&s);
  type(&s, "a ");
  struct ime_output out = ime_session_backspace(&s);
  assert(!out.handled);
}

static void test_flush_commits_and_resets(void) {
  struct ime_session s;
  ime_session_init(&s);
  type(&s, "tieesng");
  struct ime_output out = ime_session_flush(&s);
  assert_commit(&out, "ti\xe1\xba\xbfng"); // "tiếng"
  assert_composing(&s, "");

  // The engine is reset too: "s" after a flush must not tone the old word.
  type(&s, "s");
  assert_composing(&s, "s");
}

static void test_flush_with_nothing_composing(void) {
  struct ime_session s;
  ime_session_init(&s);
  struct ime_output out = ime_session_flush(&s);
  assert_commit(&out, "");
}

static void test_config_parse(void) {
  struct ime_config cfg = ime_config_defaults();
  assert(cfg.method == VN_METHOD_SIMPLETELEX);
  assert(cfg.modern_style);

  cfg = ime_config_parse(cfg, "# comment\nmethod=vni\nhotkey=control+shift\nmodern_style=0\n");
  assert(cfg.method == VN_METHOD_VNI);
  assert(!cfg.modern_style);

  // Invalid values keep the previous setting, like the daemon's loader.
  cfg = ime_config_parse(cfg, "method=bogus\nmodern_style=maybe");
  assert(cfg.method == VN_METHOD_VNI);
  assert(!cfg.modern_style);

  cfg = ime_config_parse(cfg, "method=telex\r\nmodern_style=on\r\n");
  assert(cfg.method == VN_METHOD_TELEX);
  assert(cfg.modern_style);
}

static void test_compose_defaults(void) {
  struct ime_app_list l = ime_app_list_load("/nonexistent/vn_ime_compose",
                                            IME_COMPOSE_DEFAULTS, IME_COMPOSE_DEFAULTS_COUNT);
  // Launcher overlays and browsers (autocomplete fields swallow the
  // daemon's synthetic backspaces); everything else stays on the daemon's
  // path. macOS 27 Spotlight reports itself as com.apple.campo.
  assert(ime_app_list_contains(&l, "com.apple.Spotlight"));
  assert(ime_app_list_contains(&l, "com.apple.campo"));
  assert(ime_app_list_contains(&l, "com.apple.Safari"));
  assert(ime_app_list_contains(&l, "com.google.Chrome"));
  assert(!ime_app_list_contains(&l, "com.github.wez.wezterm"));
  assert(!ime_app_list_contains(&l, NULL));
}

static void test_app_list_file_replaces_defaults(void) {
  const char* path = "/tmp/univim_test_app_list";
  FILE* f = fopen(path, "w");
  fprintf(f, "# my overlays\ncom.example.launcher\n\n");
  fclose(f);
  struct ime_app_list l = ime_app_list_load(path, IME_COMPOSE_DEFAULTS,
                                            IME_COMPOSE_DEFAULTS_COUNT);
  assert(l.count == 1);
  assert(ime_app_list_contains(&l, "com.example.launcher"));
  assert(!ime_app_list_contains(&l, "com.apple.Spotlight"));
  remove(path);
}

int main(void) {
  vn_engine_init(VN_METHOD_TELEX);
  vn_engine_set_tone_style(true);

  test_accepts();
  test_composes_word_in_preedit();
  test_word_break_commits();
  test_uppercase();
  test_backspace_in_preedit();
  test_backspace_removes_whole_multibyte_char();
  test_backspace_with_empty_preedit_passes_through();
  test_flush_commits_and_resets();
  test_flush_with_nothing_composing();
  test_config_parse();
  test_compose_defaults();
  test_app_list_file_replaces_defaults();

  printf("ime_session: OK\n");
  return 0;
}
