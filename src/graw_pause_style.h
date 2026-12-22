// Ghost Recon Advanced Warfighter's pause menu style: dark glass with thin teal lines, corner
// brackets, a crosshair at the title; the focus an amber outline with a white bar at each end.
// Copy it into the game's src and give MakePauseMenuStyle's result to rex::ui::PauseMenuConfig.
#pragma once

#include <rex/ui/overlay/pause_menu_style.h>

namespace pause_styles::graw {

inline rex::ui::PauseMenuStyle MakePauseMenuStyle() {
  using namespace rex::ui::pause_menu;
  constexpr Color kTeal = 0x79FAF4FF, kLine = 0x5DB0ACFF, kDim = 0x5DB0AC60;
  constexpr Color kAmber = 0xFFC878FF;
  PauseMenuStyle s;

  auto& l = s.layout;
  l.row_height = 54;
  l.row_gap = 8;
  l.row_padding = 28;
  l.title_top = 88;
  l.title_height = 72;
  l.title_x = 92;
  l.rows_top = 206;
  l.panel_top = 182;
  l.panel_gap = 72;
  l.footer_height = 58;
  l.footer_bottom = 40;

  s.title = {38, kTeal, 0x000000A0, 1, 2, 0x79FAF450, 4};
  s.row = {21, 0xBFEDE9FF, 0x000000A0, 1, 1};
  s.row_focused = {22, 0xFFF0D8FF, 0x000000C0, 1, 1};
  s.row_open = {21, 0xFFE2A0FF, 0x000000A0, 1, 1};
  s.panel_title = {25, kTeal, 0x000000A0, 1, 1};
  s.help = {19, 0xD6F2EFFF, 0x000000A0, 1, 1};
  s.tab = {16, 0x9BD0CCFF, 0x000000A0, 1, 1};
  s.tab_open = {16, 0x071213FF};
  s.setting = {18, 0xC8EEEBFF, 0x000000A0, 1, 1};
  s.setting_focused = {18, 0xFFF0D8FF, 0x000000C0, 1, 1};
  s.value = {17, 0xE6FBFAFF, 0x000000A0, 1, 1};
  s.value_focused = {17, 0xFFFFFFFF, 0x000000C0, 1, 1};
  s.restart = {12, 0xF0B060FF};
  s.restart_focused = {12, 0xFFD890FF};
  s.box_title = {26, kTeal, 0x000000A0, 1, 1};
  s.box_text = {19, 0xD6F2EFFF, 0x000000A0, 1, 1};
  s.button = {19, 0xBFEDE9FF, 0x000000A0, 1, 1};
  s.button_focused = {19, 0xFFF0D8FF, 0x000000C0, 1, 1};
  s.footer = {17, 0xC8EEEBFF, 0x000000C0, 1, 1};

  s.scrim = {
      Fill({}, Flat(0x04090AA8)),
      Lines({}, Flat(0x79FAF408), 1, 0, 4),
  };
  // A crosshair left of the title, a line running from under it to the right.
  s.title_part = {
      Outline({Near(6), Near(8), Near(62), Near(64)}, Flat(kLine), 2, 28),
      Outline({Near(24), Near(26), Near(44), Near(46)}, Flat(kTeal), 2, 10),
      Fill({Near(-4), Near(35), Near(20), Near(37)}, Flat(kTeal)),
      Fill({Near(48), Near(35), Near(72), Near(37)}, Flat(kTeal)),
      Fill({Near(33), Near(-2), Near(35), Near(22)}, Flat(kTeal)),
      Fill({Near(33), Near(50), Near(35), Near(74)}, Flat(kTeal)),
      Fill({Near(92), Far(-3), Far(0), Far(-2)}, Across(kLine, 0x5DB0AC00)),
  };

  const auto glass = [=](float out) {
    return Shapes{
        Fill(Inset(-out), Down(0x101C1EE6, 0x0A1314E6)),
        Fill({Near(-out), Near(-out), Far(out), Near(-out + 70)}, Down(0x79FAF41C, 0x79FAF400)),
        Outline(Inset(-out), Flat(kDim), 1),
        Brackets(Inset(-out - 3), Flat(kTeal), 3, 26),
    };
  };
  s.column = glass(24);
  s.help_panel = glass(0);
  s.settings_panel = glass(0);
  s.box = glass(0);
  s.box.insert(s.box.begin(), Fill({}, Flat(0x0C1618FF)));  // nothing shines through a question
  s.box_scrim = {Fill({}, Flat(0x030708B4))};

  s.row_part = {
      Fill({}, Across(0x5DB0AC26, 0x5DB0AC0C)),
      Fill({Near(0), Far(-1), Far(0), Far(0)}, Across(kDim, 0x5DB0AC20)),
  };
  const Shapes amber = {
      Glow(Inset(0), Flat(0xE28C2C60), 14),
      Fill({}, Across(0x70420EE0, 0x50300AC0)),
      Outline({}, Across(0xFFE2A0FF, 0xE28C2CFF), 2),
      Fill({Near(0), Near(0), Near(6), Far(0)}, Flat(0xFFFFFFFF)),
      Fill({Far(-6), Near(0), Far(0), Far(0)}, Flat(0xFFFFFFFF)),
  };
  s.row_focused_part = amber;
  s.row_open_part = {
      Fill({}, Flat(0x70420E60)),
      Outline({}, Flat(0xE28C2CB0), 1),
      Fill({Near(0), Near(0), Near(6), Far(0)}, Flat(kAmber)),
  };
  s.tabs_part = {Fill({Near(0), Far(-1), Far(0), Far(0)}, Flat(kLine))};
  s.tab_part = {
      Fill({}, Flat(0x5DB0AC20)),
      Outline({}, Flat(kDim), 1),
  };
  s.tab_open_part = {Fill({}, Down(0x8FFFF9FF, 0x5DC8C2FF))};
  s.setting_part = {Fill({}, Flat(0x5DB0AC18))};
  s.setting_focused_part = amber;
  s.settings_help = {
      Fill({}, Flat(0x00000060)),
      Fill({Near(0), Near(0), Near(3), Far(0)}, Flat(kTeal)),
  };
  s.button_part = {Fill({}, Flat(0x5DB0AC28)), Outline({}, Flat(kLine), 1)};
  s.button_focused_part = amber;

  s.footer_part = {
      Fill({WindowNear(), Near(0), WindowFar(), Far(0)}, Flat(0x0A1314C8)),
      Fill({WindowNear(), Near(0), WindowFar(), Near(1)}, Flat(kDim)),
      Fill({WindowNear(), Far(-1), WindowFar(), Far(0)}, Flat(kDim)),
  };

  s.arrow = 0x79FAF4A0;
  s.arrow_focused = 0xFFFFFFFF;
  s.track = 0x5DB0AC40;
  s.track_focused = 0xFFE2A040;
  s.mark = 0x79FAF4C0;
  s.mark_focused = 0xFFE2A0FF;
  s.scroll_track = 0x5DB0AC30;
  s.scroll_thumb = kTeal;
  s.key_fill = 0x16282AFF;
  s.key_edge = kLine;
  s.key_text = 0xE6FBFAFF;
  s.pad_fill = 0x0C1718FF;
  s.pad_edge = 0x5DB0ACC0;
  return s;
}

}  // namespace pause_styles::graw
