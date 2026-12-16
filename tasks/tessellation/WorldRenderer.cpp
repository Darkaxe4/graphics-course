#include "WorldRenderer.hpp"
#include "Gpu.hpp"
#include <glm/gtc/noise.hpp>
#include <imgui.h>
#include <etna/Profiling.hpp>
using glm::mat4;
using glm::vec2;
using glm::vec3;
using glm::vec4;
#include "Rocks.hpp"
constexpr auto sampled = DT::eCombinedImageSampler;
constexpr auto storage = DT::eStorageBuffer;
constexpr auto asset = Usage::eSampled | Usage::eTransferDst;
struct Params
{
  vec4 rock{.22f, 55, .3f, 1.35f};
  mat4 vp{}, inv{};
  vec4 eye{}, sun{.5f, .7f, .25f, 4}, detail{12, .35f, .85f, .6f};
  vec4 cloud{.51f, .7f, .045f, 0}, layer{120, 160, 12, 3};
  vec4 post{1, 1, 0, 0};
  mat4 light{};
  vec4 grass{.9f, .62f, 29, 5}, wind{.4f, .24f, 2, 5};
};
struct Island : Gpu
{
  etna::Buffer meadow, indirect, strip;
  etna::Image mask;
  void initGrass(const std::vector<F>& formats)
  {
    meadow = buffer(512 * 512 * 32, BU::eStorageBuffer);
    indirect = buffer(20, BU::eIndirectBuffer | BU::eStorageBuffer | BU::eTransferDst);
    mask = ctx.createImage(
      {.extent = {512, 512, 1},
       .name = "Sparse grass",
       .format = F::eR8G8B8A8Unorm,
       .imageUsage = asset});
    bind(15, meadow);
    bind(16, indirect);
    bind(17, mask, *repeat);
    std::vector<uint32_t> ids;
    for (uint32_t i = 0; i < 8; i += 2)
      ids.insert(ids.end(), {i, i + 1, i + 2, i + 1, i + 3, i + 2});
    strip = buffer(ids.size() * 4, BU::eIndexBuffer, ids.data());
    pipeline("grow", "grass.comp", "", {});
    pipeline("grassDepth", "grass.vert", "", {}, vk::CompareOp::eLess);
    pipeline("grass", "grass.vert", "grass.frag", formats, vk::CompareOp::eEqual);
    pipeline("patchDepth", "patch.vert", "", {}, vk::CompareOp::eLess);
    pipeline("patch", "patch.vert", "grass.frag", formats, vk::CompareOp::eEqual);
  }
  void grow()
  {
    ETNA_PROFILE_GPU(cmd, GrassPlacement);
    etna::set_state(cmd, indirect.get(), PS::eTransfer, Access::eTransferWrite);
    etna::flush_barriers(cmd);
    vk::DrawIndexedIndirectCommand args{u.grass.w > 0 ? 3u : 24u, 0, 0, 0, 0};
    cmd.updateBuffer(indirect.get(), 0, sizeof(args), &args);
    etna::set_state(
      cmd, indirect.get(), PS::eComputeShader, Access::eShaderRead | Access::eShaderWrite);
    etna::set_state(cmd, meadow.get(), PS::eComputeShader, Access::eShaderWrite);
    etna::flush_barriers(cmd);
    use("grow", BP::eCompute);
    cmd.dispatch(32, 32, 1);
    etna::set_state(cmd, indirect.get(), PS::eDrawIndirect, Access::eIndirectCommandRead);
    etna::set_state(cmd, meadow.get(), PS::eVertexShader, Access::eShaderRead);
    etna::flush_barriers(cmd);
  }
  etna::Image shadow;
  etna::Buffer meter;
  etna::Image hdr, lut;
  void initPost(F swap)
  {
    u.post.w = float(swap == F::eB8G8R8A8Srgb || swap == F::eR8G8B8A8Srgb);
    hdr = ctx.createImage(
      {.extent = {rect.extent.width, rect.extent.height, 1},
       .name = "HDR",
       .format = F::eB10G11R11UfloatPack32});
    lut = ctx.createImage(
      {.extent = {32, 32, 32},
       .name = "Grade",
       .format = F::eR8G8B8A8Unorm,
       .imageUsage = asset,
       .type = vk::ImageType::e3D});
    meter = buffer(412, BU::eStorageBuffer | BU::eTransferDst);
    bind(11, hdr, *point);
    bind(12, meter);
    bind(13, lut, *linear);
    for (std::string name : {"range", "hist", "adapt"})
      pipeline(name, name + ".comp", "", {});
    pipeline("post", "full.vert", "post.frag", {swap});
  }
  void postprocess(Attachment back)
  {
    ETNA_PROFILE_GPU(cmd, ToneMapping);
    state(hdr);
    auto sync = [&](vk::PipelineStageFlags2 stage, vk::AccessFlags2 access) {
      etna::set_state(cmd, meter.get(), stage, access, ForceSetState::eTrue);
      etna::flush_barriers(cmd);
    };
    sync(PS::eTransfer, Access::eTransferWrite);
    cmd.fillBuffer(meter.get(), 0, 4, 0xffffffffu);
    cmd.fillBuffer(meter.get(), 4, 404, 0);
    if (resetMeter)
    {
      cmd.fillBuffer(meter.get(), 408, 4, 0x3f800000u);
      resetMeter = false;
    }
    for (std::string name : {"range", "hist", "adapt"})
    {
      sync(PS::eComputeShader, Access::eShaderRead | Access::eShaderWrite);
      use(name, BP::eCompute);
      if (name == "adapt")
        cmd.dispatch(1, 1, 1);
      else
        cmd.dispatch((rect.extent.width + 15) / 16, (rect.extent.height + 15) / 16, 1);
    }
    sync(PS::eFragmentShader, Access::eShaderRead);
    etna::RenderTargetState pass(cmd, rect, {back}, {});
    use("post");
    cmd.draw(3, 1, 0, 0);
  }
  bool resetMeter = true;
  etna::Image sky, noise;
  bool bake = true;
  void initSky()
  {
    sky = ctx.createImage(
      {.extent = {2048, 2048, 1},
       .name = "Sky",
       .format = F::eR16G16B16A16Sfloat,
       .imageUsage = Usage::eStorage | Usage::eSampled,
       .layers = 6,
       .flags = vk::ImageCreateFlagBits::eCubeCompatible});
    noise = ctx.createImage(
      {.extent = {64, 64, 64},
       .name = "Noise",
       .format = F::eR32Sfloat,
       .imageUsage = asset,
       .type = vk::ImageType::e3D});
    bind(8, sky, *linear, {.type = vk::ImageViewType::eCube});
    bind(9, sky, {}, {.type = vk::ImageViewType::e2DArray});
    bind(10, noise, *repeat);
    pipeline("sky", "sky.comp", "", {});
  }
  void clouds()
  {
    if (!bake)
      return;
    ETNA_PROFILE_GPU(cmd, SkyBake);
    state(sky, Layout::eGeneral, Access::eShaderWrite);
    use("sky", BP::eCompute);
    cmd.dispatch(256, 256, 6);
    state(sky);
    bake = false;
  }
  std::array<Rock, 2> rocks;
  etna::Buffer transforms;
  float altitude(vec2 xz)
  {
    vec2 q = glm::clamp((xz / 200.f + .5f) * 1024.f - .5f, vec2(0), vec2(1022.99f));
    int i = int(q.y) * 1024 + int(q.x);
    auto f = glm::fract(q);
    return glm::mix(
      glm::mix(heights[i], heights[i + 1], f.x),
      glm::mix(heights[i + 1024], heights[i + 1025], f.x),
      f.y);
  }
  void scatter()
  {
    std::vector<Instance> groups[4];
    vec2 camera(u.eye.x, u.eye.z);
    int r = int(u.rock.y / 4) + 2;
    auto center = glm::ivec2(glm::floor(camera / 4.f));
    for (int z = std::max(-25, center.y - r); z <= std::min(24, center.y + r); z++)
      for (int x = std::max(-25, center.x - r); x <= std::min(24, center.x + r); x++)
      {
        uint32_t key = uint32_t((z + 25) * 50 + x + 25) * 8;
        vec2 p = (vec2(x, z) + vec2(random01(key + 1), random01(key + 2))) * 4.f;
        if (glm::distance(p, camera) > u.rock.y)
          continue;
        float h = altitude(p);
        if (
          random01(key + 3) >=
          u.rock.x * glm::smoothstep(.2f, 5.f, h) * (1 - glm::smoothstep(16.f, 24.f, h)))
          continue;
        float s = glm::mix(u.rock.z, u.rock.w, random01(key + 4));
        vec3 base(p.x, h - s * .13f, p.y);
        vec4 clip = u.vp * vec4(base, 1);
        float margin = 6 * s;
        bool culled =
          (std::abs(clip.x) > clip.w + margin || std::abs(clip.y) > clip.w + margin ||
           clip.z < -margin || clip.z > clip.w + margin);
        auto m =
          glm::rotate(glm::translate(mat4(1), base), 6.283f * random01(key + 5), vec3(0, 1, 0));
        groups[(random01(key + 6) < .32f ? 0 : 1) + (culled ? 2 : 0)].push_back(
          {glm::scale(m, vec3(s)),
           vec4(vec3(.24f, .21f, .19f) * (.6f + random01(key + 7) * .7f), 1)});
      }
    std::vector<Instance> all;
    for (int j = 0; j < 2; j++)
    {
      rocks[j].start = uint32_t(all.size());
      rocks[j].instances = uint32_t(groups[j].size());
      all.insert(all.end(), groups[j].begin(), groups[j].end());
      all.insert(all.end(), groups[j + 2].begin(), groups[j + 2].end());
      rocks[j].casters = uint32_t(all.size()) - rocks[j].start;
    }
    if (all.empty())
      return;
    size_t bytes = all.size() * sizeof(Instance);
    staging.push_back(buffer(bytes, BU::eTransferSrc, all.data()));
    etna::set_state(cmd, transforms.get(), PS::eTransfer, Access::eTransferWrite);
    etna::flush_barriers(cmd);
    cmd.copyBuffer(staging.back().get(), transforms.get(), {vk::BufferCopy{0, 0, bytes}});
    etna::set_state(cmd, transforms.get(), PS::eVertexShader, Access::eShaderRead);
    etna::flush_barriers(cmd);
  }
  Params u;
  vk::Rect2D rect{};
  std::array<etna::Image, 3> g;
  etna::Image depth, height, biomes;
  etna::Buffer params, grid;
  bool first = true, dirty = true;
  float scale = 3, gain = .51f, seed = 5;
  std::vector<float> heights;
  void init(glm::uvec2 size, F swap)
  {
    rect = vk::Rect2D{{0, 0}, {size.x, size.y}};
    descriptors(
      {storage,
       sampled,
       sampled,
       storage,
       sampled,
       sampled,
       sampled,
       sampled,
       sampled,
       DT::eStorageImage,
       sampled,
       sampled,
       storage,
       sampled,
       sampled,
       storage,
       storage,
       sampled});
    initSky();
    initPost(swap);
    shadow = ctx.createImage(
      {.extent = {4096, 4096, 1},
       .name = "Sun shadow",
       .format = F::eD32Sfloat,
       .imageUsage = Usage::eSampled | Usage::eDepthStencilAttachment});
    bind(14, shadow, *point);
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
    bind(4, depth, *point);
    std::vector<F> formats(3, F::eR8G8B8A8Unorm);
    formats[1] = F::eR8G8Unorm;
    initGrass(formats);
    for (uint32_t i = 0; i < 3; i++)
    {
      g[i] =
        ctx.createImage({.extent = {size.x, size.y, 1}, .name = "GBuffer", .format = formats[i]});
      bind(5 + i, g[i], *point);
    }
    pipeline("terrainDepth", "terrain.vert", "", {}, vk::CompareOp::eLess);
    pipeline("rocksDepth", "rock.vert", "", {}, vk::CompareOp::eLess);
    pipeline("terrain", "terrain.vert", "terrain.frag", formats, vk::CompareOp::eEqual);
    pipeline("decals", "full.vert", "decal.frag", formats);
    pipeline("light", "full.vert", "light.frag", {hdr.getFormat()});
    rocks[0].load(*this, "boulder_01");
    rocks[1].load(*this, "rock_09");
    transforms = buffer(2500 * sizeof(Instance), BU::eStorageBuffer | BU::eTransferDst);
    bind(3, transforms);
    pipeline("rocks", "rock.vert", "rock.frag", formats, vk::CompareOp::eEqual);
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
    bake |= ImGui::SliderFloat("Sun X", &u.sun.x, -1, 1);
    bake |= ImGui::SliderFloat("Sun elevation", &u.sun.y, .03f, 1);
    bake |= ImGui::SliderFloat("Sun Z", &u.sun.z, -1, 1);
    bake |= ImGui::SliderFloat("Intensity", &u.sun.w, 0, 15);
    ImGui::SliderFloat("Tiling", &u.detail.x, 2, 70);
    ImGui::SliderFloat("Relief", &u.detail.y, 0, 2);
    ImGui::SliderFloat("Rock density", &u.rock.x, 0, 1);
    ImGui::SliderFloat("Rock distance", &u.rock.y, 5, 170);
    ImGui::SliderFloat("Min size", &u.rock.z, .1f, u.rock.w);
    ImGui::SliderFloat("Max size", &u.rock.w, u.rock.z, 3);
    ImGui::SliderFloat("Decal opacity", &u.detail.z, 0, 1);
    ImGui::SliderFloat("Decal relief", &u.detail.w, 0, 1);
    bake |= ImGui::SliderFloat("Coverage", &u.cloud.x, 0, 1);
    bake |= ImGui::SliderFloat("Cloud density", &u.cloud.y, 0, 2);
    bake |= ImGui::SliderFloat("Cloud scale", &u.cloud.z, .005f, .12f);
    bake |= ImGui::SliderFloat("Cloud base", &u.layer.x, 10, u.layer.y - 1);
    bake |= ImGui::SliderFloat("Cloud top", &u.layer.y, u.layer.x + 1, 400);
    bake |= ImGui::SliderFloat("Ray steps", &u.layer.z, 2, 40, "%.0f");
    bake |= ImGui::SliderFloat("Shadow steps", &u.layer.w, 1, 8, "%.0f");
    bool tone = u.post.x > 0, grade = u.post.y > 0;
    ImGui::Checkbox("Tone mapping", &tone);
    ImGui::Checkbox("Color grading", &grade);
    u.post.x = float(tone);
    u.post.y = float(grade);
    ImGui::SliderFloat("Grass density", &u.grass.x, 0, 1);
    ImGui::SliderFloat("Blade height", &u.grass.y, .1f, 1.5f);
    ImGui::SliderFloat("Grass radius", &u.grass.z, 2, 31);
    ImGui::SliderAngle("Wind direction", &u.wind.x);
    ImGui::SliderFloat("Wind strength", &u.wind.y, 0, .8f);
    ImGui::SliderFloat("Wind speed", &u.wind.z, 0, 8);
    ImGui::SliderFloat("Tessellation (0 = strip)", &u.grass.w, 0, 10, "%.0f");
    ImGui::SliderFloat("LOD start", &u.wind.w, 0, 30);
    ImGui::End();
  }
  void frame(Attachment back)
  {
    staging.clear();
    if (first)
    {
      texture(mask, "mask.bin");
      auto grade = readFile(std::string(GRADE_FILE));
      upload(lut, grade.data(), grade.size() * 4);
      std::vector<float> noiseData(64 * 64 * 64);
      for (uint32_t i = 0; i < noiseData.size(); i++)
        noiseData[i] = random01(i);
      upload(noise, noiseData.data(), noiseData.size() * 4);
      texture(biomes, "biomes.bin");
      first = false;
    }
    if (dirty)
      regenerate();
    scatter();
    vec3 direction = glm::normalize(vec3(u.sun));
    u.light =
      glm::orthoRH_ZO(-150.f, 150.f, -150.f, 150.f, 1.f, 380.f) *
      glm::lookAtRH(
        direction * 190.f, vec3(0), std::abs(direction.y) > .97f ? vec3(0, 0, 1) : vec3(0, 1, 0));
    etna::set_state(cmd, params.get(), PS::eTransfer, Access::eTransferWrite);
    etna::flush_barriers(cmd);
    cmd.updateBuffer(params.get(), 0, sizeof(u), &u);
    etna::set_state(cmd, params.get(), PS::eAllCommands, Access::eShaderRead);
    etna::flush_barriers(cmd);
    {
      clouds();
      grow();
      {
        ETNA_PROFILE_GPU(cmd, SunShadow);
        etna::RenderTargetState shadowPass(cmd, {{0, 0}, {4096, 4096}}, {}, target(shadow));
        draw(true, 1);
      }
      state(shadow);
      ETNA_PROFILE_GPU(cmd, DepthPrepass);
      etna::RenderTargetState pass(cmd, rect, {}, target(depth));
      draw(true);
    }
    {
      ETNA_PROFILE_GPU(cmd, GBuffer);
      etna::RenderTargetState pass(
        cmd, rect, {target(g[0]), target(g[1]), target(g[2])}, target(depth, true));
      draw(false);
    }
    state(depth);
    {
      ETNA_PROFILE_GPU(cmd, Decals);
      etna::RenderTargetState pass(
        cmd, rect, {target(g[0], true), target(g[1], true), target(g[2], true)}, {});
      use("decals");
      cmd.draw(3, 1, 0, 0);
    }
    for (auto& im : g)
      state(im);
    {
      ETNA_PROFILE_GPU(cmd, Lighting);
      etna::RenderTargetState pass(cmd, rect, {target(hdr)}, {});
      use("light");
      cmd.draw(3, 1, 0, 0);
    }
    postprocess(back);
  }
  void draw(bool pre, uint32_t sunView = 0)
  {
    cmd.pushConstants(*layout, Stage::eAll, 0, 4, &sunView);
    use(pre ? "terrainDepth" : "terrain");
    cmd.bindIndexBuffer(grid.get(), 0, vk::IndexType::eUint32);
    cmd.drawIndexed(256 * 256 * 6, 1, 0, 0, 0);
    use(pre ? "rocksDepth" : "rocks");
    for (auto& r : rocks)
    {
      auto count = sunView ? r.casters : r.instances;
      if (!count)
        continue;
      cmd.bindVertexBuffers(0, {r.vertices.get()}, {0});
      cmd.bindIndexBuffer(r.indices.get(), 0, vk::IndexType::eUint32);
      cmd.drawIndexed(r.count, count, 0, 0, r.start);
    }
    if (!sunView)
    {
      ETNA_PROFILE_GPU(cmd, GrassDraw);
      if (u.grass.w > 0)
        use(pre ? "patchDepth" : "patch");
      else
        use(pre ? "grassDepth" : "grass");
      cmd.bindIndexBuffer(strip.get(), 0, vk::IndexType::eUint32);
      cmd.drawIndexedIndirect(indirect.get(), 0, 1, 20);
    }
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
  u.post.z = glm::clamp(p.currentTime - u.eye.w, 0.f, .25f);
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
