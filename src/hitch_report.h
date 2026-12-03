// rbb - the hitch report: where the game spends a frame that takes too long (rbb_hitch_report), in the log.

#pragma once

namespace rbb {

// After NativeXRenderer is initialized: with rbb_hitch_report on, a watch of the game's frames starts. When no frame
// comes for rbb_hitch_ms, the game's threads are sampled until the next one, and the log gets what they were doing:
// the recompiled game's functions (by guest address) that took the time, and the system calls they waited in.
void StartHitchReport();
// Before the game shuts down (ReXApp::OnShutdown).
void StopHitchReport();

}  // namespace rbb
