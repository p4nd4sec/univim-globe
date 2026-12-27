#import "UniVimInputController.h"
#import <Carbon/Carbon.h> // kVK_Delete
#include <stdlib.h>
#include "ime_session.h"
#include "ime_config.h"
#include "../vn_engine.h"
#include "../input_source.h"
#include "../daemon_lock.h"
#include "ime_app_list.h"

static struct ime_session g_session;

// Who composes for the focused client is decided per activation. Default:
// passthrough -- the daemon types via its event tap (backspace + reinsert),
// with no preedit underline anywhere, the UX Unikey/OpenKey users expect,
// and nothing rendered where typed text wouldn't be (a sudo password
// prompt). The controller composes with marked text only for the compose
// list (launcher overlays like Spotlight; see ime_app_list.h), whose panels
// never become the frontmost app, so the daemon's pid-targeted corrections
// cannot reach them. Either way the daemon is told via a distributed
// notification (see input_source.h); it composes only during passthrough.
// Diagnostic trace (temporary, pre-release): appended unconditionally to
// ~/.config/univim/ime_debug.log so misbehaving clients (Spotlight's SwiftUI
// field) can be diagnosed from the field.
static void ime_log(NSString* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  NSString* msg = [[NSString alloc] initWithFormat:fmt arguments:args];
  va_end(args);
  NSString* path = [NSHomeDirectory() stringByAppendingPathComponent:@".config/univim/ime_debug.log"];
  FILE* f = fopen(path.fileSystemRepresentation, "a");
  if (!f) return;
  fprintf(f, "%s\n", msg.UTF8String);
  fclose(f);
}

static bool g_passthrough = false;
static struct ime_app_list g_compose_apps;
static bool g_compose_apps_loaded = false;

static bool daemon_running(void) {
  char path[1024];
  if (!daemon_lock_path(getenv("HOME"), path, sizeof path)) return false;
  return daemon_lock_is_held(path);
}

void univim_ime_reload_config(void) {
  NSString* dir = [NSHomeDirectory() stringByAppendingPathComponent:@".config/univim"];
  NSString* config_path = [dir stringByAppendingPathComponent:@"vn_config"];
  NSString* macros_path = [dir stringByAppendingPathComponent:@"vn_macros"];

  struct ime_config cfg = ime_config_load(config_path.fileSystemRepresentation);
  vn_engine_set_method(cfg.method);
  vn_engine_set_tone_style(cfg.modern_style);
  if (!vn_engine_load_macros(macros_path.fileSystemRepresentation))
    NSLog(@"UniVim: failed to load macros from %@", macros_path);
}

static NSString* string_from_utf8(const char* bytes, int len) {
  NSString* s = [[NSString alloc] initWithBytes:bytes length:len encoding:NSUTF8StringEncoding];
  return s ?: @"";
}

@implementation UniVimInputController

- (NSUInteger)recognizedEvents:(id)sender {
  // Mouse-down lets a click elsewhere in the field commit the preedit
  // instead of leaving it attached to the old caret position.
  return NSEventMaskKeyDown | NSEventMaskLeftMouseDown;
}

- (void)applyOutput:(struct ime_output)out client:(id<IMKTextInput>)client {
  NSRange not_found = NSMakeRange(NSNotFound, 0);
  if (out.commit_len > 0) {
    // insertText replaces the current marked text, so no explicit clear.
    ime_log(@"applyOutput: commit '%@'", string_from_utf8(out.commit, out.commit_len));
    [client insertText:string_from_utf8(out.commit, out.commit_len) replacementRange:not_found];
  }

  NSString* composing = string_from_utf8(g_session.composing, g_session.composing_len);
  if (composing.length == 0 && out.commit_len > 0) return;

  ime_log(@"applyOutput: setMarkedText '%@'", composing);
  NSRange whole = NSMakeRange(0, composing.length);
  NSDictionary* attrs = [self markForStyle:kTSMHiliteConvertedText atRange:whole];
  NSAttributedString* marked = [[NSAttributedString alloc] initWithString:composing attributes:attrs];
  [client setMarkedText:marked
         selectionRange:NSMakeRange(composing.length, 0)
       replacementRange:not_found];
}

// Compose-mode corrections prefer silent replacement over marked text:
// vn_engine's result ("delete N characters, insert this") is applied with
// insertText:replacementRange: against the characters just before the
// caret. The text lands through the client's own text system -- so unlike
// the daemon's synthetic keystrokes it can't race an autocomplete field --
// and no preedit is ever shown, so nothing is underlined. Marked text
// remains only as the fallback for clients that won't report a caret:
// Spotlight's field reports one, and its marked-text handling is exactly
// why this path exists (it appends each setMarkedText instead of replacing
// the previous one -- typing "sir" rendered "siỉ").
- (BOOL)silentReplace:(struct vn_engine_result)r client:(id<IMKTextInput>)client
                  sel:(NSRange)sel {
  if (r.backspace_count == 0 && r.insert_len == 0) return NO; // raw key: let it type natively
  NSString* insert = string_from_utf8((const char*) r.insert_text, r.insert_len);
  // All Vietnamese codepoints are BMP, so engine character counts equal
  // NSString UTF-16 lengths and plain NSRange arithmetic is safe.
  NSUInteger start = sel.location >= (NSUInteger) r.backspace_count
                   ? sel.location - r.backspace_count : 0;
  ime_log(@"silentReplace: bs=%d insert='%@' sel={%lu,%lu} repl={%lu,%lu}",
          r.backspace_count, insert,
          (unsigned long) sel.location, (unsigned long) sel.length,
          (unsigned long) start, (unsigned long) (sel.location - start));
  [client insertText:insert replacementRange:NSMakeRange(start, sel.location - start)];
  return YES;
}

- (BOOL)handleEvent:(NSEvent*)event client:(id)sender {
  if (g_passthrough) return NO;
  if (event.type == NSEventTypeLeftMouseDown) {
    [self commitComposition:sender];
    return NO;
  }
  if (event.type != NSEventTypeKeyDown) return NO;

  // Silent mode needs the caret; probed per keystroke since a client can
  // refuse it at any time (location == NSNotFound -> marked-text fallback).
  NSRange sel = NSMakeRange(NSNotFound, 0);
  if ([sender respondsToSelector:@selector(selectedRange)]) sel = [sender selectedRange];
  bool silent = sel.location != NSNotFound;
  if (event.type == NSEventTypeKeyDown)
    ime_log(@"handleEvent: '%@' keycode=%d sel={%ld,%lu} silent=%d composing='%s'",
            event.characters, (int) event.keyCode,
            sel.location == NSNotFound ? -1 : (long) sel.location,
            (unsigned long) sel.length, silent, g_session.composing);

  // Shortcuts (Cmd+C, Ctrl+A, ...) end the word and belong to the app.
  NSEventModifierFlags mods = event.modifierFlags;
  if (mods & (NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption)) {
    [self commitComposition:sender];
    return NO;
  }

  if (event.keyCode == kVK_Delete) {
    if (silent && g_session.composing_len == 0) {
      struct vn_engine_result r = vn_engine_process_backspace();
      // A plain one-character deletion with nothing to re-insert is exactly
      // what the key does natively, so let the client do it: some clients
      // (Telegram) treat an empty insertText:replacementRange: as a no-op,
      // and returning YES there swallowed the keystroke -- the character
      // only went on the second press. The engine already dropped it from
      // its word history, so native deletion keeps both sides in step.
      if (r.insert_len == 0 && r.backspace_count == 1) return NO;
      return [self silentReplace:r client:sender sel:sel]; // NO = native delete
    }
    struct ime_output out = ime_session_backspace(&g_session);
    if (!out.handled) return NO;
    [self applyOutput:out client:sender];
    return YES;
  }

  NSString* chars = event.characters;
  unichar ch = chars.length == 1 ? [chars characterAtIndex:0] : 0;
  if (!ime_session_accepts(ch)) {
    // Return, Tab, arrows, Escape, ...: commit, then let the app act on it.
    [self commitComposition:sender];
    return NO;
  }

  // Same guard as the daemon (event_tap.c): a held letter's autorepeat is
  // indistinguishable from a deliberate tap, and Telex reads a 3rd
  // consecutive letter as "cancel the diacritic" -- so one stray repeat
  // would silently corrupt the word ("thấy" -> "thâấ").
  if (event.isARepeat) return YES;

  if (silent && g_session.composing_len == 0) {
    struct vn_engine_result r = vn_engine_process_key(ch,
        (mods & NSEventModifierFlagShift) != 0,
        (mods & NSEventModifierFlagCapsLock) != 0);
    return [self silentReplace:r client:sender sel:sel];
  }

  struct ime_output out = ime_session_key(&g_session, ch,
                                          (mods & NSEventModifierFlagShift) != 0,
                                          (mods & NSEventModifierFlagCapsLock) != 0);
  [self applyOutput:out client:sender];
  return YES;
}

- (void)commitComposition:(id)sender {
  if (g_session.composing_len == 0) {
    vn_engine_reset();
    return;
  }
  [self applyOutput:ime_session_flush(&g_session) client:sender];
}

- (id)composedString:(id)sender {
  return string_from_utf8(g_session.composing, g_session.composing_len);
}

- (void)activateServer:(id)sender {
  [super activateServer:sender];

  if (!g_compose_apps_loaded) {
    NSString* path = [NSHomeDirectory()
        stringByAppendingPathComponent:@".config/univim/vn_ime_compose"];
    g_compose_apps = ime_app_list_load(path.fileSystemRepresentation,
                                       IME_COMPOSE_DEFAULTS, IME_COMPOSE_DEFAULTS_COUNT);
    g_compose_apps_loaded = true;
  }

  NSString* client_bundle = nil;
  if ([sender respondsToSelector:@selector(bundleIdentifier)])
    client_bundle = [sender bundleIdentifier];
  g_passthrough = daemon_running()
      && !ime_app_list_contains(&g_compose_apps, client_bundle.UTF8String);
  ime_log(@"activateServer: client=%@ passthrough=%d", client_bundle, g_passthrough);

  [[NSDistributedNotificationCenter defaultCenter]
      postNotificationName:@(g_passthrough ? UNIVIM_IMK_PASSTHROUGH_NOTIFICATION
                                           : UNIVIM_IMK_COMPOSE_NOTIFICATION)
                    object:nil
                  userInfo:nil
        deliverImmediately:YES];

  univim_ime_reload_config();
  ime_session_init(&g_session);
}

- (void)deactivateServer:(id)sender {
  [self commitComposition:sender];
  // No focused client: hand the keystroke stream back to the daemon until
  // the next activation decides again.
  [[NSDistributedNotificationCenter defaultCenter]
      postNotificationName:@UNIVIM_IMK_PASSTHROUGH_NOTIFICATION
                    object:nil
                  userInfo:nil
        deliverImmediately:YES];
  [super deactivateServer:sender];
}

@end
