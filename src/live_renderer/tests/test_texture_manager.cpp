/**
 * @file test_texture_manager.cpp
 * @brief Unit tests for TextureManager texture loading and lifecycle.
 */

#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/render/texture_downloader.hpp"
#include "live_renderer/render/texture_manager.hpp"

namespace live_renderer {

TEST(TextureManagerTest, EmptyOrNonExistentAssetReturnsZero) {
    TextureManager tm;
    EXPECT_EQ(tm.GetTexture(""), 0u);
    EXPECT_EQ(tm.GetTexture("assets/nonexistent_image_12345.png"), 0u);

    int w = -1;
    int h = -1;
    EXPECT_FALSE(tm.GetTextureDimensions(
        "assets/nonexistent_image_12345.png", w, h));
    EXPECT_EQ(w, -1);
    EXPECT_EQ(h, -1);
}

TEST(TextureManagerTest, UnloadAllClearsCacheSafely) {
    TextureManager tm;
    tm.GetTexture("assets/nonexistent.png");
    tm.UnloadAll();
    EXPECT_EQ(tm.GetTexture(""), 0u);
}

TEST(TextureManagerTest, RenderCommandWithoutContextHandlesFallback) {
    TextureManager tm;
    RenderCommand cmd;
    cmd.type = RenderCommand::Type::TexturedQuad;
    cmd.pixel_rect = {10.0f, 20.0f, 100.0f, 50.0f};
    cmd.texture_asset = "assets/nonexistent.png";
    cmd.opacity = 0.8f;
    cmd.tilt_deg = 5.0f;

    // Should handle missing texture without throwing
    EXPECT_NO_THROW(tm.RenderTexturedQuad(cmd));

    cmd.fit = "scale";
    EXPECT_NO_THROW(tm.RenderTexturedQuad(cmd));

    cmd.fit = "crop";
    EXPECT_NO_THROW(tm.RenderTexturedQuad(cmd));
}

TEST(TextureManagerTest, LoadsExistingAssetDimensions) {
    TextureManager tm;
    int w = -1;
    int h = -1;
    bool ok = tm.GetTextureDimensions("assets/ball.png", w, h);
    if (ok) {
        EXPECT_GT(w, 0);
        EXPECT_GT(h, 0);

        RenderCommand cmd;
        cmd.type = RenderCommand::Type::TexturedQuad;
        cmd.pixel_rect = {0.0f, 0.0f, 200.0f, 100.0f};
        cmd.texture_asset = "assets/ball.png";
        cmd.fit = "scale";
        EXPECT_NO_THROW(tm.RenderTexturedQuad(cmd));

        cmd.fit = "crop";
        EXPECT_NO_THROW(tm.RenderTexturedQuad(cmd));
    }
}

TEST(TextureManagerTest, LoadsDefaultPlayerAssetDimensions) {
    TextureManager tm;
    int w = -1;
    int h = -1;
    bool ok = tm.GetTextureDimensions(kDefaultProfilePictureAsset, w, h);
    if (ok) {
        EXPECT_EQ(w, 1267);
        EXPECT_EQ(h, 967);
    }
}

TEST(TextureManagerTest, HttpUrlUsesFallbackWhenOfflineOrFailed) {
    namespace fs = std::filesystem;
    std::string test_cache = ".cache/test_tm_cache";
    fs::remove_all(test_cache);

    auto fail_fetcher = [](const std::string& url) -> std::vector<uint8_t> {
        return {};
    };

    auto downloader =
        std::make_unique<TextureDownloader>(test_cache, fail_fetcher);
    TextureManager tm(std::move(downloader));

    // When URL download fails, GetTexture returns fallback texture (or 0 if no GL)
    GLuint fallback_id = tm.GetFallbackTexture();
    GLuint tex_id = tm.GetTexture("https://example.com/player_avatar.png");
    EXPECT_EQ(tex_id, fallback_id);

    fs::remove_all(test_cache);
}

TEST(TextureManagerTest, ResolvesRelativeAssetFromCallerDirectory) {
    namespace fs = std::filesystem;
    const std::string caller_dir = "test_tm_caller_dir";
    fs::remove_all(caller_dir);
    fs::create_directories(caller_dir);
    const fs::path target_file = fs::path(caller_dir) / "custom_bg.png";
    {
        std::ofstream fout(target_file);
        fout << "stub";
    }

    TextureManager tm;
    tm.SetCallerDirectory(caller_dir);
    const std::string resolved = tm.ResolveAssetPath("custom_bg.png");
    EXPECT_EQ(
        fs::path(resolved).lexically_normal(),
        target_file.lexically_normal());

    fs::remove_all(caller_dir);
}

TEST(TextureManagerTest, SetCallerDirectoryConfiguresCategorizedCache) {
    namespace fs = std::filesystem;
    const std::string caller_dir = "test_tm_cache_caller_dir";
    fs::remove_all(caller_dir);
    fs::create_directories(caller_dir);

    int call_count = 0;
    auto mock_fetcher = [&call_count](const std::string& url)
        -> std::vector<uint8_t> {
        ++call_count;
        return {'P', 'N', 'G', 'B', 'Y', 'T', 'E', 'S'};
    };

    auto downloader =
        std::make_unique<TextureDownloader>(".cache/unused_init", mock_fetcher);
    TextureDownloader* raw_downloader = downloader.get();
    TextureManager tm(std::move(downloader));
    tm.SetCallerDirectory(caller_dir);

    const fs::path expected_cache = fs::path(caller_dir) / "cache";
    EXPECT_EQ(
        fs::path(raw_downloader->GetCacheDir()).lexically_normal(),
        expected_cache.lexically_normal());
    EXPECT_TRUE(fs::is_directory(
        expected_cache / TextureDownloader::kPlayerImagesSubdir));
    EXPECT_TRUE(fs::is_directory(
        expected_cache / TextureDownloader::kTeamLogosSubdir));

    const std::string url = "https://lfstats.com/players/42.png";
    RenderCommand cmd;
    cmd.type = RenderCommand::Type::TexturedQuad;
    cmd.pixel_rect = {0.0f, 0.0f, 64.0f, 64.0f};
    cmd.texture_asset = url;
    cmd.texture_cache_subdir = TextureDownloader::kPlayerImagesSubdir;

    tm.RenderTexturedQuad(cmd);

    // Wait briefly for async download to populate cache/player_images
    std::string cached_path;
    for (int i = 0; i < 20; ++i) {
        cached_path = raw_downloader->GetCachedFilePath(
            url, TextureDownloader::kPlayerImagesSubdir);
        if (!cached_path.empty()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    EXPECT_FALSE(cached_path.empty());
    EXPECT_TRUE(fs::exists(cached_path));
    EXPECT_EQ(call_count, 1);

    // A fresh TextureManager with the same caller_dir reuses the cached file
    auto downloader2 =
        std::make_unique<TextureDownloader>(".cache/unused_init2", mock_fetcher);
    TextureDownloader* raw_downloader2 = downloader2.get();
    TextureManager tm2(std::move(downloader2));
    tm2.SetCallerDirectory(caller_dir);
    EXPECT_EQ(
        raw_downloader2->GetCachedFilePath(
            url, TextureDownloader::kPlayerImagesSubdir),
        cached_path);
    tm2.RenderTexturedQuad(cmd);
    EXPECT_EQ(call_count, 1);

    fs::remove_all(caller_dir);
    fs::remove_all(".cache/unused_init");
    fs::remove_all(".cache/unused_init2");
}

TEST(TextureManagerTest, ResolvesFilterParamsForAliasingModes) {
    GLint min_f = 0;
    GLint mag_f = 0;

    // Default / trilinear with mipmaps uses GL_LINEAR_MIPMAP_LINEAR + GL_LINEAR
    TextureManager::ResolveFilterParams("trilinear", true, min_f, mag_f);
    EXPECT_EQ(min_f, GL_LINEAR_MIPMAP_LINEAR);
    EXPECT_EQ(mag_f, GL_LINEAR);

    // Empty aliasing falls back to trilinear
    TextureManager::ResolveFilterParams("", true, min_f, mag_f);
    EXPECT_EQ(min_f, GL_LINEAR_MIPMAP_LINEAR);
    EXPECT_EQ(mag_f, GL_LINEAR);

    // Trilinear without mipmaps falls back safely to GL_LINEAR
    TextureManager::ResolveFilterParams("trilinear", false, min_f, mag_f);
    EXPECT_EQ(min_f, GL_LINEAR);
    EXPECT_EQ(mag_f, GL_LINEAR);

    // Bilinear uses GL_LINEAR even when mipmaps exist
    TextureManager::ResolveFilterParams("bilinear", true, min_f, mag_f);
    EXPECT_EQ(min_f, GL_LINEAR);
    EXPECT_EQ(mag_f, GL_LINEAR);

    // Nearest uses GL_NEAREST for both min and mag
    TextureManager::ResolveFilterParams("nearest", true, min_f, mag_f);
    EXPECT_EQ(min_f, GL_NEAREST);
    EXPECT_EQ(mag_f, GL_NEAREST);
}

TEST(TextureManagerTest, ComputesEffectiveUvRectFromSubRectAndFitUv) {
    const auto full = TextureManager::ComputeEffectiveUvRect(
        {0.0f, 0.0f, 1.0f, 1.0f}, {0.1f, 0.2f, 0.9f, 0.8f});
    EXPECT_FLOAT_EQ(full[0], 0.1f);
    EXPECT_FLOAT_EQ(full[1], 0.2f);
    EXPECT_FLOAT_EQ(full[2], 0.9f);
    EXPECT_FLOAT_EQ(full[3], 0.8f);

    const auto left_slice = TextureManager::ComputeEffectiveUvRect(
        {0.0f, 0.0f, 0.3f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f});
    EXPECT_FLOAT_EQ(left_slice[0], 0.0f);
    EXPECT_FLOAT_EQ(left_slice[1], 0.0f);
    EXPECT_FLOAT_EQ(left_slice[2], 0.3f);
    EXPECT_FLOAT_EQ(left_slice[3], 1.0f);

    const auto right_cropped = TextureManager::ComputeEffectiveUvRect(
        {0.3f, 0.0f, 1.0f, 1.0f}, {0.2f, 0.1f, 0.8f, 0.9f});
    EXPECT_FLOAT_EQ(right_cropped[0], 0.44f);
    EXPECT_FLOAT_EQ(right_cropped[1], 0.1f);
    EXPECT_FLOAT_EQ(right_cropped[2], 0.86f);
    EXPECT_FLOAT_EQ(right_cropped[3], 0.9f);
}

}  // namespace live_renderer
