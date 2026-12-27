#include "workspace.h"
#include "buffer.h"
#include "event_tap.h"
#include "vn_input.h"
#include "input_source.h"
#import <Carbon/Carbon.h> // kTISNotifySelectedKeyboardInputSourceChanged

void workspace_begin(void **context) {
    workspace_context *ws_context = [workspace_context alloc];
    *context = ws_context;

    [ws_context init];
}

@implementation workspace_context
- (id)init {
    if ((self = [super init])) {
        [[[NSWorkspace sharedWorkspace] notificationCenter] addObserver:self
                selector:@selector(appSwitched:)
                name:NSWorkspaceDidActivateApplicationNotification
                object:nil];

        // Input-source changes are event-driven (no polling): the system posts
        // this distributed notification whenever the selected keyboard input
        // source changes -- including layout switches that happen without an
        // app switch. The callback recomputes the cached IME flag.
        [[NSDistributedNotificationCenter defaultCenter] addObserver:self
                selector:@selector(inputSourceChanged:)
                name:(NSString*)kTISNotifySelectedKeyboardInputSourceChanged
                object:nil];

        // The IMK controller announces, per focused client, whether it is
        // composing with marked text (daemon stands down) or passing keys
        // through (terminals -- daemon composes). Keyed off actual input
        // focus, unlike appSwitched: a Spotlight overlay never activates an
        // app, but its text field does activate the controller.
        [[NSDistributedNotificationCenter defaultCenter] addObserver:self
                selector:@selector(imkCompose:)
                name:@UNIVIM_IMK_COMPOSE_NOTIFICATION
                object:nil];
        [[NSDistributedNotificationCenter defaultCenter] addObserver:self
                selector:@selector(imkPassthrough:)
                name:@UNIVIM_IMK_PASSTHROUGH_NOTIFICATION
                object:nil];

        // Compute once for whatever source is already active at startup, before
        // any switch notification arrives.
        [self applyInputSource];

        // The notification above only fires on a *future* app switch -- the
        // app already frontmost when svim starts (e.g. right after a deploy
        // restart) never gets one, leaving g_event_tap.front_pid/delay_us/
        // strategy at their zero-initialized defaults (pid=0 falls back to
        // the session-wide CGEventPost broadcast instead of the targeted
        // CGEventPostToPid, reintroducing the exact delivery race that fix
        // was for) until the user happens to switch away and back. Resolve
        // the current frontmost app once, immediately, through the same
        // handler used for every later switch.
        NSRunningApplication* frontmost = [[NSWorkspace sharedWorkspace] frontmostApplication];
        if (frontmost) {
          NSNotification* initial = [NSNotification notificationWithName:NSWorkspaceDidActivateApplicationNotification
                                                                    object:nil
                                                                  userInfo:@{NSWorkspaceApplicationKey: frontmost}];
          [self appSwitched:initial];
        }
    }

    return self;
}

- (void)dealloc {
    [[[NSWorkspace sharedWorkspace] notificationCenter] removeObserver:self];
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
    [super dealloc];
}

- (void)appSwitched:(NSNotification *)notification {
    char* name = NULL;
    char* bundle_id = NULL;
    pid_t pid = 0;
    if (notification && notification.userInfo) {
      NSRunningApplication* app = [notification.userInfo objectForKey:NSWorkspaceApplicationKey];
      if (app) {
        name = (char*)[[app localizedName] UTF8String];
        bundle_id = (char*)[[app bundleIdentifier] UTF8String];
        pid = app.processIdentifier;
      }
    }

    snprintf(g_vn_debug_app_name, sizeof(g_vn_debug_app_name), "%s", name ? name : "?");

    g_event_tap.front_pid = pid;
    g_event_tap.front_app_ignored = event_tap_check_blacklist(&g_event_tap,
                                                              name,
                                                              bundle_id    );
    g_event_tap.vn_ignored = vn_input_blacklisted(&g_vn_input, name, bundle_id);
    vn_input_lookup_override(&g_vn_input, name, bundle_id,
                             &g_event_tap.delay_us, &g_event_tap.strategy);
    vn_debug_log("appSwitched: vn_engine_reset (app=%s)", name ? name : "?");
    vn_engine_reset();
    ax_front_app_changed(&g_ax, pid);
}

// UniVim's own InputMethodKit source is a passthrough when this daemon runs
// (src/ime/): selecting it means "Vietnamese on" and the daemon does the
// typing via the event tap, so there's no underlined preedit to leak e.g. a
// password typed into a terminal.
- (void)applyInputSource {
    enum input_source_kind kind = input_source_current();
    bool is_univim = kind == INPUT_SOURCE_UNIVIM;
    g_input_source_is_ime = kind == INPUT_SOURCE_IME;
    vn_input_set_enabled(&g_vn_input,
                         input_source_follow(g_vn_input.enabled, g_vn_input.on_univim_source, is_univim),
                         false);
    g_vn_input.on_univim_source = is_univim;
    if (!is_univim) g_vn_input.imk_composing = false;
}

- (void)imkCompose:(NSNotification *)notification {
    g_vn_input.imk_composing = true;
    // The controller now owns the word being typed; drop any half-composed
    // daemon-side state so it can't fire a stale correction later.
    vn_engine_reset();
    vn_debug_log("imkCompose: daemon standing down");
}

- (void)imkPassthrough:(NSNotification *)notification {
    g_vn_input.imk_composing = false;
    vn_debug_log("imkPassthrough: daemon composing");
}

- (void)inputSourceChanged:(NSNotification *)notification {
    [self applyInputSource];
    // A source switch breaks word context; drop any half-composed Vietnamese
    // word so it doesn't leak across the switch (mirrors appSwitched's reset).
    vn_engine_reset();
    vn_debug_log("inputSourceChanged: g_input_source_is_ime=%d on_univim_source=%d enabled=%d",
                 g_input_source_is_ime, g_vn_input.on_univim_source, g_vn_input.enabled);
}

@end
