#pragma once
#include <etna/Etna.hpp>
#include <etna/RenderTargetStates.hpp>
#include <fstream>
#include <cstring>
#include <map>
#include <stdexcept>
using F = vk::Format;
using Stage = vk::ShaderStageFlagBits;
using Usage = vk::ImageUsageFlagBits;
using BU = vk::BufferUsageFlagBits;
using DT = vk::DescriptorType;
using Layout = vk::ImageLayout;
using BP = vk::PipelineBindPoint;
using PS = vk::PipelineStageFlagBits2;
using Access = vk::AccessFlagBits2;
using Attachment = etna::RenderTargetState::AttachmentParams;
using etna::unwrap_vk_result;
inline Attachment target(etna::Image& im, bool load = false)
{
  return {
    .image = im.get(),
    .view = im.getView({}),
    .loadOp = load ? vk::AttachmentLoadOp::eLoad : vk::AttachmentLoadOp::eClear};
}
inline std::vector<uint32_t> readFile(std::string path)
{
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in || in.tellg() <= 0 || size_t(in.tellg()) % 4)
    throw std::runtime_error(path);
  std::vector<uint32_t> v(size_t(in.tellg()) / 4);
  in.seekg(0);
  if (!in.read(reinterpret_cast<char*>(v.data()), v.size() * 4))
    throw std::runtime_error(path);
  return v;
}
struct Gpu
{
  etna::GlobalContext& ctx = etna::get_context();
  vk::Device device = ctx.getDevice();
  vk::CommandBuffer cmd{};
  vk::UniqueSampler linear, point, repeat;
  vk::UniqueDescriptorSetLayout schema;
  vk::UniqueDescriptorPool pool;
  vk::DescriptorSet set{};
  vk::UniquePipelineLayout layout;
  std::map<std::string, vk::UniquePipeline> pipes;
  std::vector<etna::Buffer> staging;
  vk::UniqueSampler sampler(bool filter, bool tile)
  {
    auto f = filter ? vk::Filter::eLinear : vk::Filter::eNearest;
    auto a = tile ? vk::SamplerAddressMode::eRepeat : vk::SamplerAddressMode::eClampToEdge;
    return unwrap_vk_result(device.createSamplerUnique(
      {.magFilter = f,
       .minFilter = f,
       .mipmapMode = filter ? vk::SamplerMipmapMode::eLinear : vk::SamplerMipmapMode::eNearest,
       .addressModeU = a,
       .addressModeV = a,
       .addressModeW = a,
       .maxLod = 16}));
  }
  void descriptors(std::vector<DT> types)
  {
    linear = sampler(true, false);
    point = sampler(false, false);
    repeat = sampler(true, true);
    std::vector<vk::DescriptorSetLayoutBinding> slots;
    std::map<DT, uint32_t> counts;
    for (auto t : types)
    {
      slots.push_back({uint32_t(slots.size()), t, 1, Stage::eAll});
      counts[t]++;
    }
    std::vector<vk::DescriptorPoolSize> sizes;
    for (auto [t, n] : counts)
      sizes.push_back({t, n});
    schema = unwrap_vk_result(device.createDescriptorSetLayoutUnique(
      vk::DescriptorSetLayoutCreateInfo{}.setBindings(slots)));
    pool = unwrap_vk_result(device.createDescriptorPoolUnique(
      vk::DescriptorPoolCreateInfo{.maxSets = 1}.setPoolSizes(sizes)));
    set = unwrap_vk_result(device.allocateDescriptorSets(
      vk::DescriptorSetAllocateInfo{.descriptorPool = *pool}.setSetLayouts(*schema)))[0];
    vk::PushConstantRange range{Stage::eAll, 0, 4};
    layout = unwrap_vk_result(device.createPipelineLayoutUnique(
      vk::PipelineLayoutCreateInfo{}.setSetLayouts(*schema).setPushConstantRanges(range)));
  }
  void bind(uint32_t slot, etna::Buffer& b)
  {
    vk::DescriptorBufferInfo info{b.get(), 0, VK_WHOLE_SIZE};
    device.updateDescriptorSets(
      {vk::WriteDescriptorSet{
        .dstSet = set,
        .dstBinding = slot,
        .descriptorCount = 1,
        .descriptorType = DT::eStorageBuffer,
        .pBufferInfo = &info}},
      {});
  }
  void bind(uint32_t slot, etna::Image& im, vk::Sampler s, etna::Image::ViewParams view = {})
  {
    vk::DescriptorImageInfo info{
      s, im.getView(view), s ? Layout::eShaderReadOnlyOptimal : Layout::eGeneral};
    device.updateDescriptorSets(
      {vk::WriteDescriptorSet{
        .dstSet = set,
        .dstBinding = slot,
        .descriptorCount = 1,
        .descriptorType = s ? DT::eCombinedImageSampler : DT::eStorageImage,
        .pImageInfo = &info}},
      {});
  }
  etna::Buffer buffer(size_t n, vk::BufferUsageFlags usage, const void* src = nullptr)
  {
    auto b = ctx.createBuffer(
      {.size = n,
       .bufferUsage = usage,
       .memoryUsage = src ? VMA_MEMORY_USAGE_CPU_ONLY : VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
       .allocationCreate = src ? VmaAllocationCreateFlags(VMA_ALLOCATION_CREATE_MAPPED_BIT) : 0u,
       .name = "Island"});
    if (src)
      std::memcpy(b.data(), src, n);
    return b;
  }
  void state(
    etna::Image& im,
    Layout l = Layout::eShaderReadOnlyOptimal,
    vk::AccessFlags2 a = Access::eShaderRead)
  {
    etna::set_state(cmd, im.get(), PS::eAllCommands, a, l, im.getAspectMaskByFormat());
    etna::flush_barriers(cmd);
  }
  void upload(etna::Image& im, const void* src, size_t bytes)
  {
    std::vector<vk::BufferImageCopy> regions;
    size_t offset = 0;
    for (uint32_t layer = 0; layer < im.getLayerCount(); ++layer)
    {
      auto e = im.getExtent();
      for (uint32_t m = 0; m < im.getMipLevelCount(); ++m)
      {
        regions.push_back(
          {.bufferOffset = offset,
           .imageSubresource = {vk::ImageAspectFlagBits::eColor, m, layer, 1},
           .imageExtent = e});
        offset += size_t(e.width) * e.height * e.depth * 4;
        e.width = std::max(1u, e.width / 2);
        e.height = std::max(1u, e.height / 2);
      }
    }
    if (offset != bytes)
      throw std::runtime_error("Invalid texture length");
    staging.push_back(buffer(bytes, BU::eTransferSrc, src));
    state(im, Layout::eTransferDstOptimal, Access::eTransferWrite);
    cmd.copyBufferToImage(staging.back().get(), im.get(), Layout::eTransferDstOptimal, regions);
    state(im);
  }
  void texture(etna::Image& im, std::string path)
  {
    auto data = readFile((path == "biomes.bin" ? BIOME_DIR : DATA_DIR) + path);
    upload(im, data.data(), data.size() * 4);
  }
  void pipeline(
    std::string name,
    std::string vs,
    std::string fs,
    std::vector<F> colors,
    vk::CompareOp op = vk::CompareOp::eAlways)
  {
    std::vector<vk::UniqueShaderModule> modules;
    std::vector<vk::PipelineShaderStageCreateInfo> stages;
    auto add = [&](Stage stage, std::string file) {
      auto code = readFile(TESSELLATION_SHADERS_ROOT + file + ".spv");
      modules.push_back(unwrap_vk_result(
        device.createShaderModuleUnique({.codeSize = code.size() * 4, .pCode = code.data()})));
      stages.push_back({.stage = stage, .module = *modules.back(), .pName = "main"});
    };
    if (vs.ends_with(".comp"))
    {
      add(Stage::eCompute, vs);
      pipes[name] = unwrap_vk_result(
        device.createComputePipelineUnique({}, {.stage = stages.front(), .layout = *layout}));
      return;
    }
    add(Stage::eVertex, vs);
    bool patches = vs == "patch.vert";
    if (patches)
    {
      add(Stage::eTessellationControl, "blade.tesc");
      add(Stage::eTessellationEvaluation, "blade.tese");
    }
    if (!fs.empty())
      add(Stage::eFragment, fs);
    vk::PipelineVertexInputStateCreateInfo input{};
    vk::VertexInputBindingDescription binding{0, 24, vk::VertexInputRate::eVertex};
    std::array attrs{
      vk::VertexInputAttributeDescription{0, 0, F::eR32G32B32Sfloat, 0},
      vk::VertexInputAttributeDescription{1, 0, F::eR32G32B32Sfloat, 12}};
    if (vs == "rock.vert")
      input.setVertexBindingDescriptions(binding).setVertexAttributeDescriptions(attrs);
    vk::PipelineInputAssemblyStateCreateInfo assembly{
      .topology = vk::PrimitiveTopology::eTriangleList};
    vk::PipelineTessellationStateCreateInfo tess{.patchControlPoints = 3};
    if (patches)
      assembly.topology = vk::PrimitiveTopology::ePatchList;
    vk::PipelineViewportStateCreateInfo viewport{.viewportCount = 1, .scissorCount = 1};
    vk::PipelineRasterizationStateCreateInfo raster{.lineWidth = 1};
    vk::PipelineMultisampleStateCreateInfo ms{.rasterizationSamples = vk::SampleCountFlagBits::e1};
    bool depth = op != vk::CompareOp::eAlways;
    vk::PipelineDepthStencilStateCreateInfo ds{
      .depthTestEnable = depth,
      .depthWriteEnable = depth && op != vk::CompareOp::eEqual,
      .depthCompareOp = op};
    std::vector<vk::PipelineColorBlendAttachmentState> masks(colors.size());
    for (auto& mask : masks)
      mask.colorWriteMask = vk::ColorComponentFlags(15);
    if (name == "decals")
      for (auto& m : masks)
      {
        m.blendEnable = true;
        m.srcColorBlendFactor = vk::BlendFactor::eSrcAlpha;
        m.dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
        m.dstAlphaBlendFactor = vk::BlendFactor::eOne;
      }
    vk::PipelineColorBlendStateCreateInfo blend{};
    blend.setAttachments(masks);
    std::array states{vk::DynamicState::eViewport, vk::DynamicState::eScissor};
    vk::PipelineDynamicStateCreateInfo dyn{};
    dyn.setDynamicStates(states);
    vk::PipelineRenderingCreateInfo formats{
      .depthAttachmentFormat = depth ? F::eD32Sfloat : F::eUndefined};
    formats.setColorAttachmentFormats(colors);
    vk::GraphicsPipelineCreateInfo ci{
      .pNext = &formats,
      .pVertexInputState = &input,
      .pInputAssemblyState = &assembly,
      .pTessellationState = patches ? &tess : nullptr,
      .pViewportState = &viewport,
      .pRasterizationState = &raster,
      .pMultisampleState = &ms,
      .pDepthStencilState = &ds,
      .pColorBlendState = &blend,
      .pDynamicState = &dyn,
      .layout = *layout};
    pipes[name] = unwrap_vk_result(device.createGraphicsPipelineUnique({}, ci.setStages(stages)));
  }
  void use(const std::string& name, BP bp = BP::eGraphics)
  {
    cmd.bindPipeline(bp, *pipes.at(name));
    cmd.bindDescriptorSets(bp, *layout, 0, {set}, {});
  }
};
