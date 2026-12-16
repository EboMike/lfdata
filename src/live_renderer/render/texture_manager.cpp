/**
 * @file texture_manager.cpp
 * @brief Implementation of TextureManager for 2D OpenGL texture management.
 */

#include "live_renderer/render/texture_manager.hpp"
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/render/render_geometry.hpp"
#include "live_renderer/render/texture_fit.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <SDL.h>
#include <cmath>
#include <filesystem>
#include <iostream>

namespace live_renderer {

namespace {

using GlGenerateMipmapFn = void (APIENTRY*)(GLenum target);

GlGenerateMipmapFn ResolveGlGenerateMipmap() {
    static GlGenerateMipmapFn fn = nullptr;
    static bool resolved = false;
    if (!resolved) {
        resolved = true;
        if (SDL_GL_GetCurrentContext() != nullptr) {
            fn = reinterpret_cast<GlGenerateMipmapFn>(
                SDL_GL_GetProcAddress("glGenerateMipmap"));
        }
    }
    return fn;
}

}  // namespace

void TextureManager::ResolveFilterParams(
    const std::string& aliasing,
    bool has_mipmaps,
    GLint& out_min_filter,
    GLint& out_mag_filter) {
    if (aliasing == "nearest") {
        out_min_filter = GL_NEAREST;
        out_mag_filter = GL_NEAREST;
        return;
    }
    if (aliasing == "bilinear") {
        out_min_filter = GL_LINEAR;
        out_mag_filter = GL_LINEAR;
        return;
    }
    // Default / "trilinear": use mipmapped trilinear filtering when available.
    out_min_filter = has_mipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR;
    out_mag_filter = GL_LINEAR;
}

TextureManager::TextureManager(
    std::unique_ptr<TextureDownloader> downloader)
    : downloader_(std::move(downloader)) {
    if (!downloader_) {
        downloader_ = std::make_unique<TextureDownloader>();
    }
}

TextureManager::~TextureManager() {
    UnloadAll();
}

void TextureManager::SetTextureDownloader(
    std::unique_ptr<TextureDownloader> downloader) {
    downloader_ = std::move(downloader);
}

void TextureManager::UnloadAll() {
    for (auto& [path, info] : cache_) {
        if (info.texture_id != 0) {
            glDeleteTextures(1, &info.texture_id);
            info.texture_id = 0;
        }
    }
    cache_.clear();
}

void TextureManager::SetCallerDirectory(const std::string& dir) {
    caller_dir_ = dir;
    if (downloader_) {
        namespace fs = std::filesystem;
        fs::path cache_path = dir.empty()
            ? fs::path("cache")
            : (fs::path(dir) / "cache");
        downloader_->SetCacheDir(cache_path.lexically_normal().string());
    }
}

std::string TextureManager::ResolveAssetPath(
    const std::string& asset_path) const {
    if (asset_path.empty()) return "";
    namespace fs = std::filesystem;

    if (!caller_dir_.empty()) {
        fs::path p(asset_path);
        if (p.is_relative()) {
            fs::path caller_candidate = fs::path(caller_dir_) / p;
            if (fs::exists(caller_candidate)) {
                return caller_candidate.lexically_normal().string();
            }
        }
    }

    if (fs::exists(asset_path)) {
        return asset_path;
    }

    std::string candidate = "../" + asset_path;
    if (fs::exists(candidate)) {
        return candidate;
    }

    candidate = "../../" + asset_path;
    if (fs::exists(candidate)) {
        return candidate;
    }

    return asset_path;
}

bool TextureManager::LoadTextureFromFile(
    const std::string& resolved_path, TextureInfo& out_info) {
    int w = 0;
    int h = 0;
    int channels = 0;
    unsigned char* data = stbi_load(
        resolved_path.c_str(), &w, &h, &channels, 4);
    if (!data) {
        return false;
    }

    const GlGenerateMipmapFn gen_mipmap = ResolveGlGenerateMipmap();
    const bool has_mipmaps = (gen_mipmap != nullptr);

    GLuint tex_id = 0;
    glGenTextures(1, &tex_id);
    glBindTexture(GL_TEXTURE_2D, tex_id);
    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_MIN_FILTER,
        has_mipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RGBA,
        w,
        h,
        0,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        data);
    if (gen_mipmap) {
        gen_mipmap(GL_TEXTURE_2D);
    }
    glBindTexture(GL_TEXTURE_2D, 0);

    stbi_image_free(data);

    out_info.texture_id = tex_id;
    out_info.width = w;
    out_info.height = h;
    out_info.has_mipmaps = has_mipmaps;
    return true;
}

GLuint TextureManager::GetFallbackTexture() {
    auto it = cache_.find(kDefaultProfilePictureAsset);
    if (it != cache_.end() && it->second.texture_id != 0) {
        return it->second.texture_id;
    }

    std::string resolved = ResolveAssetPath(kDefaultProfilePictureAsset);
    TextureInfo info;
    if (LoadTextureFromFile(resolved, info)) {
        cache_[kDefaultProfilePictureAsset] = info;
        return info.texture_id;
    }
    return 0;
}

GLuint TextureManager::GetTexture(
    const std::string& asset_path,
    const std::string& cache_subdir) {
    if (asset_path.empty()) return 0;

    if (downloader_) {
        downloader_->PollCompletedDownloads(
            [this](const std::string& url, const std::string& cached_path) {
                TextureInfo info;
                if (LoadTextureFromFile(cached_path, info)) {
                    auto it = cache_.find(url);
                    if (it != cache_.end() && it->second.texture_id != 0) {
                        glDeleteTextures(1, &it->second.texture_id);
                    }
                    cache_[url] = info;
                }
            });
    }

    auto it = cache_.find(asset_path);
    if (it != cache_.end() && it->second.texture_id != 0) {
        return it->second.texture_id;
    }

    if (TextureDownloader::IsHttpUrl(asset_path)) {
        if (!downloader_) {
            downloader_ = std::make_unique<TextureDownloader>();
        }

        std::string cached =
            downloader_->GetCachedFilePath(asset_path, cache_subdir);
        if (!cached.empty()) {
            TextureInfo info;
            if (LoadTextureFromFile(cached, info)) {
                cache_[asset_path] = info;
                return info.texture_id;
            }
        }

        if (!downloader_->HasFailed(asset_path)) {
            downloader_->RequestDownloadAsync(asset_path, cache_subdir);
        }

        return GetFallbackTexture();
    }

    std::string resolved = ResolveAssetPath(asset_path);
    TextureInfo info;
    if (LoadTextureFromFile(resolved, info)) {
        cache_[asset_path] = info;
        return info.texture_id;
    }

    // Cache negative result to avoid redundant disk lookups
    info.texture_id = 0;
    cache_[asset_path] = info;
    return 0;
}

bool TextureManager::GetTextureDimensions(
    const std::string& asset_path,
    int& out_width,
    int& out_height,
    const std::string& cache_subdir) {
    if (asset_path.empty()) return false;

    GLuint tex = GetTexture(asset_path, cache_subdir);
    if (tex != 0) {
        auto it = cache_.find(asset_path);
        if (it != cache_.end() && it->second.texture_id != 0) {
            out_width = it->second.width;
            out_height = it->second.height;
            return true;
        }
        it = cache_.find(kDefaultProfilePictureAsset);
        if (it != cache_.end() && it->second.texture_id != 0) {
            out_width = it->second.width;
            out_height = it->second.height;
            return true;
        }
    }
    return false;
}

std::array<float, 4> TextureManager::ComputeEffectiveUvRect(
    const std::array<float, 4>& cmd_uv_rect,
    const std::array<float, 4>& fit_uv_rect) {
    const float u_span = cmd_uv_rect[2] - cmd_uv_rect[0];
    const float v_span = cmd_uv_rect[3] - cmd_uv_rect[1];
    return {
        cmd_uv_rect[0] + fit_uv_rect[0] * u_span,
        cmd_uv_rect[1] + fit_uv_rect[1] * v_span,
        cmd_uv_rect[0] + fit_uv_rect[2] * u_span,
        cmd_uv_rect[1] + fit_uv_rect[3] * v_span
    };
}

void TextureManager::RenderTexturedQuad(const RenderCommand& cmd) {
    GLuint tex = GetTexture(cmd.texture_asset, cmd.texture_cache_subdir);
    if (tex == 0) {
        tex = GetFallbackTexture();
    }

    int tex_w = 0;
    int tex_h = 0;
    bool tex_has_mipmaps = false;
    if (tex != 0) {
        auto it = cache_.find(cmd.texture_asset);
        if (it != cache_.end() && it->second.texture_id != 0) {
            tex_w = it->second.width;
            tex_h = it->second.height;
            tex_has_mipmaps = it->second.has_mipmaps;
        } else {
            it = cache_.find(kDefaultProfilePictureAsset);
            if (it != cache_.end() && it->second.texture_id != 0) {
                tex_w = it->second.width;
                tex_h = it->second.height;
                tex_has_mipmaps = it->second.has_mipmaps;
            }
        }
    }

    TextureFitResult fit_res = TextureFit::Compute(
        cmd.pixel_rect, tex_w, tex_h, cmd.fit,
        cmd.zoom, cmd.zoom_anchor_x, cmd.zoom_anchor_y);

    const std::array<float, 4> eff_uv =
        ComputeEffectiveUvRect(cmd.uv_rect, fit_res.uv_rect);
    const float x = fit_res.pixel_rect[0];
    const float y = fit_res.pixel_rect[1];
    const float w = fit_res.pixel_rect[2];
    const float h = fit_res.pixel_rect[3];
    const float u0 = eff_uv[0];
    const float v0 = eff_uv[1];
    const float u1 = eff_uv[2];
    const float v1 = eff_uv[3];
    const float alpha = cmd.opacity;

    const bool has_tilt = std::abs(cmd.tilt_deg) > 0.01f;
    if (has_tilt) {
        glPushMatrix();
        glTranslatef(x + w * 0.5f, y + h * 0.5f, 0.0f);
        glRotatef(cmd.tilt_deg, 0.0f, 0.0f, 1.0f);
        glTranslatef(-(x + w * 0.5f), -(y + h * 0.5f), 0.0f);
    }

    if (tex != 0) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, tex);
        GLint min_filter = GL_LINEAR;
        GLint mag_filter = GL_LINEAR;
        ResolveFilterParams(
            cmd.aliasing, tex_has_mipmaps, min_filter, mag_filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min_filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag_filter);
        glColor4f(
            cmd.color_rgba[0],
            cmd.color_rgba[1],
            cmd.color_rgba[2],
            alpha * cmd.color_rgba[3]);
        RenderGeometry::DrawTexturedQuad(
            {x, y, w, h},
            {u0, v0, u1, v1},
            cmd.corner_radius);
        glBindTexture(GL_TEXTURE_2D, 0);
        glDisable(GL_TEXTURE_2D);
    } else {
        // Fallback placeholder outline quad if texture file not loaded
        glColor4f(
            cmd.color_rgba[0] * 0.4f,
            cmd.color_rgba[1] * 0.4f,
            cmd.color_rgba[2] * 0.4f,
            alpha * 0.6f);
        glBegin(GL_LINE_LOOP);
        glVertex2f(x, y);
        glVertex2f(x + w, y);
        glVertex2f(x + w, y + h);
        glVertex2f(x, y + h);
        glEnd();
    }

    if (has_tilt) {
        glPopMatrix();
    }
}

}  // namespace live_renderer
