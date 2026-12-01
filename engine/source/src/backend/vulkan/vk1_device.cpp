#include "vk1_device.hpp"

#include "vk1_helper.hpp"

#define VMA_IMPLEMENTATION
#include "vk_mem_alloc.h"

namespace vk1 {

namespace {
bool supportPresentation(VkPhysicalDevice physicalDevice, uint32_t queueFamilyIndex) {
#if defined(VK_USE_PLATFORM_WIN32_KHR)
  return vkGetPhysicalDeviceWin32PresentationSupportKHR(physicalDevice, queueFamilyIndex);
#else
#error "platform not supported!"
#endif
}
}  // namespace

Vk1Device::Vk1Device(Vk1Context&& ctx)
    : mContext(std::move(ctx)),
      mSwapchain(*this) {
  init();
}
Vk1Device::~Vk1Device() { destroy(); }

void Vk1Device::init() {
  // pick physical device
  pickPhysicalDevice();
  initDeviceInfo();
  // create device(vulkan 1.3)
  VkPhysicalDeviceFeatures deviceFeatures{
      .samplerAnisotropy = VK_TRUE,  // better texture filtering
  };
  VkPhysicalDeviceVulkan11Features enableVk11Features{
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,
      .shaderDrawParameters = VK_TRUE,  // to support slang
  };
  VkPhysicalDeviceVulkan12Features enabledVk12Features{
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
      .pNext = &enableVk11Features,
      .descriptorIndexing = true,                             // descriptor indexing
      .shaderSampledImageArrayNonUniformIndexing = true,      // descriptor indexing
      .descriptorBindingUniformBufferUpdateAfterBind = true,  // descriptor indexing
      .descriptorBindingStorageBufferUpdateAfterBind = true,  // descriptor indexing
      .descriptorBindingUpdateUnusedWhilePending = true,      // descriptor indexing
      .descriptorBindingPartiallyBound = true,                // descriptor indexing
      .descriptorBindingVariableDescriptorCount = true,       // descriptor indexing
      .runtimeDescriptorArray = true,                         // descriptor indexing
      .bufferDeviceAddress = true,                            // BDA

  };
  VkPhysicalDeviceVulkan13Features enabledVk13Features{
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
      .pNext = &enabledVk12Features,
      .synchronization2 = true,
      .dynamicRendering = true,
  };
  /*
    // 1.2 以上不用加
    // descriptor indexing的依赖扩展
    // ref: https://docs.vulkan.org/refpages/latest/refpages/source/VK_KHR_maintenance1.html
    extensions.push_back(VK_KHR_MAINTENANCE1_EXTENSION_NAME);
    // ref: https://docs.vulkan.org/refpages/latest/refpages/source/VK_KHR_maintenance3.html
    extensions.push_back(VK_KHR_MAINTENANCE3_EXTENSION_NAME);
    // 从1.2开始ds indexing进入核心，但是如果设备支持1.2，但此扩展没声明，ds indexing不一定可用
    // 故最好显式给
    extensions.push_back(VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME);
  */

  float priority = 1.f;
  assert(mQueueInfo.graphicsQueueFamilyIndex != global::invalidIndex);
  // for now, graphics queue and present queue are the same!
  assert(mQueueInfo.graphicsQueueFamilyIndex == mQueueInfo.presentQueueFamilyIndex);
  VkDeviceQueueCreateInfo queueCreateInfo{
      .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
      .queueFamilyIndex = mQueueInfo.graphicsQueueFamilyIndex,
      .queueCount = 1,
      .pQueuePriorities = &priority,
  };
  VkDeviceCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
      .pNext = &enabledVk13Features,
      .queueCreateInfoCount = 1,
      .pQueueCreateInfos = &queueCreateInfo,
      .enabledExtensionCount = static_cast<uint32_t>(mInfo.enabledExtensions.size()),
      .ppEnabledExtensionNames = mInfo.enabledExtensions.data(),
      .pEnabledFeatures = &deviceFeatures,
  };

  checkResult(vkCreateDevice(mPhysicalDevice, &createInfo, 0, &mDevice));

  // get queue
  vkGetDeviceQueue(mDevice, mQueueInfo.graphicsQueueFamilyIndex, 0, &mQueueInfo.graphicsQueue);
  assert(mQueueInfo.graphicsQueue);
  vkGetDeviceQueue(mDevice, mQueueInfo.presentQueueFamilyIndex, 0, &mQueueInfo.presentQueue);
  assert(mQueueInfo.presentQueue);

  // init vma
  VmaVulkanFunctions vkFunctions{
      .vkGetInstanceProcAddr = vkGetInstanceProcAddr,
      .vkGetDeviceProcAddr = vkGetDeviceProcAddr,
      .vkCreateImage = vkCreateImage,
  };
  VmaAllocatorCreateInfo allocatorCI{
      .flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT,
      .physicalDevice = mPhysicalDevice,
      .device = mDevice,
      .pVulkanFunctions = &vkFunctions,
      .instance = mContext.getInstance(),
  };
  checkResult(vmaCreateAllocator(&allocatorCI, &mAllocator));
  assert(mAllocator);
}

void Vk1Device::destroy() {
  if (mDevice == VK_NULL_HANDLE) {
    return;
  }
  mSwapchain.destroy();
  vmaDestroyAllocator(mAllocator);
  vkDestroyDevice(mDevice, 0);
  destroySurface();

  mQueueInfo = {};
  mInfo = {};
  mDevice = VK_NULL_HANDLE;
  mPhysicalDevice = VK_NULL_HANDLE;
}

void Vk1Device::pickPhysicalDevice() {
  auto gpus = mContext.enumeratePhysicalDevices();
  assert(!gpus.empty());
  auto checkPhysicalDeviceQueueFamlySupport = [](VkPhysicalDevice physicalDevice, VkQueueFlags supportFlag) {
    uint32_t qfCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &qfCount, nullptr);
    assert(qfCount > 0);
    std::vector<VkQueueFamilyProperties> qfprops{qfCount};
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &qfCount, qfprops.data());
    for (int i = 0; i < qfprops.size(); ++i) {
      if (i == VK_QUEUE_FAMILY_IGNORED || !supportPresentation(physicalDevice, i)) {
        continue;
      }
      if ((qfprops[i].queueFlags & supportFlag) != 0) {
        return std::make_pair(true, i);
      }
    }
    return std::make_pair(false, -1);
  };
  for (int i = 0; i < gpus.size(); ++i) {
    auto& eachGpu = gpus[i];
    // prefer discrete gpu
    if (eachGpu.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
      if (auto [support, familyIndex] =
              checkPhysicalDeviceQueueFamlySupport(eachGpu.physicalDevice, VK_QUEUE_GRAPHICS_BIT);
          support) {
        mPhysicalDevice = eachGpu.physicalDevice;
        mQueueInfo.graphicsQueueFamilyIndex = familyIndex;
        mQueueInfo.presentQueueFamilyIndex = familyIndex;
        mInfo.physicalDeviceIndex = i;
        return;
      }
    }
    // if no discrete gpu, choose first supported physical device
    if (auto [support, familyIndex] =
            checkPhysicalDeviceQueueFamlySupport(eachGpu.physicalDevice, VK_QUEUE_GRAPHICS_BIT);
        support) {
      mPhysicalDevice = eachGpu.physicalDevice;
      mQueueInfo.graphicsQueueFamilyIndex = familyIndex;
      mQueueInfo.presentQueueFamilyIndex = familyIndex;
      mInfo.physicalDeviceIndex = i;
      return;
    }
  }
  assert(mPhysicalDevice != VK_NULL_HANDLE);
}

void Vk1Device::createSurface(void* nativeWindowHandle) {
  if (mSurface) {
    return;
  }
#ifdef _WIN32
  VkWin32SurfaceCreateInfoKHR createInfo{
      .sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR,
      .hinstance = GetModuleHandle(0),
      .hwnd = (HWND)nativeWindowHandle,
  };
  checkResult(vkCreateWin32SurfaceKHR(mContext.getInstance(), &createInfo, nullptr, &mSurface));
  assert(mSurface);
#else
#error "platform not supported!"
#endif
}

void Vk1Device::destroySurface() {
  if (mSurface) {
    vkDestroySurfaceKHR(mContext.getInstance(), mSurface, 0);
  }
  mSurface = 0;
}

void Vk1Device::createSwapchain(void* nativeWindowHandle, uint32_t width, uint32_t height) {
  createSurface(nativeWindowHandle);
  mSwapchain.create(width, height);
}
void Vk1Device::destroySwapchain() { mSwapchain.destroy(); }

VkSemaphore Vk1Device::createSemaphore() {
  VkSemaphoreCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
  };
  VkSemaphore semaphore = 0;
  vkCreateSemaphore(mDevice, &createInfo, nullptr, &semaphore);
  assert(semaphore);
  return semaphore;
}

void Vk1Device::destroySemaphore(VkSemaphore semaphore) {
  if (semaphore) {
    vkDestroySemaphore(mDevice, semaphore, 0);
  }
}

VkFence Vk1Device::createFence() {
  VkFenceCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
      .flags = VK_FENCE_CREATE_SIGNALED_BIT,
  };
  VkFence fence = 0;
  vkCreateFence(mDevice, &createInfo, 0, &fence);
  assert(fence);

  return fence;
}
void Vk1Device::destroyFence(VkFence fence) {
  if (fence) {
    vkDestroyFence(mDevice, fence, 0);
  }
}

VkCommandPool Vk1Device::createCommandPool(bool resetCmdBuffer) {
  VkCommandPoolCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .queueFamilyIndex = mQueueInfo.graphicsQueueFamilyIndex,
  };
  createInfo.flags = resetCmdBuffer ? VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT : 0;
  VkCommandPool commandPool = 0;
  vkCreateCommandPool(mDevice, &createInfo, 0, &commandPool);
  assert(commandPool);
  return commandPool;
}

void Vk1Device::destroyCommandPool(VkCommandPool pool) {
  if (pool) {
    vkDestroyCommandPool(mDevice, pool, 0);
  }
}

VkRenderPass Vk1Device::createRenderPass() {
  VkAttachmentReference attachment{
      .attachment = 0,
      .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
  };
  VkAttachmentDescription attachmentDesc{
      .format = mSwapchain.getInfo().format,
      .samples = VK_SAMPLE_COUNT_1_BIT,
      .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
      .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
      .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
      .finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
  };
  VkSubpassDescription subpass{
      .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
      .colorAttachmentCount = 1,
      .pColorAttachments = &attachment,
  };
  VkRenderPassCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
      .attachmentCount = 1,
      .pAttachments = &attachmentDesc,
      .subpassCount = 1,
      .pSubpasses = &subpass,
  };

  VkRenderPass renderpass = 0;
  vkCreateRenderPass(mDevice, &createInfo, 0, &renderpass);
  assert(renderpass);
  return renderpass;
}

void Vk1Device::destroyRenderPass(VkRenderPass renderpass) {
  if (renderpass) {
    vkDestroyRenderPass(mDevice, renderpass, 0);
  }
}

std::vector<VkFramebuffer> Vk1Device::createFramebuffers(VkRenderPass renderpass) {
  auto swapchainInfo = mSwapchain.getInfo();
  std::vector<VkFramebuffer> framebuffers{swapchainInfo.images.size()};
  for (size_t i = 0; i < framebuffers.size(); ++i) {
    framebuffers[i] = createFramebuffer(renderpass, swapchainInfo.imageViews[i], swapchainInfo.extent.width,
                                        swapchainInfo.extent.height);
  }
  return framebuffers;
}

VkFramebuffer Vk1Device::createFramebuffer(VkRenderPass renderpass, VkImageView imageView, uint32_t width,
                                           uint32_t height) {
  VkFramebufferCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
      .renderPass = renderpass,
      .attachmentCount = 1,
      .pAttachments = &imageView,
      .width = width,
      .height = height,
      .layers = 1,
  };
  VkFramebuffer frameBuffer = 0;
  vkCreateFramebuffer(mDevice, &createInfo, 0, &frameBuffer);
  assert(frameBuffer);
  return frameBuffer;
}

void Vk1Device::destroyFramebuffer(VkFramebuffer framebuffer) {
  if (framebuffer) {
    vkDestroyFramebuffer(mDevice, framebuffer, 0);
  }
}

void Vk1Device::destroyPipeline(VkPipeline pipeline) {
  if (pipeline) {
    vkDestroyPipeline(mDevice, pipeline, 0);
  }
}

VkPipelineLayout Vk1Device::createPipelineLayout(VkDescriptorSetLayout setLayout) {
  VkPipelineLayoutCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
      .setLayoutCount = 1,
      .pSetLayouts = &setLayout,
  };
  VkPipelineLayout layout = 0;
  vkCreatePipelineLayout(mDevice, &createInfo, 0, &layout);
  return layout;
}

void Vk1Device::destroyPipelineLayout(VkPipelineLayout layout) {
  if (layout) {
    vkDestroyPipelineLayout(mDevice, layout, 0);
  }
}

void Vk1Device::waitFences(VkFence fence) { vkWaitForFences(mDevice, 1, &fence, VK_TRUE, UINT64_MAX); }
void Vk1Device::resetFences(VkFence fence) { vkResetFences(mDevice, 1, &fence); }
uint32_t Vk1Device::acquireNextImage(VkSemaphore semaphore) { return mSwapchain.acquireNextImage(semaphore); }
void Vk1Device::present(uint32_t imageIndex, VkSemaphore waitSemaphore) {
  mSwapchain.present(imageIndex, waitSemaphore);
}

Vk1Image Vk1Device::createImage(VkFormat format, uint32_t width, uint32_t height, VkImageUsageFlags usageFlags) {
  VkImageCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
      .imageType = VK_IMAGE_TYPE_2D,
      .format = format,
      .extent =
          {
              .width = width,
              .height = height,
              .depth = 1,
          },
      .mipLevels = 1,
      .arrayLayers = 1,
      .samples = VK_SAMPLE_COUNT_1_BIT,
      .tiling = VK_IMAGE_TILING_OPTIMAL,
      .usage = usageFlags,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
      .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
  };
  VmaAllocationCreateInfo allocCI{
      .flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT,
      .usage = VMA_MEMORY_USAGE_AUTO,
  };
  Vk1Image image;
  checkResult(
      vmaCreateImage(mAllocator, &createInfo, &allocCI, &image.handle, &image.allocation, &image.allocationInfo));
  assert(image.handle);
  return image;
}

void Vk1Device::destroyImage(Vk1Image& image) {
  if (image.handle) {
    vmaDestroyImage(mAllocator, image.handle, image.allocation);
  }

  image = {};
}

Vk1ImageView Vk1Device::createImageView(const Vk1Image& vk1Image, VkFormat format,
                                        VkImageSubresourceRange subResourceRange) {
  VkImageViewCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
      .image = vk1Image.handle,
      .viewType = VK_IMAGE_VIEW_TYPE_2D,
      .format = format,
      .subresourceRange = subResourceRange,
  };
  Vk1ImageView imageView{
      .image = &vk1Image,
  };
  checkResult(vkCreateImageView(mDevice, &createInfo, 0, &imageView.imageView));
  assert(imageView.imageView);
  return imageView;
}

VkImageView Vk1Device::createImageView(VkImage image, VkFormat format, VkImageSubresourceRange subResourceRange) {
  VkImageViewCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
      .image = image,
      .viewType = VK_IMAGE_VIEW_TYPE_2D,
      .format = format,
      .subresourceRange = subResourceRange,
  };
  VkImageView imageView = 0;
  checkResult(vkCreateImageView(mDevice, &createInfo, 0, &imageView));
  assert(imageView);
  return imageView;
}

void Vk1Device::destroyImageView(Vk1ImageView& imageView) {
  if (imageView.imageView) {
    vkDestroyImageView(mDevice, imageView.imageView, 0);
  }

  imageView = {};
}

void Vk1Device::destroyImageView(VkImageView imageView) {
  if (imageView) {
    vkDestroyImageView(mDevice, imageView, 0);
  }
}

Vk1Buffer Vk1Device::createBuffer(uint64_t dataSize, VkBufferUsageFlags usage, VmaAllocationCreateFlags allocCreateFlag,
                                  VmaMemoryUsage memUsage) {
  VkBufferCreateInfo bufferCreateInfo{
      .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size = dataSize,
      .usage = usage,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
  };
  VmaAllocationCreateInfo allocInfo{
      .flags = allocCreateFlag,
      .usage = memUsage,
  };
  Vk1Buffer vk1Buffer;
  checkResult(vmaCreateBuffer(mAllocator, &bufferCreateInfo, &allocInfo, &vk1Buffer.handle, &vk1Buffer.allocation,
                              &vk1Buffer.allocationInfo));
  assert(vk1Buffer.handle);

  if (usage == VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) {
    VkBufferDeviceAddressInfo bufferBdaInfo{
        .sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
        .buffer = vk1Buffer.handle,
    };
    // able to access the buffer in shader
    vk1Buffer.deviceAddress = vkGetBufferDeviceAddress(mDevice, &bufferBdaInfo);
  }

  return vk1Buffer;
}

void Vk1Device::destroyBuffer(Vk1Buffer& buffer) {
  if (buffer.handle) {
    vmaDestroyBuffer(mAllocator, buffer.handle, buffer.allocation);
  }
  buffer = {};
}

VkDescriptorSetLayout Vk1Device::createDescriptorSetLayout() {
  std::array<VkDescriptorSetLayoutBinding, 2> bindings;
  bindings[0] = {
      .binding = 0,  // binding index start from
      .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
      .descriptorCount = 1,
      .stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
  };
  bindings[1] = {
      .binding = 1,
      .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
      .descriptorCount = 1,
      .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
  };
  VkDescriptorSetLayoutCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
      .bindingCount = bindings.size(),
      .pBindings = bindings.data(),
  };
  VkDescriptorSetLayout setLayout = 0;
  vkCreateDescriptorSetLayout(mDevice, &createInfo, 0, &setLayout);
  assert(setLayout);
  return setLayout;
}

VkDescriptorPool Vk1Device::createDescriptorPool() {
  std::array<VkDescriptorPoolSize, 2> poolSizes;
  poolSizes[0] = {
      .type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
      .descriptorCount = 2,
  };
  poolSizes[1] = {
      .type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
      .descriptorCount = 2,
  };
  VkDescriptorPoolCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
      .maxSets = 2,
      .poolSizeCount = poolSizes.size(),
      .pPoolSizes = poolSizes.data(),
  };
  VkDescriptorPool desPool = 0;
  vkCreateDescriptorPool(mDevice, &createInfo, 0, &desPool);
  assert(desPool);
  return desPool;
}

void Vk1Device::addImageBarrier(const Vk1Image& image, VkCommandBuffer cmdBuffer, const ImageState& oldState,
                                const ImageState& newState, uint32_t baseMipLevel, uint32_t mipLevelCount,
                                bool isDepth) {
  VkImageMemoryBarrier2 barrier{
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
      .srcStageMask = helper::getBarrierStage(oldState.accessMask),
      .srcAccessMask = oldState.accessMask,
      .dstStageMask = helper::getBarrierStage(newState.accessMask),
      .dstAccessMask = newState.accessMask,
      .oldLayout = oldState.imageLayout,
      .newLayout = newState.imageLayout,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .image = image.handle,
      .subresourceRange =
          {
              .baseMipLevel = baseMipLevel,
              .levelCount = mipLevelCount,
              .baseArrayLayer = 0,
              .layerCount = 1,
          },
  };
  barrier.subresourceRange.aspectMask = isDepth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;

  VkDependencyInfo depInfo{
      .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
      .imageMemoryBarrierCount = 1,
      .pImageMemoryBarriers = &barrier,
  };
  vkCmdPipelineBarrier2(cmdBuffer, &depInfo);
}

void Vk1Device::initDeviceInfo() {
  uint32_t extCount = 0;
  checkResult(vkEnumerateDeviceExtensionProperties(mPhysicalDevice, nullptr, &extCount, nullptr));
  assert(extCount > 0);
  std::vector<VkExtensionProperties> exts(extCount);
  checkResult(vkEnumerateDeviceExtensionProperties(mPhysicalDevice, nullptr, &extCount, exts.data()));

  auto& requestExts = mContext.getConfig().deviceExtensions;

  for (const auto& ext : requestExts) {
    if (!enableExt(ext.first, exts)) {
      assert(ext.second == RequestMode::Optional);
    }
  }
}

bool Vk1Device::enableExt(const std::string& requestExt, const std::vector<VkExtensionProperties>& availableExts) {
  bool isAvailable = std::ranges::any_of(
      availableExts, [&requestExt](const auto& availableExt) { return requestExt == availableExt.extensionName; });
  if (isAvailable) {
    bool isEnabled = std::ranges::any_of(mInfo.enabledExtensions,
                                         [&requestExt](auto const& enabledExt) { return requestExt == enabledExt; });
    if (!isEnabled) {
      mInfo.enabledExtensions.emplace_back(requestExt.c_str());
    }
  }
  return isAvailable;
}
}  // namespace vk1