/**
 * @file test_font_renderer.cpp
 * @brief Unit tests for FontRenderer font resolution, layout, and rendering.
 */

#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include "live_renderer/render/font_renderer.hpp"

namespace live_renderer {

TEST(FontRendererTest, ResolveFontPathEmptyOrDefault) {
    EXPECT_TRUE(FontRenderer::ResolveFontPath("").empty());
    EXPECT_TRUE(FontRenderer::ResolveFontPath("default").empty());
}

TEST(FontRendererTest, ResolveFontPathProjectFonts) {
    // Project fonts directory check
    std::string path_anton = FontRenderer::ResolveFontPath("Anton-Regular");
    if (!path_anton.empty()) {
        EXPECT_TRUE(std::filesystem::exists(path_anton));
    }

    std::string path_google = FontRenderer::ResolveFontPath("GoogleSans-Bold");
    if (!path_google.empty()) {
        EXPECT_TRUE(std::filesystem::exists(path_google));
    }
}

TEST(FontRendererTest, ResolveFontPathSystemFontsOnWindows) {
#if defined(_WIN32)
    std::string path_arial = FontRenderer::ResolveFontPath("Arial");
    if (!path_arial.empty()) {
        EXPECT_TRUE(std::filesystem::exists(path_arial));
    }

    std::string path_consolas = FontRenderer::ResolveFontPath("Consolas");
    if (!path_consolas.empty()) {
        EXPECT_TRUE(std::filesystem::exists(path_consolas));
    }
#endif
}

TEST(FontRendererTest, ResolveFontPathNonExistent) {
    EXPECT_TRUE(FontRenderer::ResolveFontPath(
        "NonExistentFontFamily_XYZ_12345").empty());
}

TEST(FontRendererTest, DefaultFontGetAndSet) {
    FontRenderer renderer;
    EXPECT_EQ(renderer.GetDefaultFont(), "default");

    renderer.SetDefaultFont("Arial");
    EXPECT_EQ(renderer.GetDefaultFont(), "Arial");

    renderer.SetDefaultFont("Consolas");
    EXPECT_EQ(renderer.GetDefaultFont(), "Consolas");
}

TEST(FontRendererTest, MeasureTextWidthCalculations) {
    FontRenderer renderer;

    EXPECT_FLOAT_EQ(renderer.MeasureTextWidth("", "default", 20.0f), 0.0f);

    float w_short = renderer.MeasureTextWidth("AB", "default", 20.0f);
    float w_long = renderer.MeasureTextWidth("ABCD", "default", 20.0f);
    EXPECT_GT(w_short, 0.0f);
    EXPECT_GT(w_long, w_short);

    // Font scaling
    float w_large = renderer.MeasureTextWidth("AB", "default", 40.0f);
    EXPECT_GT(w_large, w_short);
}

TEST(FontRendererTest, RenderCommandWithoutContextDoesNotCrash) {
    FontRenderer renderer;
    RenderCommand cmd;
    cmd.type = RenderCommand::Type::Text;
    cmd.text = "Testing Font";
    cmd.font = "default";
    cmd.pixel_rect = {10.0f, 10.0f, 200.0f, 40.0f};
    cmd.font_size_px = 24.0f;
    cmd.hex_color = "#ff8800";
    cmd.alignment = "center";
    cmd.black_outline = true;

    // Should handle execution gracefully
    EXPECT_NO_THROW(renderer.RenderText(cmd));

    // Test with rapid fire enabled
    cmd.rapid_fire_effect = true;
    EXPECT_NO_THROW(renderer.RenderText(cmd, 1000));
}

TEST(FontRendererTest, ComputeEffectiveColorAppliesAndClampsOpacity) {
    float rgba[4]{};
    FontRenderer::ComputeEffectiveColor("#ff8800", 0.5f, rgba);
    EXPECT_FLOAT_EQ(rgba[0], 1.0f);
    EXPECT_NEAR(rgba[1], 0x88 / 255.0f, 1e-5f);
    EXPECT_FLOAT_EQ(rgba[2], 0.0f);
    EXPECT_FLOAT_EQ(rgba[3], 0.5f);

    FontRenderer::ComputeEffectiveColor("#ff000080", 0.5f, rgba);
    EXPECT_NEAR(rgba[3], (0x80 / 255.0f) * 0.5f, 1e-5f);

    FontRenderer::ComputeEffectiveColor("#ffffff", -0.5f, rgba);
    EXPECT_FLOAT_EQ(rgba[3], 0.0f);

    FontRenderer::ComputeEffectiveColor("#ffffff", 2.0f, rgba);
    EXPECT_FLOAT_EQ(rgba[3], 1.0f);
}

TEST(FontRendererTest, DecodeUtf8HandlesMultiByteAndInvalidSequences) {
    const auto ascii = FontRenderer::DecodeUtf8("ABC");
    ASSERT_EQ(ascii.size(), 3u);
    EXPECT_EQ(ascii[0], static_cast<uint32_t>('A'));

    // "é" (U+00E9) = C3 A9, "☺" (U+263A) = E2 98 BA, "😀" (U+1F600) = F0 9F 98 80
    const std::string utf8 = "A\xC3\xA9\xE2\x98\xBA\xF0\x9F\x98\x80";
    const auto cps = FontRenderer::DecodeUtf8(utf8);
    ASSERT_EQ(cps.size(), 4u);
    EXPECT_EQ(cps[0], static_cast<uint32_t>('A'));
    EXPECT_EQ(cps[1], 0x00E9u);
    EXPECT_EQ(cps[2], 0x263Au);
    EXPECT_EQ(cps[3], 0x1F600u);

    // Invalid lead byte produces U+FFFD
    const auto invalid = FontRenderer::DecodeUtf8("\xFF");
    ASSERT_EQ(invalid.size(), 1u);
    EXPECT_EQ(invalid[0], 0xFFFDu);
}

TEST(FontRendererTest, MeasureTextCountsUtf8CodepointsAndSpecialChars) {
    FontRenderer renderer;
    const float base_w = renderer.MeasureTextWidth("Oblt", "Arial", 20.0f);
    const float smiley_w = renderer.MeasureTextWidth(
        "Oblt\xE2\x98\xBA", "Arial", 20.0f);
    const float accented_w = renderer.MeasureTextWidth(
        "Oblt\xC3\xA9", "Arial", 20.0f);
    EXPECT_GT(smiley_w, base_w);
    EXPECT_GT(accented_w, base_w);
    // Fallback bitmap font should also count 1 codepoint for multi-byte char
    const std::string prev_default = renderer.GetDefaultFont();
    renderer.SetDefaultFont("default");
    const float fb_base = renderer.MeasureTextWidth("Oblt", "default", 20.0f);
    const float fb_smiley = renderer.MeasureTextWidth(
        "Oblt\xE2\x98\xBA", "default", 20.0f);
    renderer.SetDefaultFont(prev_default);
    EXPECT_FLOAT_EQ(fb_smiley - fb_base, 20.0f * 0.60f);
}

TEST(FontRendererTest, RapidFireBrighteningGradientMovesRight) {
    const float base_color[4] = {0.2f, 0.4f, 0.6f, 1.0f};
    float c0[4]{};
    float c1[4]{};

    // At t=0 ms, compute at px=0
    FontRenderer::ComputeBrightenedColor(base_color, 0.0f, 0, c0);
    // At t=0 ms, compute at peak (35px into band)
    FontRenderer::ComputeBrightenedColor(base_color, 35.0f, 0, c1);

    // Peak should be noticeably brighter than base
    EXPECT_GT(c1[0], c0[0]);
    EXPECT_GT(c1[1], c0[1]);
    EXPECT_GT(c1[2], c0[2]);
    EXPECT_FLOAT_EQ(c1[3], base_color[3]);  // Alpha preserved

    // Wave moves right with speed 0.15 px/ms.
    // In 200 ms, wave moves by 30 px.
    // The peak should move from 35 px to 65 px.
    float c_wave_t200[4]{};
    FontRenderer::ComputeBrightenedColor(base_color, 65.0f, 200, c_wave_t200);
    EXPECT_NEAR(c_wave_t200[0], c1[0], 0.01f);
    EXPECT_NEAR(c_wave_t200[1], c1[1], 0.01f);
    EXPECT_NEAR(c_wave_t200[2], c1[2], 0.01f);
}

TEST(FontRendererTest, ScaledEightWayOutlineOffsets) {
    // Small font clamps radius to 1.0px
    EXPECT_FLOAT_EQ(FontRenderer::ComputeOutlineRadius(12.0f), 1.0f);
    // Medium font scales linearly (30 * 0.06 = 1.8px)
    EXPECT_FLOAT_EQ(FontRenderer::ComputeOutlineRadius(30.0f), 1.8f);
    // Large font clamps radius to 3.0px
    EXPECT_FLOAT_EQ(FontRenderer::ComputeOutlineRadius(80.0f), 3.0f);

    const auto offsets = FontRenderer::ComputeOutlineOffsets(30.0f);
    EXPECT_EQ(offsets.size(), 8u);
    EXPECT_FLOAT_EQ(offsets[0][0], -1.8f);
    EXPECT_FLOAT_EQ(offsets[0][1], 0.0f);
    EXPECT_NEAR(offsets[4][0], -1.8f * 0.70710678f, 0.001f);
    EXPECT_NEAR(offsets[4][1], -1.8f * 0.70710678f, 0.001f);
}

TEST(FontRendererTest, RenderModeGetAndSet) {
    FontRenderer renderer;
    EXPECT_EQ(renderer.GetRenderMode(), TextRenderMode::Bitmap);
    renderer.SetRenderMode(TextRenderMode::Sdf);
    EXPECT_EQ(renderer.GetRenderMode(), TextRenderMode::Sdf);
    renderer.SetRenderMode(TextRenderMode::Bitmap);
    EXPECT_EQ(renderer.GetRenderMode(), TextRenderMode::Bitmap);
}

TEST(FontRendererTest, ExplicitOutlineRadiusOffsetsAndRenderWithAlphaAndSize) {
    const auto offsets = FontRenderer::ComputeOutlineOffsetsForRadius(2.5f);
    EXPECT_EQ(offsets.size(), 8u);
    EXPECT_FLOAT_EQ(offsets[0][0], -2.5f);
    EXPECT_FLOAT_EQ(offsets[1][0], 2.5f);
    EXPECT_NEAR(offsets[4][0], -2.5f * 0.70710678f, 0.001f);

    FontRenderer renderer;
    RenderCommand cmd;
    cmd.type = RenderCommand::Type::Text;
    cmd.text = "Hello";
    cmd.pixel_rect = {10.0f, 10.0f, 100.0f, 30.0f};
    cmd.outline_alpha = 0.0f;
    cmd.outline_size_px = 2.0f;
    EXPECT_NO_THROW(renderer.RenderText(cmd));

    cmd.outline_alpha = 0.5f;
    cmd.outline_size_px = 0.0f;
    EXPECT_NO_THROW(renderer.RenderText(cmd));
}

TEST(FontRendererTest, MeasureTextAndRenderBoldAndItalic) {
    FontRenderer renderer;
    const std::string prev_default = renderer.GetDefaultFont();
    renderer.SetDefaultFont("default");

    const float reg_fb = renderer.MeasureTextWidth("Hello", "default", 20.0f);
    const float bold_fb = renderer.MeasureTextWidth(
        "Hello", "default", 20.0f, true, false);
    const float italic_fb = renderer.MeasureTextWidth(
        "Hello", "default", 20.0f, false, true);
    EXPECT_GT(bold_fb, reg_fb);
    EXPECT_FLOAT_EQ(italic_fb, reg_fb);

    // Synthetic bold on project font without separate bold file
    const float reg_anton = renderer.MeasureTextWidth(
        "Hello", "Anton-Regular", 20.0f, false, false);
    const float bold_anton = renderer.MeasureTextWidth(
        "Hello", "Anton-Regular", 20.0f, true, false);
    EXPECT_GE(bold_anton, reg_anton);

#if defined(_WIN32)
    std::string arial_bold = FontRenderer::ResolveFontPath("Arial", true, false);
    if (!arial_bold.empty()) {
        EXPECT_TRUE(std::filesystem::exists(arial_bold));
    }
#endif

    RenderCommand cmd;
    cmd.type = RenderCommand::Type::Text;
    cmd.text = "Styled";
    cmd.font = "default";
    cmd.pixel_rect = {10.0f, 10.0f, 200.0f, 40.0f};
    cmd.font_size_px = 24.0f;
    cmd.bold = true;
    cmd.italic = true;
    EXPECT_NO_THROW(renderer.RenderText(cmd));

    cmd.font = "Arial";
    EXPECT_NO_THROW(renderer.RenderText(cmd));

    renderer.SetDefaultFont(prev_default);
}

TEST(FontRendererTest, HandlesCorruptFontFileSafely) {
    namespace fs = std::filesystem;
    const fs::path bad_font = fs::temp_directory_path() / "corrupt_test_font.ttf";
    {
        std::ofstream out(bad_font, std::ios::binary);
        const char garbage[] = "not_a_real_ttf_font_file_data";
        out.write(garbage, sizeof(garbage));
    }

    FontRenderer renderer;
    const float bad_w = renderer.MeasureTextWidth(
        "Test \xE2\x9C\x93 After", bad_font.string(), 24.0f);
    EXPECT_GT(bad_w, 0.0f);

    std::error_code ec;
    fs::remove(bad_font, ec);
}

TEST(FontRendererTest, HandlesFallbackFontOnUnicodeSafely) {
    FontRenderer renderer;
    // Measure a real font with non-ASCII codepoints followed by ASCII to
    // ensure fallback font cache insertions never invalidate the active font.
    const float unicode_w = renderer.MeasureTextWidth(
        "Score \xE2\x86\x92 100", "Anton-Regular", 24.0f);
    EXPECT_GT(unicode_w, 0.0f);
}

TEST(FontRendererTest, ResolvesFontWithTtfExtensionInWorkingDirectory) {
    namespace fs = std::filesystem;
    const fs::path temp_font = fs::current_path() / "temp_cwd_font_test.ttf";
    {
        std::ofstream out(temp_font, std::ios::binary);
        out.write("dummy", 5);
    }

    const std::string resolved = FontRenderer::ResolveFontPath(
        "temp_cwd_font_test");
    EXPECT_FALSE(resolved.empty());
    EXPECT_TRUE(fs::exists(resolved));

    std::error_code ec;
    fs::remove(temp_font, ec);
}

}  // namespace live_renderer

