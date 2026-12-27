#!/bin/sh
# Makes the UniVim input source show up in the Globe-key switcher and the
# input menu after `make install-ime`.
#
# Two macOS 26/27 quirks conspire here (both observed directly on 27.3):
#
# 1. System Settings records an enabled third-party input method only in the
#    new com.apple.inputsources domain; the Globe switcher and input menu
#    agents still key off com.apple.HIToolbox's AppleEnabledInputSources,
#    which Settings no longer writes third-party entries into.
#
# 2. TextInputMenuAgent renders the *flattened input-mode list*, and an
#    enabled input method contributes one row per enabled MODE. Apple's own
#    IMs get two prefs rows (parent "Keyboard Input Method" + one "Input
#    Mode" per mode); Settings writes only the parent row for a third-party
#    IM, so its mode stays disabled and it renders zero rows -- enabled,
#    selectable through the TIS API, yet invisible in every switcher UI.
#
# So: write the parent row AND the mode row into com.apple.HIToolbox,
# exactly in the shape Apple's Korean IM uses, then bounce the agents.
# (com.apple.inputsources rejects writes from unentitled processes --
# "Could not write domain" -- so that one is attempted only best-effort;
# Settings already maintains the parent row there itself.) Settings
# rewrites these arrays from its own model on any input-source edit, which
# can drop our rows again -- rerunning this script (or `make install-ime`)
# repairs that.
set -e

BUNDLE_ID="org.univim.inputmethod.UniVim"
MODE_ID="org.univim.inputmethod.UniVim.VI"

# Drop rows from retired org.univim identities (renames leave ghosts behind;
# a stale row for a no-longer-registered source confuses the enabled list).
defaults export com.apple.HIToolbox - | /usr/bin/python3 -c "
import plistlib, sys
d = plistlib.loads(sys.stdin.buffer.read())
rows = d.get('AppleEnabledInputSources', [])
kept = [r for r in rows
        if not (str(r.get('Bundle ID', '')).startswith('org.univim')
                and r.get('Bundle ID') != '$BUNDLE_ID')]
if kept != rows:
    d['AppleEnabledInputSources'] = kept
    print('enable_input_source: purged %d stale org.univim row(s)' % (len(rows) - len(kept)), file=sys.stderr)
sys.stdout.buffer.write(plistlib.dumps(d))
" | defaults import com.apple.HIToolbox -

PARENT_ROW="<dict><key>Bundle ID</key><string>$BUNDLE_ID</string><key>InputSourceKind</key><string>Keyboard Input Method</string></dict>"
MODE_ROW="<dict><key>Bundle ID</key><string>$BUNDLE_ID</string><key>Input Mode</key><string>$MODE_ID</string><key>InputSourceKind</key><string>Input Mode</string></dict>"

add_row() {
  domain="$1"; key="$2"; marker="$3"; row="$4"; label="$5"
  if defaults read "$domain" "$key" 2>/dev/null | grep -q "$marker"; then
    echo "enable_input_source: $domain already has the $label row"
  elif defaults write "$domain" "$key" -array-add "$row" 2>/dev/null; then
    echo "enable_input_source: added $label row to $domain"
  else
    echo "enable_input_source: cannot write $domain ($label row) -- skipped"
  fi
}

add_row com.apple.HIToolbox AppleEnabledInputSources "$MODE_ID" "$MODE_ROW" mode
add_row com.apple.HIToolbox AppleEnabledInputSources "Keyboard Input Method\";" "$PARENT_ROW" parent || true
# Parent-row probe above is loose (any IM parent row matches); re-check ours.
if ! defaults read com.apple.HIToolbox AppleEnabledInputSources 2>/dev/null \
    | grep -B1 "Keyboard Input Method" | grep -q "$BUNDLE_ID"; then
  defaults write com.apple.HIToolbox AppleEnabledInputSources -array-add "$PARENT_ROW"
  echo "enable_input_source: added parent row to com.apple.HIToolbox"
fi
add_row com.apple.inputsources AppleEnabledThirdPartyInputSources "$MODE_ID" "$MODE_ROW" mode

# Both agents cache the list from login; restart them so the new rows are
# picked up now. macOS respawns them automatically.
killall TextInputMenuAgent TextInputSwitcher 2>/dev/null || true
