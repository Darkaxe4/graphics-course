#include "WorldRenderer.hpp"
#include "Gpu.hpp"
#include <glm/gtc/noise.hpp>
#include <imgui.h>
using glm::mat4;
using glm::vec2;
using glm::vec3;
using glm::vec4;
constexpr auto sampled = DT::eCombinedImageSampler;
constexpr auto storage = DT::eStorageBuffer;
constexpr auto asset = Usage::eSampled | Usage::eTransferDst;
struct Params
{
  mat4 vp{}, inv{};
  vec4 eye{}, sun{.5f, .7f, .25f, 4}, detail{12, .35f, 0, 0};
};
struct Island : Gpu
{
  Params u;
  vk::Rect2D rect{};
  etna::Image depth, height, biomes;
  etna::Buffer params, grid;
  bool first = true, dirty = true;
  float scale = 3, gain = .51f, seed = 5;
  std::vector<float> heights;
  void init(glm::uvec2 size, F swap)
  {
    rect = vk::Rect2D{{0, 0}, {size.x, size.y}};
    descriptors({storage, sampled, sampled});
    params = buffer(sizeof(u), BU::eStorageBuffer | BU::eTransferDst);
    depth = ctx.createImage(
      {.extent = {size.x, size.y, 1},
       .name = "Depth",
       .format = F::eD32Sfloat,
       .imageUsage = Usage::eDepthStencilAttachment | Usage::eSampled});
    height = ctx.createImage(
      {.extent = {1024, 1024, 1}, .name = "Height", .format = F::eR32Sfloat, .imageUsage = asset});
    biomes = ctx.createImage(
      {.extent = {512, 512, 1},
       .name = "Biomes",
       .format = F::eR8G8B8A8Unorm,
       .imageUsage = asset,
       .layers = 8,
       .mipLevels = 10});
    bind(0, params);
    bind(1, height, *linear);
    bind(2, biomes, *repeat, {.type = vk::ImageViewType::e2DArray});
    std::vector<uint32_t> indices;
    for (uint32_t y = 0; y < 256; y++)
      for (uint32_t x = 0; x < 256; x++)
      {
        uint32_t a = y * 257 + x;
        indices.insert(indices.end(), {a, a + 257, a + 1, a + 1, a + 257, a + 258});
      }
    grid = buffer(indices.size() * 4, BU::eIndexBuffer, indices.data());
    pipeline("terrain", "terrain.vert", "terrain.frag", {swap}, vk::CompareOp::eLess);
  }
  void regenerate()
  {
    heights.resize(1024 * 1024);
    for (int y = 0; y < 1024; y++)
      for (int x = 0; x < 1024; x++)
      {
        vec2 p = (vec2(x, y) + .5f) / 512.f - 1.f;
        float h = 0, amp = .52f;
        vec2 q = p * scale + seed;
        for (int i = 0; i < 6; i++)
        {
          h += amp * glm::perlin(q);
          q = q * 2.03f + 13.2f;
          amp *= gain;
        }
        heights[y * 1024 + x] = std::max(-.4f, 25 * (1 - glm::length(p) * 1.25f + h * .83f));
      }
    upload(height, heights.data(), heights.size() * 4);
    dirty = false;
  }
  void gui()
  {
    ImGui::SetNextWindowSize({345, 455}, ImGuiCond_FirstUseEver);
    ImGui::Begin("Island");
    ImGui::SliderFloat("Frequency", &scale, 1, 7);
    ImGui::SliderFloat("Persistence", &gain, .25f, .72f);
    ImGui::SliderFloat("Seed", &seed, 0, 100);
    dirty |= ImGui::Button("Regenerate");
    ImGui::SliderFloat("Sun X", &u.sun.x, -1, 1);
    ImGui::SliderFloat("Sun elevation", &u.sun.y, .03f, 1);
    ImGui::SliderFloat("Sun Z", &u.sun.z, -1, 1);
    ImGui::SliderFloat("Intensity", &u.sun.w, 0, 15);
    ImGui::SliderFloat("Tiling", &u.detail.x, 2, 70);
    ImGui::SliderFloat("Relief", &u.detail.y, 0, 2);
    ImGui::End();
  }
  void frame(Attachment back)
  {
    staging.clear();
    if (first)
    {
      texture(biomes, "biomes.bin");
      first = false;
    }
    if (dirty)
      regenerate();
    etna::set_state(cmd, params.get(), PS::eTransfer, Access::eTransferWrite);
    etna::flush_barriers(cmd);
    cmd.updateBuffer(params.get(), 0, sizeof(u), &u);
    etna::set_state(cmd, params.get(), PS::eAllCommands, Access::eShaderRead);
    etna::flush_barriers(cmd);
    back.clearColorValue = std::array<float, 4>{.43f, .65f, .92f, 1};
    etna::RenderTargetState pass(cmd, rect, {back}, target(depth));
    use("terrain");
    cmd.bindIndexBuffer(grid.get(), 0, vk::IndexType::eUint32);
    cmd.drawIndexed(256 * 256 * 6, 1, 0, 0, 0);
  }
};
WorldRenderer::WorldRenderer()
  : scene(std::make_unique<Island>())
{
}
WorldRenderer::~WorldRenderer() = default;
void WorldRenderer::allocateResources(glm::uvec2 s)
{
  scene->rect.extent = vk::Extent2D{s.x, s.y};
}
void WorldRenderer::setupPipelines(F f)
{
  auto e = scene->rect.extent;
  auto next = std::make_unique<Island>();
  next->u = scene->u;
  next->scale = scene->scale;
  next->gain = scene->gain;
  next->seed = scene->seed;
  next->init({e.width, e.height}, f);
  scene = std::move(next);
}
void WorldRenderer::update(const FramePacket& p)
{
  auto& u = scene->u;
  auto e = scene->rect.extent;
  u.vp = p.mainCam.projTm(float(e.width) / float(e.height)) * p.mainCam.viewTm();
  u.inv = glm::inverse(u.vp);
  u.eye = vec4(p.mainCam.position, p.currentTime);
}
void WorldRenderer::drawGui()
{
  scene->gui();
}
void WorldRenderer::renderWorld(vk::CommandBuffer c, vk::Image i, vk::ImageView v)
{
  scene->cmd = c;
  scene->frame({.image = i, .view = v});
}
