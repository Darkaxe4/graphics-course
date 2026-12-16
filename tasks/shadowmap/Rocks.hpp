#pragma once
#include <tiny_gltf.h>
struct Rock
{
  etna::Buffer vertices, indices;
  uint32_t count = 0, instances = 0, casters = 0, start = 0;
  void load(Gpu& gpu, std::string id)
  {
    tinygltf::TinyGLTF loader;
    tinygltf::Model model;
    std::string err, warn;
    if (!loader.LoadASCIIFromFile(&model, &err, &warn, ROCK_DIR + id + "/" + id + ".gltf"))
      throw std::runtime_error(err);
    auto& mesh = model.meshes.at(0).primitives.at(0);
    auto& pos = model.accessors.at(mesh.attributes.at("POSITION"));
    auto& normal = model.accessors.at(mesh.attributes.at("NORMAL"));
    auto& idx = model.accessors.at(mesh.indices);
    auto at = [&](const tinygltf::Accessor& a, size_t i) {
      auto& view = model.bufferViews.at(a.bufferView);
      return model.buffers.at(view.buffer).data.data() + view.byteOffset + a.byteOffset +
        i * a.ByteStride(view);
    };
    struct Vertex
    {
      vec3 p, n;
    };
    static_assert(sizeof(Vertex) == 24);
    std::vector<Vertex> v(pos.count);
    float radius =
      float(std::max(pos.maxValues[0] - pos.minValues[0], pos.maxValues[2] - pos.minValues[2])) *
      .5f;
    for (size_t i = 0; i < v.size(); ++i)
    {
      std::memcpy(&v[i].p, at(pos, i), 12);
      std::memcpy(&v[i].n, at(normal, i), 12);
      v[i].p /= radius;
    }
    std::vector<uint32_t> ids(idx.count);
    for (size_t i = 0; i < ids.size(); ++i)
      std::memcpy(
        &ids[i], at(idx, i), idx.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT ? 2 : 4);
    vertices = gpu.buffer(v.size() * sizeof(Vertex), BU::eVertexBuffer, v.data());
    indices = gpu.buffer(ids.size() * 4, BU::eIndexBuffer, ids.data());
    count = uint32_t(ids.size());
  }
};
struct Instance
{
  mat4 model;
  vec4 tint;
};
inline float random01(uint32_t x)
{
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return float(x >> 8) / 16777216.f;
}
