#include "just/render/vulkan_context.hpp"
#include "just/core/log.hpp"

#include <cstdio>
#include <cstring>
#include <vector>

namespace just {

namespace {

void check_vk_result(VkResult err) {
    if (err == VK_SUCCESS) return;
    std::fprintf(stderr, "[Vulkan] Error: VkResult = %d\n", static_cast<int>(err));
}

bool is_extension_available(const std::vector<VkExtensionProperties>& props, const char* name) {
    for (const auto& p : props) {
        if (std::strcmp(p.extensionName, name) == 0) {
            return true;
        }
    }
    return false;
}

} // namespace

VulkanContext::~VulkanContext() {
    shutdown();
}

bool VulkanContext::init(SDL_Window* window) {
    window_ = window;

    // 1. Instance
    Uint32 sdl_ext_count = 0;
    const char* const* sdl_exts = SDL_Vulkan_GetInstanceExtensions(&sdl_ext_count);
    std::vector<const char*> extensions(sdl_exts, sdl_exts + sdl_ext_count);

    uint32_t avail_ext_count = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &avail_ext_count, nullptr);
    std::vector<VkExtensionProperties> avail_exts(avail_ext_count);
    vkEnumerateInstanceExtensionProperties(nullptr, &avail_ext_count, avail_exts.data());

    VkApplicationInfo app_info{};
    app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app_info.pApplicationName = "JustStudio";
    app_info.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    app_info.pEngineName = "JustEngine";
    app_info.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    app_info.apiVersion = VK_API_VERSION_1_2;

    VkInstanceCreateInfo inst_ci{};
    inst_ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    inst_ci.pApplicationInfo = &app_info;
#ifdef VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME
    if (is_extension_available(avail_exts, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME)) {
        extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
        inst_ci.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    }
#endif
    inst_ci.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    inst_ci.ppEnabledExtensionNames = extensions.data();

    if (vkCreateInstance(&inst_ci, nullptr, &instance_) != VK_SUCCESS) {
        ConsoleLog::instance().error("Failed to create Vulkan instance.");
        return false;
    }

    // 2. Surface
    if (!SDL_Vulkan_CreateSurface(window_, instance_, nullptr, &surface_)) {
        ConsoleLog::instance().error(std::string("SDL_Vulkan_CreateSurface failed: ") + SDL_GetError());
        return false;
    }

    // 3. Physical device (prefer discrete GPU, else integrated, else any)
    uint32_t gpu_count = 0;
    vkEnumeratePhysicalDevices(instance_, &gpu_count, nullptr);
    if (gpu_count == 0) {
        ConsoleLog::instance().error("No Vulkan-capable physical devices found.");
        return false;
    }
    std::vector<VkPhysicalDevice> gpus(gpu_count);
    vkEnumeratePhysicalDevices(instance_, &gpu_count, gpus.data());

    physical_device_ = gpus[0];
    for (VkPhysicalDevice gpu : gpus) {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(gpu, &props);
        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
            physical_device_ = gpu;
            break;
        }
    }

    VkPhysicalDeviceProperties chosen_props{};
    vkGetPhysicalDeviceProperties(physical_device_, &chosen_props);
    ConsoleLog::instance().info(std::string("Vulkan GPU: ") + chosen_props.deviceName);

    // 4. Graphics + Present queue family
    uint32_t qf_count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical_device_, &qf_count, nullptr);
    std::vector<VkQueueFamilyProperties> qf_props(qf_count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical_device_, &qf_count, qf_props.data());

    for (uint32_t i = 0; i < qf_count; ++i) {
        VkBool32 present_ok = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(physical_device_, i, surface_, &present_ok);
        if ((qf_props[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present_ok) {
            queue_family_ = i;
            break;
        }
    }
    if (queue_family_ == UINT32_MAX) {
        ConsoleLog::instance().error("No suitable Vulkan graphics+present queue family found.");
        return false;
    }

    // 5. Logical device
    std::vector<const char*> dev_exts = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    uint32_t dev_ext_count = 0;
    vkEnumerateDeviceExtensionProperties(physical_device_, nullptr, &dev_ext_count, nullptr);
    std::vector<VkExtensionProperties> avail_dev_exts(dev_ext_count);
    vkEnumerateDeviceExtensionProperties(physical_device_, nullptr, &dev_ext_count, avail_dev_exts.data());
#ifdef VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME
    if (is_extension_available(avail_dev_exts, VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME)) {
        dev_exts.push_back(VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME);
    }
#endif

    float queue_priority = 1.0f;
    VkDeviceQueueCreateInfo queue_ci{};
    queue_ci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue_ci.queueFamilyIndex = queue_family_;
    queue_ci.queueCount = 1;
    queue_ci.pQueuePriorities = &queue_priority;

    VkDeviceCreateInfo dev_ci{};
    dev_ci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dev_ci.queueCreateInfoCount = 1;
    dev_ci.pQueueCreateInfos = &queue_ci;
    dev_ci.enabledExtensionCount = static_cast<uint32_t>(dev_exts.size());
    dev_ci.ppEnabledExtensionNames = dev_exts.data();

    if (vkCreateDevice(physical_device_, &dev_ci, nullptr, &device_) != VK_SUCCESS) {
        ConsoleLog::instance().error("Failed to create Vulkan logical device.");
        return false;
    }
    vkGetDeviceQueue(device_, queue_family_, 0, &queue_);

    // 6. Descriptor pool for ImGui + viewport textures
    VkDescriptorPoolSize pool_sizes[] = {
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 100 },
    };
    VkDescriptorPoolCreateInfo pool_ci{};
    pool_ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_ci.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    pool_ci.maxSets = 100;
    pool_ci.poolSizeCount = 1;
    pool_ci.pPoolSizes = pool_sizes;
    if (vkCreateDescriptorPool(device_, &pool_ci, nullptr, &descriptor_pool_) != VK_SUCCESS) {
        ConsoleLog::instance().error("Failed to create Vulkan descriptor pool.");
        return false;
    }

    // 7. Swapchain & Main Window Data
    main_window_data_.Surface = surface_;
    const VkFormat request_formats[] = {
        VK_FORMAT_B8G8R8A8_UNORM,
        VK_FORMAT_R8G8B8A8_UNORM,
        VK_FORMAT_B8G8R8_UNORM,
        VK_FORMAT_R8G8B8_UNORM,
    };
    main_window_data_.SurfaceFormat = ImGui_ImplVulkanH_SelectSurfaceFormat(
        physical_device_,
        surface_,
        request_formats,
        4,
        VK_COLORSPACE_SRGB_NONLINEAR_KHR
    );

    VkPresentModeKHR present_modes[] = { VK_PRESENT_MODE_FIFO_KHR };
    main_window_data_.PresentMode = ImGui_ImplVulkanH_SelectPresentMode(
        physical_device_,
        surface_,
        present_modes,
        1
    );

    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window_, &w, &h);
    if (w <= 0) w = 1280;
    if (h <= 0) h = 720;

    ImGui_ImplVulkanH_CreateOrResizeWindow(
        instance_,
        physical_device_,
        device_,
        &main_window_data_,
        queue_family_,
        nullptr,
        w,
        h,
        min_image_count_,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT
    );

    initialized_ = true;
    return true;
}

void VulkanContext::shutdown() {
    if (!initialized_) {
        return;
    }
    wait_idle();

    ImGui_ImplVulkanH_DestroyWindow(instance_, device_, &main_window_data_, nullptr);

    if (descriptor_pool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_, descriptor_pool_, nullptr);
        descriptor_pool_ = VK_NULL_HANDLE;
    }
    if (device_ != VK_NULL_HANDLE) {
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE;
    }
    if (instance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
    }
    initialized_ = false;
}

void VulkanContext::wait_idle() const {
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
    }
}

void VulkanContext::handle_resize(int width, int height) {
    if (width <= 0 || height <= 0) {
        return;
    }
    swapchain_rebuild_ = true;
}

bool VulkanContext::begin_frame(VkCommandBuffer& out_cmd, uint32_t& out_image_index) {
    if (swapchain_rebuild_) {
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window_, &w, &h);
        if (w > 0 && h > 0) {
            ImGui_ImplVulkan_SetMinImageCount(min_image_count_);
            ImGui_ImplVulkanH_CreateOrResizeWindow(
                instance_,
                physical_device_,
                device_,
                &main_window_data_,
                queue_family_,
                nullptr,
                w,
                h,
                min_image_count_,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT
            );
            main_window_data_.FrameIndex = 0;
            swapchain_rebuild_ = false;
        } else {
            return false;
        }
    }

    ImGui_ImplVulkanH_Window* wd = &main_window_data_;
    VkSemaphore image_acquired = wd->FrameSemaphores[wd->SemaphoreIndex].ImageAcquiredSemaphore;

    VkResult err = vkAcquireNextImageKHR(
        device_, wd->Swapchain, UINT64_MAX, image_acquired, VK_NULL_HANDLE, &wd->FrameIndex
    );
    if (err == VK_ERROR_OUT_OF_DATE_KHR || err == VK_SUBOPTIMAL_KHR) {
        swapchain_rebuild_ = true;
        return false;
    }
    check_vk_result(err);

    ImGui_ImplVulkanH_Frame* fd = &wd->Frames[wd->FrameIndex];
    check_vk_result(vkWaitForFences(device_, 1, &fd->Fence, VK_TRUE, UINT64_MAX));
    check_vk_result(vkResetFences(device_, 1, &fd->Fence));
    check_vk_result(vkResetCommandPool(device_, fd->CommandPool, 0));

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags |= VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check_vk_result(vkBeginCommandBuffer(fd->CommandBuffer, &begin_info));

    out_cmd = fd->CommandBuffer;
    out_image_index = wd->FrameIndex;
    return true;
}

void VulkanContext::end_frame_and_present(VkCommandBuffer cmd, uint32_t image_index, ImDrawData* draw_data) {
    ImGui_ImplVulkanH_Window* wd = &main_window_data_;
    ImGui_ImplVulkanH_Frame* fd = &wd->Frames[image_index];

    VkRenderPassBeginInfo rp_info{};
    rp_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rp_info.renderPass = wd->RenderPass;
    rp_info.framebuffer = fd->Framebuffer;
    rp_info.renderArea.extent.width = static_cast<uint32_t>(wd->Width);
    rp_info.renderArea.extent.height = static_cast<uint32_t>(wd->Height);
    VkClearValue clear_val{};
    clear_val.color = {{0.09f, 0.10f, 0.13f, 1.0f}};
    rp_info.clearValueCount = 1;
    rp_info.pClearValues = &clear_val;

    vkCmdBeginRenderPass(cmd, &rp_info, VK_SUBPASS_CONTENTS_INLINE);
    ImGui_ImplVulkan_RenderDrawData(draw_data, cmd);
    vkCmdEndRenderPass(cmd);

    check_vk_result(vkEndCommandBuffer(cmd));

    VkSemaphore image_acquired = wd->FrameSemaphores[wd->SemaphoreIndex].ImageAcquiredSemaphore;
    VkSemaphore render_complete = wd->FrameSemaphores[wd->SemaphoreIndex].RenderCompleteSemaphore;
    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &image_acquired;
    submit.pWaitDstStageMask = &wait_stage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &render_complete;

    check_vk_result(vkQueueSubmit(queue_, 1, &submit, fd->Fence));

    VkPresentInfoKHR present{};
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &render_complete;
    present.swapchainCount = 1;
    present.pSwapchains = &wd->Swapchain;
    present.pImageIndices = &image_index;

    VkResult err = vkQueuePresentKHR(queue_, &present);
    if (err == VK_ERROR_OUT_OF_DATE_KHR || err == VK_SUBOPTIMAL_KHR) {
        swapchain_rebuild_ = true;
    } else {
        check_vk_result(err);
    }

    wd->SemaphoreIndex = (wd->SemaphoreIndex + 1) % wd->SemaphoreCount;
}

uint32_t VulkanContext::find_memory_type(uint32_t type_filter, VkMemoryPropertyFlags props) const {
    VkPhysicalDeviceMemoryProperties mem_props{};
    vkGetPhysicalDeviceMemoryProperties(physical_device_, &mem_props);
    for (uint32_t i = 0; i < mem_props.memoryTypeCount; ++i) {
        if ((type_filter & (1u << i)) && (mem_props.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    return 0;
}

} // namespace just
