// graw_campaign: direct mouse aim (NOTES 58).
#pragma once

#include <cstdint>

namespace graw {
// Around every native call of the campaign's script VM (sub_820D80F0). vm / insn: its r3 / r4. Before returns the
// place in the camera's turn function the call is at (0 = none), which After wants back.
int AimBeforeNative(uint8_t* base, uint32_t vm, uint32_t insn);
// The player's own camera (not a scripted one) turned within the last quarter second. Any thread.
bool PlayerCamera();
void AimAfterNative(uint8_t* base, uint32_t vm, int site);
}  // namespace graw
