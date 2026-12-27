#include "ime_session.h"
#include "../vn_engine.h"
#include <string.h>

void ime_session_init(struct ime_session* s) {
  s->composing[0] = '\0';
  s->composing_len = 0;
  vn_engine_reset();
}

bool ime_session_accepts(unsigned int ch) {
  return ch >= 0x20 && ch < 0x7F;
}

static struct ime_output output_empty(bool handled) {
  struct ime_output out = { .handled = handled, .commit_len = 0 };
  out.commit[0] = '\0';
  return out;
}

// Removes `chars` complete UTF-8 codepoints from the end of the preedit.
// vn_engine already converts libunikey's byte counts to character counts,
// so this mirrors one synthetic backspace keystroke per unit in the daemon.
static void composing_drop_chars(struct ime_session* s, int chars) {
  while (chars > 0 && s->composing_len > 0) {
    s->composing_len--;
    if (((unsigned char) s->composing[s->composing_len] & 0xC0) != 0x80) chars--;
  }
  s->composing[s->composing_len] = '\0';
}

static void composing_append(struct ime_session* s, const unsigned char* text, int len) {
  int room = IME_SESSION_CAP - 1 - s->composing_len;
  if (len > room) len = room;
  if (len <= 0) return;
  memcpy(s->composing + s->composing_len, text, len);
  s->composing_len += len;
  s->composing[s->composing_len] = '\0';
}

static void composing_apply(struct ime_session* s, struct vn_engine_result r) {
  composing_drop_chars(s, r.backspace_count);
  composing_append(s, r.insert_text, r.insert_len);
}

// Moves the whole preedit into out.commit and empties it.
static struct ime_output take_composing(struct ime_session* s) {
  struct ime_output out = output_empty(true);
  memcpy(out.commit, s->composing, s->composing_len + 1);
  out.commit_len = s->composing_len;
  s->composing[0] = '\0';
  s->composing_len = 0;
  return out;
}

struct ime_output ime_session_key(struct ime_session* s, unsigned int ch,
                                  bool shift, bool capslock) {
  struct vn_engine_result r = vn_engine_process_key(ch, shift, capslock);
  if (r.backspace_count == 0 && r.insert_len == 0) {
    // No correction: in the daemon the raw keystroke reaches the app as-is.
    // Here the preedit stands in for the app, so append it ourselves.
    unsigned char raw = (unsigned char) ch;
    composing_append(s, &raw, 1);
  } else {
    composing_apply(s, r);
  }

  if (vn_engine_at_word_beginning()) return take_composing(s);
  return output_empty(true);
}

struct ime_output ime_session_backspace(struct ime_session* s) {
  if (s->composing_len == 0) {
    // Committed text belongs to the app now; let it delete natively. The
    // engine can't follow edits it never sees, so start the next word fresh.
    vn_engine_reset();
    return output_empty(false);
  }

  struct vn_engine_result r = vn_engine_process_backspace();
  if (r.backspace_count == 0 && r.insert_len == 0) composing_drop_chars(s, 1);
  else composing_apply(s, r);

  if (s->composing_len == 0) vn_engine_reset();
  return output_empty(true);
}

struct ime_output ime_session_flush(struct ime_session* s) {
  vn_engine_reset();
  return take_composing(s);
}
