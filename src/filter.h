#pragma once

// Low-level mouse hook that drops small (accidental) vertical wheel scrolls.
//
// Rule: wheel notches are grouped into "bursts". A notch belongs to the
// current burst if it has the same direction and arrives within `gapMs` of
// the previous notch. Notches are blocked until the burst has accumulated
// `thresholdNotches` notches; from then on the rest of the burst passes.
// High-resolution wheels (delta < 120) are accumulated proportionally.
//
// The hook lives on its own high-priority thread and is only installed while
// filtering is active, so there is no per-event overhead otherwise.
namespace filter {

bool Start();  // start the hook thread
void Stop();   // uninstall the hook and stop the thread

void SetParams(int thresholdNotches, int gapMs);
void SetActive(bool active);  // install / uninstall the hook (call from one thread)

bool HookFailed();  // last install attempt failed
unsigned long long BlockedCount();

}  // namespace filter
