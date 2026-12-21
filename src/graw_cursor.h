// Ghost Recon Advanced Warfighter's menu cursor: the Cross-Com's thin teal line over dark glass, orange as its
// focused row when pressed. Drawn from code, no game art.
#pragma once
#include <rex/ui/menu_cursor.h>

namespace graw {

inline rex::ui::MenuCursorStyle MakeMenuCursor() {
  using Layer = rex::ui::MenuCursorLayer;
  const std::vector<std::array<float, 2>> arrow = {{0.0f, 0.0f}, {0.12f, 0.95f}, {0.335f, 0.60f}, {0.735f, 0.50f}};
  const std::vector<std::array<float, 2>> glass = {{0.065f, 0.115f}, {0.155f, 0.795f}, {0.30f, 0.555f}, {0.58f, 0.485f}};
  const std::vector<std::array<float, 2>> pip = {{0.44f, 0.72f}, {0.53f, 0.81f}, {0.44f, 0.90f}, {0.35f, 0.81f}};
  rex::ui::MenuCursorStyle style;
  style.normal = {
      Layer{arrow, 0.01f, 0.13f, 0, 0, {40, 220, 205, 130}, {40, 220, 205, 130}},
      Layer{arrow, 0.012f, 0, 0, 0, {150, 255, 240, 255}, {60, 200, 188, 255}},
      Layer{glass, 0, 0, 0, 0, {8, 44, 46, 255}, {4, 22, 24, 255}},
      Layer{pip, 0, 0, 0, 0, {110, 240, 224, 255}, {110, 240, 224, 255}},
  };
  style.pressed = {
      Layer{arrow, 0.01f, 0.16f, 0, 0, {255, 150, 40, 170}, {255, 150, 40, 170}},
      Layer{arrow, 0.012f, 0, 0, 0, {255, 226, 160, 255}, {226, 140, 44, 255}},
      Layer{glass, 0, 0, 0, 0, {112, 66, 14, 255}, {60, 32, 6, 255}},
      Layer{pip, 0, 0, 0, 0, {255, 200, 100, 255}, {255, 200, 100, 255}},
  };
  return style;
}

}  // namespace graw
