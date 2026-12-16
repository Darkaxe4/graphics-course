#pragma once
#include <etna/GlobalContext.hpp>
#include "FramePacket.hpp"

struct Island;
class WorldRenderer
{
public:
  WorldRenderer();
  ~WorldRenderer();
  void allocateResources(glm::uvec2);
  void setupPipelines(vk::Format);
  void update(const FramePacket&);
  void drawGui();
  void renderWorld(vk::CommandBuffer, vk::Image, vk::ImageView);

private:
  std::unique_ptr<Island> scene;
};
