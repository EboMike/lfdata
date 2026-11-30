/**
 * @file render_geometry.cpp
 * @brief Implementation of OpenGL quad and rounded rectangle geometry routines.
 */

#include "live_renderer/render/render_geometry.hpp"
#include <algorithm>
#include <cmath>
#include <vector>
#include <SDL_opengl.h>

namespace live_renderer {

namespace {

constexpr int kSegmentsPerCorner = 8;
constexpr float kPi = 3.14159265358979323846f;

struct CornerInfo {
    float cx;
    float cy;
    float a0;
    float a1;
};

}  // namespace

void RenderGeometry::DrawSolidQuad(
    const std::array<float, 4>& pixel_rect,
    const std::array<float, 4>& color_rgba,
    float corner_radius) {
    const float x = pixel_rect[0];
    const float y = pixel_rect[1];
    const float w = pixel_rect[2];
    const float h = pixel_rect[3];
    if (w <= 0.0f || h <= 0.0f) {
        return;
    }

    glColor4f(
        color_rgba[0],
        color_rgba[1],
        color_rgba[2],
        color_rgba[3]);

    const float r = std::min({corner_radius, w * 0.5f, h * 0.5f});
    if (r <= 0.5f) {
        glBegin(GL_QUADS);
        glVertex2f(x, y);
        glVertex2f(x + w, y);
        glVertex2f(x + w, y + h);
        glVertex2f(x, y + h);
        glEnd();
        return;
    }

    const CornerInfo corners[4] = {
        {x + w - r, y + r, 0.0f, kPi * 0.5f},
        {x + r, y + r, kPi * 0.5f, kPi},
        {x + r, y + h - r, kPi, kPi * 1.5f},
        {x + w - r, y + h - r, kPi * 1.5f, kPi * 2.0f}
    };

    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(x + w * 0.5f, y + h * 0.5f);

    for (int c = 0; c < 4; ++c) {
        for (int i = 0; i <= kSegmentsPerCorner; ++i) {
            const float t =
                static_cast<float>(i) / static_cast<float>(kSegmentsPerCorner);
            const float angle =
                corners[c].a0 + t * (corners[c].a1 - corners[c].a0);
            const float px = corners[c].cx + r * std::cos(angle);
            const float py = corners[c].cy - r * std::sin(angle);
            glVertex2f(px, py);
        }
    }
    glVertex2f(corners[0].cx + r, corners[0].cy);
    glEnd();
}

void RenderGeometry::DrawTexturedQuad(
    const std::array<float, 4>& pixel_rect,
    const std::array<float, 4>& uv_rect,
    float corner_radius) {
    const float x = pixel_rect[0];
    const float y = pixel_rect[1];
    const float w = pixel_rect[2];
    const float h = pixel_rect[3];
    if (w <= 0.0f || h <= 0.0f) {
        return;
    }

    const float u0 = uv_rect[0];
    const float v0 = uv_rect[1];
    const float u1 = uv_rect[2];
    const float v1 = uv_rect[3];

    const float r = std::min({corner_radius, w * 0.5f, h * 0.5f});
    if (r <= 0.5f) {
        glBegin(GL_QUADS);
        glTexCoord2f(u0, v0); glVertex2f(x, y);
        glTexCoord2f(u1, v0); glVertex2f(x + w, y);
        glTexCoord2f(u1, v1); glVertex2f(x + w, y + h);
        glTexCoord2f(u0, v1); glVertex2f(x, y + h);
        glEnd();
        return;
    }

    const CornerInfo corners[4] = {
        {x + w - r, y + r, 0.0f, kPi * 0.5f},
        {x + r, y + r, kPi * 0.5f, kPi},
        {x + r, y + h - r, kPi, kPi * 1.5f},
        {x + w - r, y + h - r, kPi * 1.5f, kPi * 2.0f}
    };

    glBegin(GL_TRIANGLE_FAN);
    glTexCoord2f((u0 + u1) * 0.5f, (v0 + v1) * 0.5f);
    glVertex2f(x + w * 0.5f, y + h * 0.5f);

    for (int c = 0; c < 4; ++c) {
        for (int i = 0; i <= kSegmentsPerCorner; ++i) {
            const float t =
                static_cast<float>(i) / static_cast<float>(kSegmentsPerCorner);
            const float angle =
                corners[c].a0 + t * (corners[c].a1 - corners[c].a0);
            const float px = corners[c].cx + r * std::cos(angle);
            const float py = corners[c].cy - r * std::sin(angle);
            const float u = u0 + ((px - x) / w) * (u1 - u0);
            const float v = v0 + ((py - y) / h) * (v1 - v0);
            glTexCoord2f(u, v);
            glVertex2f(px, py);
        }
    }
    const float px0 = corners[0].cx + r;
    const float py0 = corners[0].cy;
    glTexCoord2f(
        u0 + ((px0 - x) / w) * (u1 - u0),
        v0 + ((py0 - y) / h) * (v1 - v0));
    glVertex2f(px0, py0);
    glEnd();
}

void RenderGeometry::DrawBorder(
    const std::array<float, 4>& pixel_rect,
    const std::array<float, 4>& color_rgba,
    float thickness_px,
    float hardness,
    float corner_radius) {
    const float x = pixel_rect[0];
    const float y = pixel_rect[1];
    const float w = pixel_rect[2];
    const float h = pixel_rect[3];
    if (w <= 0.0f || h <= 0.0f || thickness_px <= 0.0f ||
        color_rgba[3] <= 0.0f) {
        return;
    }

    const float half_t = thickness_px * 0.5f;
    const float clamped_hardness = std::clamp(hardness, 0.0f, 1.0f);
    const float r = std::clamp(corner_radius, 0.0f, std::min(w, h) * 0.5f);

    struct PerimeterPoint {
        float x;
        float y;
        float nx;
        float ny;
    };

    std::vector<PerimeterPoint> loop;
    if (r <= 0.0f) {
        loop = {
            {x + w, y, 1.0f, -1.0f},
            {x, y, -1.0f, -1.0f},
            {x, y + h, -1.0f, 1.0f},
            {x + w, y + h, 1.0f, 1.0f},
            {x + w, y, 1.0f, -1.0f}
        };
    } else {
        const CornerInfo corners[4] = {
            {x + w - r, y + r, 0.0f, kPi * 0.5f},
            {x + r, y + r, kPi * 0.5f, kPi},
            {x + r, y + h - r, kPi, kPi * 1.5f},
            {x + w - r, y + h - r, kPi * 1.5f, kPi * 2.0f}
        };
        loop.reserve(4 * (kSegmentsPerCorner + 1) + 1);
        for (int c = 0; c < 4; ++c) {
            for (int i = 0; i <= kSegmentsPerCorner; ++i) {
                const float t = static_cast<float>(i) /
                    static_cast<float>(kSegmentsPerCorner);
                const float angle =
                    corners[c].a0 + t * (corners[c].a1 - corners[c].a0);
                const float nx = std::cos(angle);
                const float ny = -std::sin(angle);
                loop.push_back({
                    corners[c].cx + r * nx,
                    corners[c].cy + r * ny,
                    nx,
                    ny
                });
            }
        }
        loop.push_back(loop.front());
    }

    auto emit_band = [&](float off0, float a0, float off1, float a1) {
        glBegin(GL_TRIANGLE_STRIP);
        for (const auto& pt : loop) {
            glColor4f(color_rgba[0], color_rgba[1], color_rgba[2], a0);
            glVertex2f(pt.x + pt.nx * off0, pt.y + pt.ny * off0);
            glColor4f(color_rgba[0], color_rgba[1], color_rgba[2], a1);
            glVertex2f(pt.x + pt.nx * off1, pt.y + pt.ny * off1);
        }
        glEnd();
    };

    const float base_alpha = color_rgba[3];
    if (clamped_hardness >= 0.999f) {
        emit_band(-half_t, base_alpha, half_t, base_alpha);
        return;
    }

    const float core_half = half_t * clamped_hardness;
    emit_band(-half_t, 0.0f, -core_half, base_alpha);
    if (clamped_hardness > 0.001f) {
        emit_band(-core_half, base_alpha, core_half, base_alpha);
    }
    emit_band(core_half, base_alpha, half_t, 0.0f);
}

void RenderGeometry::DrawArc(
    const std::array<float, 4>& pixel_rect,
    const std::array<float, 4>& color_rgba,
    float start_deg,
    float end_deg,
    float thickness_px) {
    const float w = pixel_rect[2];
    const float h = pixel_rect[3];
    if (w <= 0.0f || h <= 0.0f || thickness_px <= 0.0f ||
        color_rgba[3] <= 0.0f || end_deg <= start_deg) {
        return;
    }

    const float diameter = std::min(w, h);
    const float cx = pixel_rect[0] + w * 0.5f;
    const float cy = pixel_rect[1] + h * 0.5f;
    const float outer_r = diameter * 0.5f;
    const float inner_r = std::max(0.0f, outer_r - thickness_px);

    const float span_deg = end_deg - start_deg;
    const int steps = std::max(4, static_cast<int>(std::ceil(span_deg / 3.0f)));
    constexpr float kDegToRad = kPi / 180.0f;

    std::vector<std::array<float, 2>> dirs;
    dirs.reserve(static_cast<size_t>(steps) + 1);
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const float rad = (start_deg + t * span_deg) * kDegToRad;
        dirs.push_back({std::cos(rad), std::sin(rad)});
    }

    auto emit_ring_band = [&](float r0, float a0, float r1, float a1) {
        glBegin(GL_TRIANGLE_STRIP);
        for (const auto& d : dirs) {
            glColor4f(color_rgba[0], color_rgba[1], color_rgba[2], a0);
            glVertex2f(cx + r0 * d[0], cy + r0 * d[1]);
            glColor4f(color_rgba[0], color_rgba[1], color_rgba[2], a1);
            glVertex2f(cx + r1 * d[0], cy + r1 * d[1]);
        }
        glEnd();
    };

    const float base_alpha = color_rgba[3];
    constexpr float kAaWidth = 0.75f;
    if (thickness_px > 2.5f && inner_r > kAaWidth) {
        emit_ring_band(inner_r, 0.0f, inner_r + kAaWidth, base_alpha);
        emit_ring_band(
            inner_r + kAaWidth, base_alpha, outer_r - kAaWidth, base_alpha);
        emit_ring_band(outer_r - kAaWidth, base_alpha, outer_r, 0.0f);
    } else {
        emit_ring_band(inner_r, base_alpha, outer_r, base_alpha);
    }
}

}  // namespace live_renderer

