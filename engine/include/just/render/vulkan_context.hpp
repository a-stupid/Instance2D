#pragma once

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>
#include <imgui_impl_vulkan.h>

#include <cstdint>

namespace just {

class VulkanContext {
public:
    VulkanContext() = default;
    ~VulkanContext();

    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    bool init(SDL_Window* window);
    void shutdown();

    void handle_resize(int width, int height);
    bool begin_frame(VkCommandBuffer& out_cmd, uint32_t& out_image_index);
    void end_frame_and_present(VkCommandBuffer cmd, uint32_t image_index, ImDrawData* draw_data);

    void wait_idle() const;

    uint32_t find_memory_type(uint32_t type_filter, VkMemoryPropertyFlags props) const;

    VkInstance instance() const { return instance_; }
    VkPhysicalDevice physical_device() const { return physical_device_; }
    VkDevice device() const { return device_; }
    uint32_t queue_family() const { return queue_family_; }
    VkQueue queue() const { return queue_; }
    VkDescriptorPool descriptor_pool() const { return descriptor_pool_; }
    ImGui_ImplVulkanH_Window* main_window_data() { return &main_window_data_; }
    uint32_t min_image_count() const { return min_image_count_; }

private:
    SDL_Window* window_ = nullptr;
    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    uint32_t queue_family_ = UINT32_MAX;
    VkQueue queue_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptor_pool_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;

    ImGui_ImplVulkanH_Window main_window_data_{};
    uint32_t min_image_count_ = 2;
    bool swapchain_rebuild_ = false;
    bool initialized_ = false;
};

} // namespace just
