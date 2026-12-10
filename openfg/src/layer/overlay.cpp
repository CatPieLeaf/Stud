/* SPDX-License-Identifier: MIT */

#include "overlay.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace openfg_layer {

namespace {

    constexpr uint32_t kGlyphWidth = 5;
    constexpr uint32_t kGlyphHeight = 7;
    constexpr uint32_t kPadding = 2;

    struct Glyph {
        char character;
        std::array<uint8_t, kGlyphHeight> rows;
    };

    // Only what the overlay says.
    constexpr Glyph kGlyphs[] = {
        {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
        {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
        {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}},
        {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
        {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
        {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
        {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
        {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
        {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
        {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
        {'+', {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}},
        {'=', {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00}},
        {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
        {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
        {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}},
        {'p', {0x00, 0x00, 0x1E, 0x11, 0x1E, 0x10, 0x10}},
        {'e', {0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E}},
        {'n', {0x00, 0x00, 0x16, 0x19, 0x11, 0x11, 0x11}},
        {'r', {0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10}},
        {'a', {0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F}},
        {'l', {0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}},
        {'g', {0x00, 0x00, 0x0F, 0x11, 0x0F, 0x01, 0x0E}},
        {'t', {0x08, 0x08, 0x1C, 0x08, 0x08, 0x09, 0x06}},
        {'d', {0x01, 0x01, 0x0D, 0x13, 0x11, 0x13, 0x0D}},
    };

    /// Opaque black or white as one texel of `format`. Empty when unknown.
    std::vector<uint8_t> texel(VkFormat format, bool white) {
        std::vector<uint8_t> bytes;
        const auto put = [&bytes](auto value) {
            bytes.resize(sizeof(value));
            std::memcpy(bytes.data(), &value, sizeof(value));
        };
        switch (format) {
            case VK_FORMAT_R8G8B8A8_UNORM:
            case VK_FORMAT_R8G8B8A8_SRGB:
            case VK_FORMAT_B8G8R8A8_UNORM:
            case VK_FORMAT_B8G8R8A8_SRGB:
                put(white ? uint32_t{0xFFFFFFFF} : uint32_t{0xFF000000});
                break;
            case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
            case VK_FORMAT_A2R10G10B10_UNORM_PACK32:
                put(white ? uint32_t{0xFFFFFFFF} : uint32_t{0xC0000000});
                break;
            case VK_FORMAT_R16G16B16A16_SFLOAT:
                // Half-float 1.0 is 0x3C00.
                put(white ? uint64_t{0x3C003C003C003C00} : uint64_t{0x3C00000000000000});
                break;
            default:
                break;
        }
        return bytes;
    }

} // namespace

OverlayText drawOverlayText(const std::string& text, uint32_t scale) {
    OverlayText out;
    const auto count = static_cast<uint32_t>(text.size());
    out.width = (count * (kGlyphWidth + 1) - 1 + 2 * kPadding) * scale;
    out.height = (kGlyphHeight + 2 * kPadding) * scale;
    out.ink.assign(static_cast<size_t>(out.width) * out.height, 0);
    for (uint32_t i = 0; i < count; i++) {
        const auto glyph = std::find_if(std::begin(kGlyphs), std::end(kGlyphs),
            [&](const Glyph& g) { return g.character == text[i]; });
        if (glyph == std::end(kGlyphs))
            continue;
        for (uint32_t y = 0; y < kGlyphHeight * scale; y++) {
            for (uint32_t x = 0; x < kGlyphWidth * scale; x++) {
                if (!(glyph->rows[y / scale] >> (kGlyphWidth - 1 - x / scale) & 1))
                    continue;
                const size_t column = (kPadding + i * (kGlyphWidth + 1)) * scale + x;
                const size_t row = kPadding * scale + y;
                out.ink[row * out.width + column] = 1;
            }
        }
    }
    return out;
}

bool Overlay::wanted() {
    static const bool value = [] {
        const char* text = std::getenv("OPENFG_OVERLAY");
        return text && std::strcmp(text, "1") == 0;
    }();
    return value;
}

bool Overlay::create(const LayerDeviceFns& fns, VkDeviceSize size) {
    if (m_size >= size)
        return true;
    destroy(fns);
    const auto get = [&fns](const char* name) { return fns.gdpa(fns.device, name); };
    const auto createBuffer = reinterpret_cast<PFN_vkCreateBuffer>(get("vkCreateBuffer"));
    const auto requirementsOf = reinterpret_cast<PFN_vkGetBufferMemoryRequirements>(
        get("vkGetBufferMemoryRequirements"));
    const auto bind = reinterpret_cast<PFN_vkBindBufferMemory>(get("vkBindBufferMemory"));
    const auto map = reinterpret_cast<PFN_vkMapMemory>(get("vkMapMemory"));
    m_copy = reinterpret_cast<PFN_vkCmdCopyBufferToImage>(get("vkCmdCopyBufferToImage"));
    if (!createBuffer || !requirementsOf || !bind || !map || !m_copy)
        return false;

    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = size;
    info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (createBuffer(fns.device, &info, nullptr, &m_buffer) != VK_SUCCESS)
        return false;
    VkMemoryRequirements requirements{};
    requirementsOf(fns.device, m_buffer, &requirements);

    VkPhysicalDeviceMemoryProperties memory{};
    fns.getPhysDevMemoryProperties(fns.physdev, &memory);
    constexpr VkMemoryPropertyFlags wantedFlags =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    VkMemoryAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate.allocationSize = requirements.size;
    allocate.memoryTypeIndex = UINT32_MAX;
    for (uint32_t i = 0; i < memory.memoryTypeCount; i++) {
        if ((requirements.memoryTypeBits & (1u << i)) &&
            (memory.memoryTypes[i].propertyFlags & wantedFlags) == wantedFlags) {
            allocate.memoryTypeIndex = i;
            break;
        }
    }
    if (allocate.memoryTypeIndex == UINT32_MAX ||
        fns.allocateMemory(fns.device, &allocate, nullptr, &m_memory) != VK_SUCCESS ||
        bind(fns.device, m_buffer, m_memory, 0) != VK_SUCCESS ||
        map(fns.device, m_memory, 0, VK_WHOLE_SIZE, 0, &m_pixels) != VK_SUCCESS) {
        destroy(fns);
        return false;
    }
    m_size = size;
    return true;
}

void Overlay::frame(
    const LayerDeviceFns& fns,
    uint32_t generated,
    VkFormat format,
    VkExtent2D extent
) {
    if (!wanted())
        return;
    const auto now = std::chrono::steady_clock::now();
    if (m_since == std::chrono::steady_clock::time_point{})
        m_since = now;
    const double elapsed = std::chrono::duration<double>(now - m_since).count();
    if (elapsed >= 1.0) {
        const auto real = std::lround(m_real / elapsed);
        const auto made = std::lround(m_generated / elapsed);
        m_real = 0;
        m_generated = 0;
        m_since = now;

        m_text = {};
        const uint32_t scale = std::max(2u, extent.height / 360u);
        auto text = drawOverlayText("OpenFG  " + std::to_string(real) + " real + " +
            std::to_string(made) + " generated = " + std::to_string(real + made), scale);
        m_margin = kGlyphHeight * scale;
        const auto black = texel(format, false);
        const auto white = texel(format, true);
        const size_t size = text.ink.size() * black.size();
        if (size > 0 && text.width + m_margin <= extent.width &&
            text.height + m_margin <= extent.height && create(fns, size)) {
            std::vector<uint8_t> pixels(size);
            for (size_t i = 0; i < text.ink.size(); i++) {
                const auto& from = text.ink[i] ? white : black;
                std::memcpy(pixels.data() + i * from.size(), from.data(), from.size());
            }
            std::memcpy(m_pixels, pixels.data(), size);
            m_text = std::move(text);
            m_extent = extent;
        }
    }
    m_real++;
    m_generated += generated;
}

void Overlay::record(VkCommandBuffer cmd, VkImage image) const {
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    // Bottom left, where Roblox has nothing of its own.
    region.imageOffset = {static_cast<int32_t>(m_margin),
        static_cast<int32_t>(m_extent.height - m_margin - m_text.height), 0};
    region.imageExtent = {m_text.width, m_text.height, 1};
    m_copy(cmd, m_buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
}

void Overlay::destroy(const LayerDeviceFns& fns) {
    if (m_buffer) {
        reinterpret_cast<PFN_vkDestroyBuffer>(
            fns.gdpa(fns.device, "vkDestroyBuffer"))(fns.device, m_buffer, nullptr);
    }
    // Also unmaps it.
    if (m_memory)
        fns.freeMemory(fns.device, m_memory, nullptr);
    m_buffer = {};
    m_memory = {};
    m_size = 0;
    m_pixels = nullptr;
    m_text = {};
}

} // namespace openfg_layer
