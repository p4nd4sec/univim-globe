#include "input_source.h"
#include <Carbon/Carbon.h>
#include <string.h>

enum input_source_kind input_source_classify(const char* type, const char* id) {
  size_t n = strlen(UNIVIM_INPUT_SOURCE_ID);
  if (id && strncmp(id, UNIVIM_INPUT_SOURCE_ID, n) == 0 && (id[n] == '\0' || id[n] == '.'))
    return INPUT_SOURCE_UNIVIM;
  if (type && strcmp(type, "TISTypeKeyboardLayout") == 0) return INPUT_SOURCE_LAYOUT;
  return INPUT_SOURCE_IME;
}

static const char* property_cstring(TISInputSourceRef src, CFStringRef key, char* buf, size_t n) {
  CFStringRef value = (CFStringRef) TISGetInputSourceProperty(src, key);
  if (!value || !CFStringGetCString(value, buf, (CFIndex) n, kCFStringEncodingUTF8)) return NULL;
  return buf;
}

enum input_source_kind input_source_current(void) {
  TISInputSourceRef src = TISCopyCurrentKeyboardInputSource();
  if (!src) return INPUT_SOURCE_LAYOUT; // no source info -> don't suppress

  char type_buf[128];
  char id_buf[256];
  const char* type = property_cstring(src, kTISPropertyInputSourceType, type_buf, sizeof type_buf);
  const char* id = property_cstring(src, kTISPropertyInputSourceID, id_buf, sizeof id_buf);
  enum input_source_kind kind = input_source_classify(type, id);
  CFRelease(src);
  return kind;
}

bool input_source_follow(bool enabled, bool was_univim, bool is_univim) {
  if (is_univim && !was_univim) return true;
  if (!is_univim && was_univim) return false;
  return enabled;
}
