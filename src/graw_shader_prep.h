// GRAW - every shader and pipeline built ahead of its first draw (see graw_shader_prep.cpp).

#pragma once

#include <cstdint>
#include <filesystem>
#include <span>

namespace rex {
class Runtime;
}

namespace graw {

// Rebuilds the recipe's .sdf shaders the cache lacks from the player's own NewYetiShadersX360.sdf and
// adds the recipe's pipeline descriptions, so the GPU code builds them at load. Call before the cache is
// loaded (OnPreLaunchModule). All three programs share one cache (title 555307D5) and one recipe.
void PrepareShaders(rex::Runtime* runtime, const std::filesystem::path& cache_root);

// From the compile hooks (front end, multiplayer): a shader container the game just compiled from HLSL.
// Hands the shader to the GPU code (SDK PrepareGuestShader), which builds the stored pipelines that use
// it before their first draw. `container` is a guest address.
void GiveCompiledShader(uint8_t* base, uint32_t container);

// The same for microcode alone (type 0 vertex, 1 pixel). `compiled`: the game made it from HLSL while running
// (else it comes from the .sdf, and may never be drawn: built last, stored only by its first draw).
// True: new to the GPU code, as far as the recipe knows. False: handed over before, or built at the start.
bool GiveShaderCode(uint32_t type, std::span<const uint8_t> ucode, bool compiled);

// The GPU code starts afresh (another render scale): the next hand-over of a shader counts again.
void ForgetGivenShaders();

// The setup window's marker: written when "prepare every shader" has run for this recipe.
bool ShadersPrepared(const std::filesystem::path& cache_root);
void MarkShadersPrepared(const std::filesystem::path& cache_root);

}  // namespace graw
