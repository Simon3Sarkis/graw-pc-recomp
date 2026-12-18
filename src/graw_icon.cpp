// GRAW - the game's icon, made from the player's own default.xex (its title image).
//
// The port ships no game art. The disc's default.xex carries the title's dashboard image (a
// 64x64 PNG in its XDBF resource block); on the first start it is copied out of the player's own
// game, into their data folder, and shown as the window's and taskbar's icon from then on.

#include "graw_icon.h"

#include <cstdio>
#include <cstring>
#include <vector>

#include <SDL3/SDL.h>

#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/ui/window_sdl.h>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include <stb_image.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace graw {

namespace {

constexpr uint32_t kImageBase = 0x82000000;
constexpr uint32_t kImageSize = 0x009C0000;

uint32_t Be32(const uint8_t* p) {
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

// XDBF: 'XDBF', version, table size, used entries, free table size, used free entries; then
// entries {u16 namespace, u64 id, u32 offset, u32 size}, the free table (8 bytes each), the data.
std::vector<uint8_t> FindTitleImage(const uint8_t* image) {
  for (uint32_t at = 0; at + 24 <= kImageSize; at += 4) {
    const uint8_t* d = image + at;
    if (std::memcmp(d, "XDBF", 4)) {
      continue;
    }
    const uint32_t table = Be32(d + 8), used = Be32(d + 12), free_table = Be32(d + 16);
    if (table > 4096 || used > table || free_table > 4096) {
      continue;
    }
    const size_t data_start = 24 + size_t(table) * 18 + size_t(free_table) * 8;
    for (uint32_t i = 0; i < used; ++i) {
      const uint8_t* e = d + 24 + size_t(i) * 18;
      const uint16_t ns = uint16_t(e[0] << 8 | e[1]);
      const uint64_t id = uint64_t(Be32(e + 2)) << 32 | Be32(e + 6);
      const uint32_t offset = Be32(e + 10), size = Be32(e + 14);
      if (ns == 2 && id == 0x8000 && size >= 8 && size < 1u << 20 &&
          at + data_start + offset + size <= kImageSize &&
          !std::memcmp(d + data_start + offset, "\x89PNG", 4)) {
        const uint8_t* png = d + data_start + offset;
        return {png, png + size};
      }
    }
  }
  return {};
}

bool WriteFile(const std::filesystem::path& path, const void* data, size_t size) {
  FILE* f = rex::filesystem::OpenFile(path, "wb");
  if (!f) {
    return false;
  }
  const bool ok = std::fwrite(data, 1, size, f) == size;
  std::fclose(f);
  return ok;
}

}  // namespace

std::filesystem::path IconPath(const std::filesystem::path& user_data_root, const char* extension) {
  return user_data_root / (std::string("graw_icon") + extension);
}

bool SaveGameIcon(const uint8_t* base, const std::filesystem::path& user_data_root) {
  std::error_code ec;
  const auto png_path = IconPath(user_data_root, ".png");
  const auto ico_path = IconPath(user_data_root, ".ico");
  if (!base || user_data_root.empty() ||
      (std::filesystem::exists(png_path, ec) && std::filesystem::exists(ico_path, ec))) {
    return false;
  }
  const std::vector<uint8_t> png = FindTitleImage(base + kImageBase);
  int w = 0, h = 0, n = 0;
  if (png.empty() || !stbi_info_from_memory(png.data(), int(png.size()), &w, &h, &n) || w < 16 ||
      h < 16 || w > 256 || h > 256) {
    REXLOG_WARN("[graw] no title image in the game's default.xex; the window keeps its own icon");
    return false;
  }
  std::filesystem::create_directories(user_data_root, ec);
  // .ico with the PNG inside (Windows Vista and later): one 6-byte header, one 16-byte entry.
  std::vector<uint8_t> ico(22);
  auto put16 = [&](size_t at, uint32_t v) { ico[at] = uint8_t(v), ico[at + 1] = uint8_t(v >> 8); };
  auto put32 = [&](size_t at, uint32_t v) { put16(at, v & 0xFFFF), put16(at + 2, v >> 16); };
  put16(2, 1);  // icon
  put16(4, 1);  // one image
  ico[6] = uint8_t(w == 256 ? 0 : w);
  ico[7] = uint8_t(h == 256 ? 0 : h);
  put16(10, 1);   // planes
  put16(12, 32);  // bits per pixel
  put32(14, uint32_t(png.size()));
  put32(18, 22);
  ico.insert(ico.end(), png.begin(), png.end());
  const bool ok = WriteFile(png_path, png.data(), png.size()) &&
                  WriteFile(ico_path, ico.data(), ico.size());
  REXLOG_INFO("[graw] game icon {} ({}x{}) from the player's default.xex", ok ? "saved" : "not saved",
              w, h);
  return ok;
}

void ApplyGameIcon(rex::ui::Window* window, const std::filesystem::path& user_data_root) {
  auto* sdl = dynamic_cast<rex::ui::WindowSDL*>(window);
  if (!sdl || !sdl->sdl_window() || user_data_root.empty()) {
    return;
  }
  const auto path = IconPath(user_data_root, ".png");
  std::vector<uint8_t> png;
  if (FILE* f = rex::filesystem::OpenFile(path, "rb")) {
    png.resize(1u << 20);
    png.resize(std::fread(png.data(), 1, png.size(), f));
    std::fclose(f);
  }
  int w = 0, h = 0, n = 0;
  stbi_uc* pixels =
      png.empty() ? nullptr : stbi_load_from_memory(png.data(), int(png.size()), &w, &h, &n, 4);
  if (!pixels) {
    return;
  }
  if (SDL_Surface* surface = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, pixels, w * 4)) {
    SDL_SetWindowIcon(sdl->sdl_window(), surface);  // copies the pixels
    SDL_DestroySurface(surface);
  }
  stbi_image_free(pixels);
}

}  // namespace graw
