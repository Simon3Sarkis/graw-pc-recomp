// Empty shader recipe: used when src/graw_shader_prep.inc (made by tools/make_shader_prep.py, not in git)
// is absent. One placeholder entry each, never matching (hash 0).
constexpr PrepShader kPrepShaders[] = {{0, 0, 0, 0, 0xFFFFFFFFu, 0, 0}};
constexpr PrepPatch kPrepPatches[] = {{0, 0}};
constexpr uint8_t kPrepXshHeader[] = {88, 69, 83, 72, 32, 32, 18, 25};
constexpr uint8_t kPrepXpsoHeader[] = {88, 69, 80, 83, 0, 0, 0, 0, 32, 38, 2, 40};
constexpr const char* kPrepPipelineFileKind = "fbo";
constexpr size_t kPrepPipelineCount = 0;
alignas(8) constexpr uint8_t kPrepPipelines[68] = {};
