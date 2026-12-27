#include "input_source.h"

#include <assert.h>
#include <stdio.h>

static void test_classify(void) {
  assert(input_source_classify("TISTypeKeyboardLayout", "com.apple.keylayout.ABC") == INPUT_SOURCE_LAYOUT);
  assert(input_source_classify("TISTypeKeyboardInputMode", "com.apple.inputmethod.Korean.2SetKorean") == INPUT_SOURCE_IME);
  assert(input_source_classify("TISTypeKeyboardInputMethodWithoutModes", UNIVIM_INPUT_SOURCE_ID) == INPUT_SOURCE_UNIVIM);
  assert(input_source_classify("TISTypeKeyboardInputMode", UNIVIM_INPUT_SOURCE_ID ".VI") == INPUT_SOURCE_UNIVIM);
  assert(input_source_classify("TISTypeKeyboardInputMode", UNIVIM_INPUT_SOURCE_ID "Fake") == INPUT_SOURCE_IME);
  // Another IME's unknown type still suppresses (suppress-on-doubt).
  assert(input_source_classify("TISTypeKeyboardInputMethodWithoutModes", "com.example.inputmethod.Other") == INPUT_SOURCE_IME);
  assert(input_source_classify(NULL, NULL) == INPUT_SOURCE_IME);
}

static void test_follow(void) {
  // Selecting UniVim turns Vietnamese on.
  assert(input_source_follow(false, false, true) == true);
  assert(input_source_follow(true, false, true) == true);
  // Leaving UniVim turns it off.
  assert(input_source_follow(true, true, false) == false);
  // Switches between other sources leave the hotkey-controlled state alone.
  assert(input_source_follow(true, false, false) == true);
  assert(input_source_follow(false, false, false) == false);
  // Staying on UniVim (e.g. startup re-check) keeps a manual hotkey toggle.
  assert(input_source_follow(false, true, true) == false);
}

int main(void) {
  test_classify();
  test_follow();
  printf("input_source: OK\n");
  return 0;
}
