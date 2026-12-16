/**
 * @file texture_manager.hpp
 * @brief Header for TextureManager for 2D OpenGL texture management.
 *
 * Provides texture loading via stb_image, caching by asset path or HTTP URL,
 * fallback profile picture rendering, and textured quad drawing with opacity
 * and tilt support.
 *
 * Usage:
 *   live_renderer::TextureManager textures;
 *   textures.RenderTexturedQuad(cmd);
 */

#ifndef LIVE_RENDERER_RENDER_TEXTURE_MANAGER_HPP_
#define LIVE_RENDERER_RENDER_TEXTURE_MANAGER_HPP_

#include <SDL_opengl.h>
#include <memory>
#include <string>
#include <unordered_map>
#include "live_renderer/render/render_batch.hpp"
#include "live_renderer/render/texture_downloader.hpp"

namespace live_renderer {

/**
 * @brief Manages loading, caching, and OpenGL rendering of 2D image textures.
 *
 * Single responsibility: Handles lifetime and drawing of textures for textured
 * quads, supporting local PNG/JPG images, remote HTTP/HTTPS images, opacity,
 * and rotation tilt.
 */
class TextureManager {
 public:
    explicit TextureManager(
        std::unique_ptr<TextureDownloader> downloader = nullptr);
    ~TextureManager();

    TextureManager(const TextureManager&) = delete;
    TextureManager& operator=(const TextureManager&) = delete;

    /**
     * @brief Retrieves the OpenGL texture ID for an asset, loading if needed.
     *
     * Supports both local file paths and HTTP/HTTPS image URLs.
     *
     * @param asset_path Path to image file or HTTP URL.
     * @param cache_subdir Optional disk cache subdirectory for HTTP URLs.
     * @return GLuint OpenGL texture ID, or 0 if image failed to load.
     */
    GLuint GetTexture(
        const std::string& asset_path,
        const std::string& cache_subdir = "");

    /**
     * @brief Retrieves loaded image dimensions.
     *
     * @param asset_path Path to image file or HTTP URL.
     * @param out_width Receives pixel width.
     * @param out_height Receives pixel height.
     * @param cache_subdir Optional disk cache subdirectory for HTTP URLs.
     * @return bool True if image was found and dimensions retrieved.
     */
    bool GetTextureDimensions(
        const std::string& asset_path,
        int& out_width,
        int& out_height,
        const std::string& cache_subdir = "");

    /**
     * @brief Renders a TexturedQuad render command in OpenGL.
     *
     * @param cmd Render command specifying pixel_rect, texture_asset, opacity.
     */
    void RenderTexturedQuad(const RenderCommand& cmd);

    /**
     * @brief Unloads and deletes all cached OpenGL textures.
     */
    void UnloadAll();

    /**
     * @brief Retrieves or loads the default player profile picture texture.
     *
     * @return GLuint OpenGL texture ID of fallback image.
     */
    GLuint GetFallbackTexture();

    /**
     * @brief Sets or replaces the TextureDownloader instance (for tests).
     *
     * @param downloader Custom downloader instance.
     */
    void SetTextureDownloader(std::unique_ptr<TextureDownloader> downloader);

    /**
     * @brief Sets the caller's working directory for resolving relative assets
     *        and locating the disk texture cache.
     *
     * @param dir Directory path from which the application was launched.
     */
    void SetCallerDirectory(const std::string& dir);
    const std::string& GetCallerDirectory() const { return caller_dir_; }
    std::string ResolveAssetPath(const std::string& asset_path) const;

    /**
     * @brief Combines a command's UV sub-rectangle with TextureFit UV bounds.
     */
    static std::array<float, 4> ComputeEffectiveUvRect(
        const std::array<float, 4>& cmd_uv_rect,
        const std::array<float, 4>& fit_uv_rect);

    /**
     * @brief Resolves OpenGL min/mag filter constants for an aliasing mode.
     *
     * @param aliasing Aliasing mode ("trilinear", "bilinear", "nearest").
     * @param has_mipmaps True if the bound texture has generated mipmaps.
     * @param out_min_filter Receives GL_TEXTURE_MIN_FILTER value.
     * @param out_mag_filter Receives GL_TEXTURE_MAG_FILTER value.
     */
    static void ResolveFilterParams(
        const std::string& aliasing,
        bool has_mipmaps,
        GLint& out_min_filter,
        GLint& out_mag_filter);

 private:
    struct TextureInfo {
        GLuint texture_id = 0;
        int width = 0;
        int height = 0;
        bool has_mipmaps = false;
    };

    std::unordered_map<std::string, TextureInfo> cache_;
    std::unique_ptr<TextureDownloader> downloader_;
    std::string caller_dir_;

    bool LoadTextureFromFile(
        const std::string& resolved_path, TextureInfo& out_info);
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_RENDER_TEXTURE_MANAGER_HPP_
