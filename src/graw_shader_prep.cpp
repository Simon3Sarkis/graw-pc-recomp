// GRAW - every shader and pipeline built before the game first draws with it.
//
// Where GRAW's shaders come from (NOTES boot 27-28):
// - The campaign (Yeti_Final_Xenon.exe) loads precompiled shaders from NewYetiShadersX360.sdf (Nov 2005
//   XDK containers, magic 0x102A0E00 pixel / 0x102A0E01 vertex, microcode = the psize bytes right after
//   the vsize-byte header). D3D rewrites a few vertex fetch words in vertex shaders before the GPU sees
//   them (vertex layout), always the same per layout.
// - The front end (default.xex) and multiplayer (GR3Xenon_Release.exe) compile every shader they draw
//   from HLSL while running (Red Storm's fragment linker + the XDK's D3DX compiler in the XEX).
// A new player's shader cache is empty, so without help each one is translated and its pipeline built at
// its first draw: held-back frames.
//
// tools/make_shader_prep.py turns test runs into graw_shader_prep.inc: for each shader the offset of its
// microcode in the .sdf (or none: compiled at run time), the words D3D rewrites, the hashes; and the
// pipeline descriptions (render states and shader hashes) recorded on scripted tours. No microcode.
//
// Before the game starts (PrepareShaders) the missing .sdf shaders are rebuilt from the player's own file
// into the cache, each checked against its hash, and the pipelines added: the SDK builds them at load.
// The compile hooks (graw_hooks.cpp, graw_mp_hooks.cpp) hand each shader the game compiles to the GPU
// code, which builds the stored pipelines that use it in the background, before their first draw.
//
// Nothing the game sees changes: the hooks' originals run first, untouched.

#include "graw_shader_prep.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>
#include <span>
#include <string>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/filesystem/vfs.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/system/xtypes.h>

#define XXH_INLINE_ALL
#include <xxhash.h>

REXCVAR_DEFINE_BOOL(graw_prepare_shaders, true, "GRAW",
                    "Build every known shader and its pipelines before their first draw: the campaign's "
                    "from the player's .sdf at start, the ones the game compiles from HLSL as it compiles "
                    "them (first start: no pipeline builds while playing)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DEFINE_STRING(graw_shader_dump, "", "GRAW/Debug",
                      "Research: append each shader the game compiles from HLSL to this file (input of "
                      "tools/make_shader_prep.py)");
REXCVAR_DEFINE_BOOL(graw_prep_log_handoff, false, "GRAW/Debug",
                    "Research: log each shader container handed to the shader prep (hash, type, recipe matches)");

namespace {

struct PrepShader {
  uint64_t source_hash;  // XXH3 of the microcode in the .sdf or as compiled
  uint64_t hash;         // XXH3 of the microcode the GPU gets
  uint32_t dword_count;
  uint32_t type;         // 0 vertex, 1 pixel
  uint32_t sdf_offset;   // offset of the microcode in NewYetiShadersX360.sdf; UINT32_MAX: compiled at run time
  uint32_t patch_first;
  uint32_t patch_count;
};
struct PrepPatch {
  uint32_t word;
  uint32_t value;
};

// The recipe is made locally from test runs (tools/make_shader_prep.py) and kept out of git until the owner
// decides whether it may ship (it holds hashes, .sdf offsets, render states and rewritten vertex fetch
// words). Without it the port builds with an empty recipe: every shader is built at its first draw.
#if __has_include("graw_shader_prep.inc")
#include "graw_shader_prep.inc"
#else
#include "graw_shader_prep_empty.inc"
#endif

constexpr size_t kPipelineRecordSize = 68;  // description hash + PipelineDescription
constexpr const char* kSdfPath = "game:\\NewYetiShadersX360.sdf";
constexpr const char* kTitle = "555307D5";

std::atomic<rex::system::IGraphicsSystem*> g_graphics{nullptr};
std::atomic<uint32_t> g_given{0}, g_mismatched{0}, g_unknown{0};

uint32_t LoadBE(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

// Applies a recipe entry's rewritten words to a copy of `source` and checks the hash.
bool BuildShader(const PrepShader& s, std::span<const uint8_t> source, std::vector<uint8_t>& out) {
  if (source.size() != size_t(s.dword_count) * 4) {
    return false;
  }
  out.assign(source.begin(), source.end());
  for (uint32_t i = 0; i < s.patch_count; ++i) {
    const PrepPatch& patch = kPrepPatches[s.patch_first + i];
    uint8_t* w = out.data() + size_t(patch.word) * 4;
    w[0] = uint8_t(patch.value >> 24);
    w[1] = uint8_t(patch.value >> 16);
    w[2] = uint8_t(patch.value >> 8);
    w[3] = uint8_t(patch.value);
  }
  return XXH3_64bits(out.data(), out.size()) == s.hash;
}

void DumpShader(uint32_t type, std::span<const uint8_t> ucode, const std::string& path) {
  static std::mutex lock;
  std::lock_guard<std::mutex> guard(lock);
  if (FILE* f = rex::filesystem::OpenFile(rex::to_path(path), "ab")) {
    const uint32_t header[2] = {type, uint32_t(ucode.size())};
    std::fwrite(header, 4, 2, f);
    std::fwrite(ucode.data(), 1, ucode.size(), f);
    std::fclose(f);
  }
}

FILE* OpenForAppend(const std::filesystem::path& path, std::span<const uint8_t> header,
                    std::vector<uint8_t>& records, size_t (*record_size)(std::span<const uint8_t>)) {
  std::vector<uint8_t> data;
  std::error_code ec;
  if (FILE* f = rex::filesystem::OpenFile(path, "rb")) {
    data.resize(size_t(std::filesystem::file_size(path, ec)));
    data.resize(std::fread(data.data(), 1, data.size(), f));
    std::fclose(f);
  }
  records.clear();
  if (!data.empty()) {
    if (data.size() < header.size() || std::memcmp(data.data(), header.data(), header.size())) {
      return nullptr;  // another storage version: the SDK starts it over
    }
    size_t p = header.size();
    while (p < data.size()) {
      const size_t n = record_size(std::span<const uint8_t>(data).subspan(p));
      if (!n || p + n > data.size()) {
        break;
      }
      p += n;
    }
    records.assign(data.begin() + header.size(), data.begin() + p);
    if (p != data.size()) {
      std::filesystem::resize_file(path, p, ec);  // a cut-off last record
      if (ec) {
        return nullptr;
      }
    }
  }
  FILE* f = rex::filesystem::OpenFile(path, "ab");
  if (f && data.empty()) {
    std::fwrite(header.data(), 1, header.size(), f);
  }
  return f;
}

size_t ShaderRecordSize(std::span<const uint8_t> d) {
  if (d.size() < 12) {
    return 0;
  }
  uint32_t word;
  std::memcpy(&word, d.data() + 8, 4);
  return 12 + size_t(word & 0x7FFFFFFF) * 4;
}

size_t PipelineRecordSize(std::span<const uint8_t> d) {
  return d.size() >= kPipelineRecordSize ? kPipelineRecordSize : 0;
}

std::filesystem::path SetupMarker(const std::filesystem::path& cache_root) {
  return cache_root / "shaders" / "graw_prepared.txt";
}

std::mutex g_seen_lock;
std::set<uint64_t> g_seen;  // handed over already

std::string RecipeId() {
  return fmt::format("recipe {} shaders {} pipelines {:016x}\n", std::size(kPrepShaders), kPrepPipelineCount,
                     XXH3_64bits(kPrepPipelines, kPrepPipelineCount * kPipelineRecordSize));
}

}  // namespace

namespace graw {

void ForgetGivenShaders() {
  std::lock_guard<std::mutex> guard(g_seen_lock);
  g_seen.clear();
}

void GiveCompiledShader(uint8_t* base, uint32_t container) {
  if (container < 0x10000 || container >= 0xF0000000u - 0x10) {
    return;
  }
  const uint8_t* c = base + container;
  const uint32_t flags = LoadBE(c), vsize = LoadBE(c + 4), psize = LoadBE(c + 8);
  if ((flags & 0xFFFFFF00u) != 0x102A0E00u || vsize < 0x24 || vsize >= 0x10000 || !psize ||
      psize % 4 || psize >= 0x100000) {
    static std::atomic<uint32_t> logged_reject{0};
    if (logged_reject.fetch_add(1, std::memory_order_relaxed) < 12) {
      REXLOG_INFO("[graw] shader preparation: container {:08X} skipped (flags {:08X}, vsize {}, psize {})",
                  container, flags, vsize, psize);
    }
    return;
  }
  const uint32_t type = (flags & 1) ? 0 : 1;
  GiveShaderCode(type, std::span<const uint8_t>(c + vsize, psize), true);
}

bool GiveShaderCode(uint32_t type, std::span<const uint8_t> ucode, bool compiled) {
  const uint64_t source_hash = XXH3_64bits(ucode.data(), ucode.size());
  {
    // Each distinct shader once (the hooked function also serves constant lookups of existing shaders).
    std::lock_guard<std::mutex> guard(g_seen_lock);
    if (!g_seen.insert(source_hash ^ type).second) {
      return false;
    }
  }
  const std::string dump = REXCVAR_GET(graw_shader_dump);
  if (compiled && !dump.empty()) {
    DumpShader(type, ucode, dump);
  }
  if (REXCVAR_GET(graw_prep_log_handoff)) {
    static std::atomic<uint32_t> logged_handoff{0};
    if (logged_handoff.fetch_add(1, std::memory_order_relaxed) < 400) {
      REXLOG_INFO("[graw] prep handoff: {} {:016X} ({} bytes)", type ? "pixel" : "vertex", source_hash, ucode.size());
    }
  }
  rex::system::IGraphicsSystem* graphics = g_graphics.load(std::memory_order_acquire);
  if (!graphics) {
    return false;
  }
  const PrepShader key{source_hash};
  auto [first, last] = std::equal_range(
      std::begin(kPrepShaders), std::end(kPrepShaders), key,
      [](const PrepShader& a, const PrepShader& b) { return a.source_hash < b.source_hash; });
  if (first == last) {
    ++g_unknown;
    if (REXCVAR_GET(graw_prepare_shaders)) {
      // Not in the recipe: a shader the game compiles at a map load or in a menu no tour visited.
      // A pixel shader's container microcode is what the GPU gets (only vertex shaders have fetch
      // words rewritten by D3D, which the SDK's vertex fetch template serves for every layout);
      // hand it to the SDK as compiled so its pipeline libraries are made before the first draw.
      static std::atomic<uint32_t> logged_unknown{0};
      if (logged_unknown.fetch_add(1, std::memory_order_relaxed) < 40) {
        REXLOG_INFO("[graw] shader preparation: {} {} shader {:016X} not in the recipe: handed to the SDK as "
                    "it is", compiled ? "compiled" : "stored", type ? "pixel" : "vertex", source_hash);
      }
      graphics->PrepareGuestShader(type, reinterpret_cast<const uint32_t*>(ucode.data()),
                                   uint32_t(ucode.size() / 4), !compiled);
    }
    return true;
  }
  std::vector<uint8_t> words;
  for (auto it = first; it != last; ++it) {
    if (it->type != type || !BuildShader(*it, ucode, words)) {
      ++g_mismatched;
      static std::atomic<uint32_t> logged_mismatch{0};
      if (logged_mismatch.fetch_add(1, std::memory_order_relaxed) < 12) {
        REXLOG_INFO("[graw] shader preparation: compiled {} shader {:016X} in the recipe but the rebuilt words "
                    "do not match (entry type {}, {} dwords, {} patches)", type ? "pixel" : "vertex",
                    source_hash, it->type, it->dword_count, it->patch_count);
      }
      continue;
    }
    graphics->PrepareGuestShader(it->type, reinterpret_cast<const uint32_t*>(words.data()), it->dword_count);
    ++g_given;
  }
  return false;  // built before the game started
}

void PrepareShaders(rex::Runtime* runtime, const std::filesystem::path& cache_root) {
  if (!REXCVAR_GET(graw_prepare_shaders) || !runtime || cache_root.empty()) {
    return;
  }
  const auto start = std::chrono::steady_clock::now();
  g_graphics.store(runtime->graphics_system(), std::memory_order_release);
  const auto dir = cache_root / "shaders" / "shareable";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);

  // Shaders: the missing .sdf ones, rebuilt from the player's file.
  std::vector<uint8_t> records;
  FILE* xsh = OpenForAppend(dir / fmt::format("{}.xsh", kTitle), kPrepXshHeader, records, ShaderRecordSize);
  if (!xsh) {
    REXLOG_WARN("[graw] shader preparation skipped (the shader cache file can't be used)");
    return;
  }
  std::set<uint64_t> have;
  for (size_t p = 0; p < records.size();
       p += ShaderRecordSize(std::span<const uint8_t>(records).subspan(p))) {
    uint64_t hash;
    std::memcpy(&hash, records.data() + p, 8);
    have.insert(hash);
  }
  size_t added = 0, failed = 0;
  std::vector<const PrepShader*> wanted;
  for (const PrepShader& s : kPrepShaders) {
    if (s.sdf_offset != UINT32_MAX && !have.count(s.hash)) {
      wanted.push_back(&s);
    }
  }
  std::sort(wanted.begin(), wanted.end(),
            [](const PrepShader* a, const PrepShader* b) { return a->sdf_offset < b->sdf_offset; });
  if (!wanted.empty()) {
    rex::filesystem::File* file = nullptr;
    auto* vfs = runtime->file_system();
    rex::filesystem::Entry* entry = vfs ? vfs->ResolvePath(kSdfPath) : nullptr;
    std::vector<uint8_t> sdf;
    if (entry && !XFAILED(entry->Open(0x80000000 /* generic read */, &file)) && file) {
      sdf.resize(entry->size());
      size_t read = 0;
      if (XFAILED(file->ReadSync(std::span<uint8_t>(sdf), 0, &read))) {
        read = 0;
      }
      sdf.resize(read);
      file->Destroy();
    }
    std::vector<uint8_t> built;
    for (const PrepShader* s : wanted) {
      const size_t bytes = size_t(s->dword_count) * 4;
      if (have.count(s->hash) || size_t(s->sdf_offset) + bytes > sdf.size()) {
        failed += !have.count(s->hash);
        continue;
      }
      const std::span<const uint8_t> source(sdf.data() + s->sdf_offset, bytes);
      if (XXH3_64bits(source.data(), source.size()) != s->source_hash || !BuildShader(*s, source, built)) {
        ++failed;  // another game version: this one builds at its first draw
        continue;
      }
      const uint32_t word = s->dword_count | (s->type << 31);
      std::fwrite(&s->hash, 8, 1, xsh);
      std::fwrite(&word, 4, 1, xsh);
      std::fwrite(built.data(), 1, built.size(), xsh);
      have.insert(s->hash);
      ++added;
    }
  }
  std::fclose(xsh);

  // Pipelines: every recorded one the cache file doesn't have. Ones whose shaders the game compiles while
  // it runs wait in the SDK until the hook hands those over.
  size_t added_pipelines = 0;
  const auto xpso_path = dir / fmt::format("{}.{}.vk.xpso", kTitle, kPrepPipelineFileKind);
  if (FILE* f = OpenForAppend(xpso_path, kPrepXpsoHeader, records, PipelineRecordSize)) {
    std::set<uint64_t> present;
    for (size_t p = 0; p + kPipelineRecordSize <= records.size(); p += kPipelineRecordSize) {
      uint64_t hash;
      std::memcpy(&hash, records.data() + p, 8);
      present.insert(hash);
    }
    for (size_t i = 0; i < kPrepPipelineCount; ++i) {
      const uint8_t* r = kPrepPipelines + i * kPipelineRecordSize;
      uint64_t hash;
      std::memcpy(&hash, r, 8);
      if (!present.count(hash)) {
        std::fwrite(r, 1, kPipelineRecordSize, f);
        ++added_pipelines;
      }
    }
    std::fclose(f);
  } else {
    REXLOG_WARN("[graw] pipeline recipe skipped: the cache file is another storage version");
  }
  const double ms =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  REXLOG_INFO("[graw] shader preparation: {} shaders and {} pipelines added from the game files ({} not "
              "matching this game version); recipe {} shaders / {} pipelines; {:.0f} ms",
              added, added_pipelines, failed, std::size(kPrepShaders), kPrepPipelineCount, ms);
}

bool ShadersPrepared(const std::filesystem::path& cache_root) {
  std::string text(256, '\0');
  FILE* f = rex::filesystem::OpenFile(SetupMarker(cache_root), "rb");
  if (!f) {
    return false;
  }
  text.resize(std::fread(text.data(), 1, text.size(), f));
  std::fclose(f);
  return text == RecipeId();
}

void MarkShadersPrepared(const std::filesystem::path& cache_root) {
  std::error_code ec;
  std::filesystem::create_directories(SetupMarker(cache_root).parent_path(), ec);
  if (FILE* f = rex::filesystem::OpenFile(SetupMarker(cache_root), "wb")) {
    const std::string id = RecipeId();
    std::fwrite(id.data(), 1, id.size(), f);
    std::fclose(f);
  }
}

}  // namespace graw
