#pragma once

#include "backend_enums.hpp"
#include "pd/core/math/math.hpp"
#include "pd/core/utils/handle.hpp"

#include <span>

namespace pd {

template <typename T>
using HwHandle = TypedHandle<T>;

// handle types
// 类型别名，方便外部引用，与实际类型解耦
struct Buffer_t;
struct Texture_t;
struct BindingLayout_t;
struct BindingGroupPool_t;
struct BindingGroup_t;
struct PipelineLayout_t;
struct PipelineCache_t;
struct GraphicsPipeline_t;
struct ShaderModule_t;

using HwBufferHandle = HwHandle<Buffer_t>;
using HwTextureHandle = HwHandle<Texture_t>;
using HwBindingLayoutHandle = HwHandle<BindingLayout_t>;
using HwBindingGroupPoolHandle = HwHandle<BindingGroupPool_t>;
using HwBindingGroupHandle = HwHandle<BindingGroup_t>;
using HwPipelineLayoutHandle = HwHandle<PipelineLayout_t>;
using HwGraphicsPipelineHandle = HwHandle<GraphicsPipeline_t>;
using HwShaderModuleHandle = HwHandle<ShaderModule_t>;
using HwPipelineCacheHandle = HwHandle<PipelineCache_t>;

// commands
struct BeginRenderingArgs {
  static constexpr CmdType type = CmdType::BeginRendering;
};

struct EndRenderingArgs {
  static constexpr CmdType type = CmdType::EndRendering;
};

struct SetViewportArgs {
  static constexpr CmdType type = CmdType::SetViewport;
  float x = 0.0f;
  float y = 0.0f;
  float width = 0.0f;
  float height = 0.0f;
  float minDepth = 0.0f;
  float maxDepth = 1.0f;
};

struct SetScissorArgs {
  static constexpr CmdType type = CmdType::SetScissor;
  float offsetX = 0.0f;
  float offsetY = 0.0f;
  float width = 0.0f;
  float height = 0.0f;
};

struct BindGeometryArgs {
  static constexpr CmdType type = CmdType::BindGeometry;
  HwBufferHandle vertexBuffer;
  u32 vertexBufferOffset = 0;
  HwBufferHandle indexBuffer;
  u32 indexBufferOffset = 0;
};

struct UpdateObjectDataArgs {
  static constexpr CmdType type = CmdType::UpdateObjectData;
  math::mat4 model{1.0f};
};

struct BindPipelineArgs {
  static constexpr CmdType type = CmdType::BindPipeline;

  HwGraphicsPipelineHandle pipeline;
  
};

struct DrawIndexedArgs {
  static constexpr CmdType type = CmdType::DrawIndexed;
  u32 indexCount = 0;
  u32 instanceCount = 1;
  u32 firstIndex = 0;
  u32 vertexOffset = 0;
  u32 firstInstance = 0;
};

struct ClearColorImageArgs {
  static constexpr CmdType type = CmdType::ClearColorImage;
};

// common types
struct Extent {
  u32 width = 0;
  u32 height = 0;
  u32 depth = 1;
};
struct FrameData {
  u32 frameIndex = u32_max;
  u32 swapchainImageIndex = u32_max;
};

struct ShaderProgram {
  size_t shaderModuleIndex;
  ShaderStage stage;
  std::string entryPoint = "main";
};

struct VertexDesc {
  struct BufferLayout {
    u32 binding;
    u32 stride;
    VertexRate vertexRate = VertexRate::Vertex;
  };
  struct Attribute {
    u32 location;
    u32 binding;
    TextureFormat format;
  };
  BufferLayout layout;
  Attribute attribute;
};

struct PushConstantRange {
  u32 offset = 0;
  u32 size = 0;
  std::vector<ShaderStage> shaderStages;
};

struct PipelineLayoutCreateDesc {
  std::string_view debugName;
  std::vector<HwBindingLayoutHandle> bindGroupLayouts;
  std::vector<PushConstantRange> pushConstantRanges;
};

struct BindingLayoutResource {
  u32 slot;
  u32 count = 1;
  ResourceBindingType resourceType;
  std::vector<ShaderStage> shaderStages;
  //   std::vector<ResourceBindingFlag> bindingFlags;
};

struct BindingLayoutCreateDesc {
  std::string_view debugName;
  bool bindless = true;
  std::vector<BindingLayoutResource> bindings;
};

struct ShaderModuleCreateDesc {
  std::string_view debugName;
  std::span<const std::byte> spirCode;
};

struct BufferCreateDesc {
  std::string_view debugName;
  BufferUsage usage = BufferUsage::VertexBuffer;
  SharingMode sharingMode = SharingMode::Exclusive;
  MemoryUsage memoryUsage = MemoryUsage::GpuOnly;
  uint64_t deviceSize = 0;
};

struct BufferWriteDesc {
  HwBufferHandle buffer;
  const void* pData = nullptr;
  u64 deviceSize = 0;
  u32 offset = 0;
};

struct TextureWriteDesc {
  HwTextureHandle texture;
  std::span<const std::byte> data;
};

struct FrameConstantsDesc {
  u32 frameIndex = u32_max;
  f32 deltaTime = 0.0f;
  math::mat4 projMat{1.0f};
  math::mat4 viewMat{1.0f};
};

struct VertexBufferLayout {
  u32 binding = u32_max;
  u32 stride = u32_max;
  VertexRate inputRate = VertexRate::Vertex;
};

struct VertexAttribute {
  u32 location = u32_max;
  u32 binding = u32_max;
  VertexFormat format = VertexFormat::RGBA8Unorm;
  u32 offset = 0;
};

struct VertexOptions {
  std::vector<VertexBufferLayout> vertexLayouts;
  std::vector<VertexAttribute> attributes;
};

struct PrimitiveOptions {
  CullMode cullMode = CullMode::Back;
  FrontFace frontFace = FrontFace::CounterClockwise;
};

struct DepthStencilOptions {};

struct MultisampleOptions {};

struct DynamicStateOptions {};

struct GraphicsPipelineCreateDesc {
  std::string_view debugName;
  HwPipelineLayoutHandle layout;
  VertexOptions vertexOptions;
  PrimitiveOptions primitiveOptions;
  DepthStencilOptions depthStencilOptions;
  MultisampleOptions multisampleOptions;
  DynamicStateOptions dynamicStateOptions;
  HwPipelineCacheHandle pipelineCache;
  std::vector<HwShaderModuleHandle> shaderModules;
  std::vector<ShaderProgram> shaderPrograms;
};

struct ImageBinding {
  HwTextureHandle texture;
};

struct BufferBinding {
  HwBufferHandle buffer;
};

struct BindGroupResource {
  u32 bindingSlot;
  ResourceBindingType resourceBindingType;
  union ResourceBinding {
    ImageBinding image;
    BufferBinding buffer;
  };
  ResourceBinding resourceBinding;
  u32 count = 0;
};
struct BindingGroupCreateDesc {
  std::string_view debugName;
  HwBindingLayoutHandle layout;
  std::vector<BindGroupResource> resources;
  u32 maxArrayLength = 0;
};

struct GraphicsPipelineDestroyDesc {
  HwPipelineLayoutHandle layout;
  HwGraphicsPipelineHandle pipeline;
};

struct TextureCreateDesc {
  std::string_view debugName;
  TextureType type = TextureType::TextureType2D;
  TextureFormat format = TextureFormat::RGBA8Unorm;
  Extent extent;
  uint32_t mipLevel = 1;
  uint32_t arrayLeyers = 1;
  TextureUsage usage = TextureUsage::ColorAttachment;
  uint32_t samples = 1;
  std::span<const std::byte> data;
  //   TextureLayout initialLayout = TextureLayout::Undefined;
};

struct Vertex {
  math::vec3 position{};
  math::vec2 uv{};
  math::vec3 normal{};
  math::vec4 tangent{1.0f, 0.0f, 0.0f, 1.0f};
};

struct UniformBufferObject {
  math::mat4 model{1.0f};
  math::mat4 view{1.0f};
  math::mat4 proj{1.0f};
};
}  // namespace pd