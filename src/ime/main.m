#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>
#import <InputMethodKit/InputMethodKit.h>
#import "UniVimInputController.h"
#include "../vn_engine.h"

// Kept alive for the process lifetime: IMKServer stops serving clients once
// deallocated.
static IMKServer* g_server;

static NSString* bundle_source_id(void) {
  return NSBundle.mainBundle.infoDictionary[@"TISInputSourceID"];
}

// `UniVimIME --register` makes the bundle known to the Text Input Sources
// service so it appears under System Settings > Keyboard > Input Sources >
// "+" > Vietnamese right away, without logging out. Run by `make install-ime`.
static int register_input_source(void) {
  NSURL* bundle_url = NSBundle.mainBundle.bundleURL;
  OSStatus status = TISRegisterInputSource((__bridge CFURLRef) bundle_url);
  if (status != noErr) {
    fprintf(stderr, "UniVimIME: TISRegisterInputSource(%s) failed: %d\n",
            bundle_url.fileSystemRepresentation, (int) status);
    return 1;
  }
  printf("UniVimIME: registered %s\n", bundle_url.fileSystemRepresentation);
  return 0;
}

// `UniVimIME --select` re-selects the UniVim mode. Replacing the installed
// bundle makes the Globe switcher drop the (still enabled, still selected in
// prefs) source until something selects it again, so `make install-ime` runs
// this after registering.
static int select_input_source(void) {
  NSString* mode_id = [bundle_source_id() stringByAppendingString:@".VI"];
  NSDictionary* filter = @{ (__bridge NSString*) kTISPropertyInputSourceID : mode_id };
  NSArray* sources = CFBridgingRelease(
      TISCreateInputSourceList((__bridge CFDictionaryRef) filter, true));
  if (sources.count == 0) {
    fprintf(stderr, "UniVimIME: input mode %s not registered\n", mode_id.UTF8String);
    return 1;
  }
  TISInputSourceRef source = (__bridge TISInputSourceRef) sources.firstObject;
  OSStatus status = TISEnableInputSource(source);
  if (status != noErr)
    fprintf(stderr, "UniVimIME: TISEnableInputSource failed: %d\n", (int) status);
  status = TISSelectInputSource(source);
  if (status != noErr) {
    fprintf(stderr, "UniVimIME: TISSelectInputSource(%s) failed: %d\n",
            mode_id.UTF8String, (int) status);
    return 1;
  }
  printf("UniVimIME: selected %s\n", mode_id.UTF8String);
  return 0;
}

int main(int argc, const char* argv[]) {
  @autoreleasepool {
    if (argc > 1 && strcmp(argv[1], "--register") == 0) return register_input_source();
    if (argc > 1 && strcmp(argv[1], "--select") == 0) return select_input_source();

    NSBundle* bundle = NSBundle.mainBundle;
    NSString* connection = bundle.infoDictionary[@"InputMethodConnectionName"];
    if (!connection) {
      fprintf(stderr, "UniVimIME: InputMethodConnectionName missing from Info.plist\n");
      return 1;
    }

    vn_engine_init(VN_METHOD_SIMPLETELEX);
    univim_ime_reload_config();

    [NSApplication sharedApplication];
    g_server = [[IMKServer alloc] initWithName:connection bundleIdentifier:bundle.bundleIdentifier];
    if (!g_server) {
      fprintf(stderr, "UniVimIME: could not start IMKServer '%s'\n", connection.UTF8String);
      return 1;
    }
    [NSApp run];
  }
  return 0;
}
