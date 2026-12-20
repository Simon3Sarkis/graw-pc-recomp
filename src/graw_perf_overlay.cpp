// GRAW's look for the SDK's performance overlay (rex/ui/overlay/perf_overlay.h): the theme of the game's
// HUD boxes, and the screen areas the HUD and menus use, so the overlay never sits on them (NOTES 47).
// Linked into all three programs; which one this is comes from the exe's name.
//
// Font: the game's HUD font is IKE01b (made from IKEc.ttf, which is not on the disc). The front end and
// multiplayer keep it in data/magma.glb as "Magma Font" objects ("IKE01b Regular 25 / 38 / 48": compressed
// glyph outlines, one record per character); the campaign in Yeti.big (25 / 36 / 38 / 48). Their format is not
// decoded yet, so the overlay uses its plain font (PLAN: input / overlay follow-ups).

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <cctype>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/ui/overlay/perf_overlay.h>

REXCVAR_DEFINE_INT32(graw_overlay_screen, -1, "GRAW",
                     "Testing: the screen the performance overlay keeps clear of: -1 = this program's "
                     "(front end: menus; campaign and multiplayer: play with the pause menu's panel), "
                     "0 play, 1 menus, 2 loading")
    .range(-1, 2)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace {

namespace po = rex::ui::perf_overlay;

// Picture fractions (x0, y0, x1, y1), measured on 1280x720 snaps (RTX 4090): cold1_fe fe_menu, ckey1 q08_pause,
// cold1_train w036, cold1_miss m110, cold1_mp m040 / m070, mkey3 m01.
struct Area {
  float x0, y0, x1, y1;
};
// Play, both engines: the HUD's boxes. The thin frame along the picture's edges is decoration, not an area
// (it runs round the whole picture).
constexpr Area kPlay[] = {
    {0.065f, 0.795f, 0.175f, 0.895f},  // stance and health (bottom left)
    {0.815f, 0.795f, 0.935f, 0.895f},  // ammunition (bottom right)
    {0.090f, 0.160f, 0.150f, 0.250f},  // Cross-Com / objective icon (top left)
    {0.270f, 0.180f, 0.720f, 0.320f},  // objective and tutorial text (top middle)
    {0.120f, 0.120f, 0.300f, 0.370f},  // multiplayer: drone / Cross-Com view box
    {0.785f, 0.165f, 0.845f, 0.215f},  // multiplayer: match timer
    {0.680f, 0.420f, 0.925f, 0.500f},  // multiplayer: new objective messages
    {0.240f, 0.040f, 0.770f, 0.890f},  // pause / Start Menu and equipment panels (centre)
    {0.852f, 0.060f, 0.863f, 0.940f},  // campaign pause frame's right edge (x 0.858; po_c169: the column touched it)
    {0.100f, 0.870f, 0.900f, 0.960f},  // subtitles
};
// Menus: the Red Storm front end's panel and its corner badge; the campaign's pause pages use the same frame.
constexpr Area kMenu[] = {
    {0.135f, 0.075f, 0.865f, 0.935f},  // the menu panel with its button bar
    {0.080f, 0.000f, 0.200f, 0.230f},  // the crosshair badge over its top-left corner
};
// Loading (multiplayer and campaign mission loads): the panel with the map and briefing.
constexpr Area kLoading[] = {
    {0.130f, 0.095f, 0.935f, 0.985f},
};

enum Screen { kPlayScreen = 0, kMenuScreen = 1, kLoadingScreen = 2 };

int ProgramScreen() {
  static const int screen = [] {
    std::string name = rex::filesystem::GetExecutablePath().filename().string();
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    return name.rfind("graw_campaign", 0) == 0 || name.rfind("graw_mp", 0) == 0 ? kPlayScreen
                                                                                 : kMenuScreen;
  }();
  return screen;
}

void HudAreas(const po::Screen& screen, std::vector<po::Rect>& areas) {
  const int forced = REXCVAR_GET(graw_overlay_screen);
  std::span<const Area> list;
  switch (forced >= 0 ? forced : ProgramScreen()) {
    case kMenuScreen:
      list = kMenu;
      break;
    case kLoadingScreen:
      list = kLoading;
      break;
    default:
      list = kPlay;
      break;
  }
  for (const Area& a : list) {
    areas.push_back(screen.Picture(a.x0, a.y0, a.x1, a.y1));
  }
}

// The HUD's boxes (ammunition, stance; the menus' rows): dark teal at about 75%, a thin cyan edge, square
// corners; values in the HUD's cream white, labels in its cyan, slow frames in the menus' highlight orange.
// Colours sampled from cold1_miss m110 (ammo box: fill 10 28 30, edge 5D B0 AC, digits F8 F8 D8) and the front
// end's frame (79 FA F4). Text sizes between the menus' rows (24 of 1080) and the HUD's digits (33 of 1080), so the
// column fits right of the campaign pause frame.
struct Install {
  Install() {
    po::Theme theme;
    theme.box = 0x101C1EC0;
    theme.border = 0x5DB0ACFF;
    theme.text = 0xF8F8D8FF;
    theme.label = 0x79FAF4FF;
    theme.graph_line = 0x79FAF4FF;
    theme.graph_fill = 0x79FAF433;
    theme.graph_target = 0x5DB0AC90;
    theme.graph_spike = 0xF0A030FF;
    theme.text_size = 26.0f;
    theme.small_text_size = 20.0f;
    theme.border_width = 2.0f;
    theme.corner_radius = 0.0f;
    theme.padding_x = 12.0f;
    theme.padding_y = 6.0f;
    theme.line_gap = 3.0f;
    theme.margin = 10.0f;
    theme.graph_width = 160.0f;
    theme.graph_height = 38.0f;
    theme.corner = 0;  // top right: free in play (both engines), in the menus and beside the pause panel
    po::SetTheme(theme);
    po::SetHudAreasCallback(HudAreas);
  }
};
const Install g_install;

}  // namespace
