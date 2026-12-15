/**
 * @file font_renderer.hpp
 * @brief 2D OpenGL text rendering engine supporting TrueType fonts and effects.
 */

#ifndef LIVE_RENDERER_RENDER_FONT_RENDERER_HPP_
#define LIVE_RENDERER_RENDER_FONT_RENDERER_HPP_

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "live_renderer/render/render_batch.hpp"
#include "stb_truetype.h"

namespace live_renderer {

/**
 * @brief Text rasterization and shading mode for FontRenderer.
 */
enum class TextRenderMode {
    Bitmap,  // Coverage atlas with mipmaps and multi-tap outline
    Sdf      // Signed Distance Field atlas (prepared for shader rendering)
};

/**
 * @brief Baked TrueType font atlas and glyph metrics.
 */
struct BakedGlyphFont {
    unsigned int texture_id = 0;
    int tex_width = 1024;
    int tex_height = 1024;
    float baked_size = 64.0f;
    float ascent = 0.0f;
    float descent = 0.0f;
    float line_gap = 0.0f;
    int pack_x = 4;
    int pack_y = 4;
    int pack_row_h = 0;
    bool texture_dirty = false;
    TextRenderMode render_mode = TextRenderMode::Bitmap;
    int sdf_padding = 0;
    float sdf_pixel_dist_scale = 0.0f;
    std::vector<uint8_t> font_data;
    stbtt_fontinfo info{};
    float info_scale = 0.0f;
    std::unordered_map<uint32_t, stbtt_bakedchar> glyphs;
    std::vector<uint8_t> rgba_pixels;
    bool is_valid = false;
    bool synthetic_bold = false;
    bool synthetic_italic = false;
};

/**
 * @brief 2D OpenGL text renderer supporting TrueType fonts, outlines, tilt,
 * and rapid fire animations.
 *
 * Employs stb_truetype to rasterize fonts dynamically and maintain OpenGL
 * texture atlases. Falls back to a built-in bitmap glyph font when a requested
 * font is unavailable.
 */
class FontRenderer {
 public:
    FontRenderer();
    ~FontRenderer();

    /**
     * @brief Sets the global default font name.
     *
     * @param font_name Font face name or asset path.
     */
    static void SetDefaultFont(const std::string& font_name);

    /**
     * @brief Gets the current default font name.
     *
     * @return Current default font face or filename.
     */
    static const std::string& GetDefaultFont();

    /**
     * @brief Resolves a font face name or path to a filesystem path.
     *
     * @param font_name Font face name (e.g. "Arial") or filename.
     * @param bold True to resolve a bold variant.
     * @param italic True to resolve an italic variant.
     * @return Valid filesystem path if found, or empty string.
     */
    static std::string ResolveFontPath(
        const std::string& font_name,
        bool bold = false,
        bool italic = false);

    /**
     * @brief Measures the pixel width of a rendered text string.
     *
     * @param text Text string to measure.
     * @param font_name Font face name or filename.
     * @param font_size_px Desired font height in pixels.
     * @param bold True to measure using bold style.
     * @param italic True to measure using italic style.
     * @return Measured pixel width.
     */
    static float MeasureText(
        const std::string& text,
        const std::string& font_name,
        float font_size_px,
        bool bold = false,
        bool italic = false);

    /**
     * @brief Instance wrapper measuring pixel width of rendered text.
     *
     * @param text Text string to measure.
     * @param font_name Font face name or filename.
     * @param font_size_px Desired font height in pixels.
     * @param bold True to measure using bold style.
     * @param italic True to measure using italic style.
     * @return Measured pixel width.
     */
    float MeasureTextWidth(
        const std::string& text,
        const std::string& font_name,
        float font_size_px,
        bool bold = false,
        bool italic = false);

    /**
     * @brief Renders a text command onto the active OpenGL context.
     *
     * @param cmd RenderCommand with text, bounds, font, font size, tilt, etc.
     * @param current_time_ms Wall clock milliseconds for animation effects.
     */
    void RenderText(const RenderCommand& cmd, int64_t current_time_ms = 0);

    /**
     * @brief Decodes a UTF-8 string into Unicode codepoints.
     */
    static std::vector<uint32_t> DecodeUtf8(std::string_view text);

    /**
     * @brief Computes effective RGBA text color with opacity applied.
     */
    static void ComputeEffectiveColor(
        const std::string& hex_color,
        float opacity,
        float out_rgba[4]);

    /**
     * @brief Computes brightened text color for rapid fire moving gradient.
     */
    static void ComputeBrightenedColor(
        const float base_color[4],
        float px,
        int64_t current_time_ms,
        float out_color[4]);

    /**
     * @brief Sets the text rendering mode (Bitmap or Sdf).
     */
    void SetRenderMode(TextRenderMode mode) { render_mode_ = mode; }

    /**
     * @brief Returns the active text rendering mode.
     */
    TextRenderMode GetRenderMode() const { return render_mode_; }

    /**
     * @brief Computes scaled outline radius in pixels for the given font size.
     */
    static float ComputeOutlineRadius(float font_size_px);

    /**
     * @brief Returns 8 radial (dx, dy) offsets for smooth bitmap outlines.
     */
    static std::array<std::array<float, 2>, 8> ComputeOutlineOffsets(
        float font_size_px);

    /**
     * @brief Returns 8 radial (dx, dy) offsets for an explicit radius in px.
     */
    static std::array<std::array<float, 2>, 8> ComputeOutlineOffsetsForRadius(
        float radius_px);

 private:
    static BakedGlyphFont* GetOrLoadFontLocked(
        const std::string& font_name,
        bool bold = false,
        bool italic = false);
    static const stbtt_bakedchar* GetOrRasterizeGlyphLocked(
        BakedGlyphFont& font,
        uint32_t codepoint);
    static void EnsureTextureUploaded(BakedGlyphFont& font);
    void EnsureFallbackTextureInitialized();

    void DrawStringQuadsTTF(
        BakedGlyphFont& font,
        const std::string& text,
        float x,
        float y,
        float font_size_px,
        const float color_rgba[4],
        float tilt_deg = 0.0f,
        const std::array<float, 4>& container_rect =
            {0.0f, 0.0f, 0.0f, 0.0f},
        bool rapid_fire_effect = false,
        int64_t current_time_ms = 0);

    void DrawStringQuadsFallback(
        const std::string& text,
        float x,
        float y,
        float font_size_px,
        const float color_rgba[4],
        float tilt_deg = 0.0f,
        const std::array<float, 4>& container_rect =
            {0.0f, 0.0f, 0.0f, 0.0f},
        bool rapid_fire_effect = false,
        int64_t current_time_ms = 0,
        bool bold = false,
        bool italic = false);

    static std::string default_font_;
    static std::unordered_map<std::string, std::unique_ptr<BakedGlyphFont>>
        font_cache_;
    static std::mutex font_mutex_;
    static int instance_count_;
    unsigned int fallback_texture_id_ = 0;
    bool fallback_initialized_ = false;
    TextRenderMode render_mode_ = TextRenderMode::Bitmap;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_RENDER_FONT_RENDERER_HPP_
