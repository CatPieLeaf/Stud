/* SPDX-License-Identifier: MIT */

// Stud's: real and generated frames per second, over the game.

#pragma once

#include "layer.hpp"

#include <vulkan/vulkan.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace openfg_layer {

/// The pixels of `text` on black, `scale` pixels to a font pixel: 1 is ink.
struct OverlayText {
    uint32_t width{};
    uint32_t height{};
    std::vector<uint8_t> ink;
};
OverlayText drawOverlayText(const std::string& text, uint32_t scale);

class Overlay {
public:
    /// OPENFG_OVERLAY=1.
    static bool wanted();

    /// Counts a real frame and the ones generated before it. Call with none of
    /// the overlay's commands still running: once a second it redraws the text.
    void frame(const LayerDeviceFns& fns, uint32_t generated,
               VkFormat format, VkExtent2D extent);

    [[nodiscard]] bool visible() const { return m_text.width > 0; }

    /// `image` is in TRANSFER_DST_OPTIMAL.
    void record(VkCommandBuffer cmd, VkImage image) const;

    void destroy(const LayerDeviceFns& fns);

private:
    bool create(const LayerDeviceFns& fns, VkDeviceSize size);

    VkBuffer m_buffer{};
    VkDeviceMemory m_memory{};
    VkDeviceSize m_size{};
    void* m_pixels{};
    PFN_vkCmdCopyBufferToImage m_copy{};
    OverlayText m_text;
    VkExtent2D m_extent{};
    uint32_t m_margin{};
    uint32_t m_real{};
    uint32_t m_generated{};
    std::chrono::steady_clock::time_point m_since{};
};

} // namespace openfg_layer
