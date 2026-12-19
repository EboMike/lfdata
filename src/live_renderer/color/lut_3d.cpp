/**
 * @file lut_3d.cpp
 * @brief Implementation of Lut3D (.cube I/O, trilinear sampling, visualization).
 */

#include "live_renderer/color/lut_3d.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace live_renderer {
namespace {

std::string TrimLine(const std::string& s) {
    size_t start = 0;
    while (start < s.size() &&
           std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start &&
           std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string Unquote(const std::string& s) {
    if (s.size() >= 2 &&
        ((s.front() == '"' && s.back() == '"') ||
         (s.front() == '\'' && s.back() == '\''))) {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

bool SetError(const std::string& msg, std::string* out_error) {
    if (out_error) {
        *out_error = msg;
    }
    return false;
}

}  // namespace

Lut3D::Lut3D(int size) {
    ResetToIdentity(size);
}

void Lut3D::ResetToIdentity(int size) {
    size_ = std::max(2, size);
    title_ = "Identity";
    const size_t total_points =
        static_cast<size_t>(size_) * size_ * size_;
    table_.assign(total_points * 3, 0.0f);

    const float step = 1.0f / static_cast<float>(size_ - 1);
    size_t idx = 0;
    for (int b = 0; b < size_; ++b) {
        const float b_val = static_cast<float>(b) * step;
        for (int g = 0; g < size_; ++g) {
            const float g_val = static_cast<float>(g) * step;
            for (int r = 0; r < size_; ++r) {
                const float r_val = static_cast<float>(r) * step;
                table_[idx] = r_val;
                table_[idx + 1] = g_val;
                table_[idx + 2] = b_val;
                idx += 3;
            }
        }
    }
    is_identity_ = true;
    fast_table_64_.clear();
}

bool Lut3D::FromCubeText(const std::string& text, std::string* out_error) {
    std::istringstream iss(text);
    std::string line;
    int parsed_size = 0;
    std::string parsed_title = "CubeLUT";
    std::vector<float> values;

    while (std::getline(iss, line)) {
        const std::string trimmed = TrimLine(line);
        if (trimmed.empty() || trimmed[0] == '#') {
            continue;
        }
        if (trimmed.rfind("TITLE", 0) == 0 &&
            (trimmed.size() == 5 ||
             std::isspace(static_cast<unsigned char>(trimmed[5])))) {
            parsed_title = Unquote(TrimLine(trimmed.substr(5)));
            if (parsed_title.empty()) {
                parsed_title = "CubeLUT";
            }
            continue;
        }
        if (trimmed.rfind("LUT_3D_SIZE", 0) == 0 &&
            (trimmed.size() == 11 ||
             std::isspace(static_cast<unsigned char>(trimmed[11])))) {
            try {
                parsed_size = std::stoi(TrimLine(trimmed.substr(11)));
            } catch (...) {
                return SetError("Invalid LUT_3D_SIZE value.", out_error);
            }
            if (parsed_size < 2 || parsed_size > 256) {
                return SetError("LUT_3D_SIZE out of range [2, 256].", out_error);
            }
            values.reserve(
                static_cast<size_t>(parsed_size) * parsed_size * parsed_size *
                3);
            continue;
        }
        if (trimmed.rfind("DOMAIN_MIN", 0) == 0 ||
            trimmed.rfind("DOMAIN_MAX", 0) == 0 ||
            trimmed.rfind("LUT_1D_SIZE", 0) == 0) {
            continue;
        }

        std::istringstream row_ss(trimmed);
        float r = 0.0f;
        float g = 0.0f;
        float b = 0.0f;
        if (row_ss >> r >> g >> b) {
            values.push_back(std::clamp(r, 0.0f, 1.0f));
            values.push_back(std::clamp(g, 0.0f, 1.0f));
            values.push_back(std::clamp(b, 0.0f, 1.0f));
        }
    }

    if (parsed_size < 2) {
        return SetError("Missing or invalid LUT_3D_SIZE in .cube file.", out_error);
    }
    const size_t expected =
        static_cast<size_t>(parsed_size) * parsed_size * parsed_size * 3;
    if (values.size() < expected) {
        return SetError(
            "Incomplete .cube data: expected " +
                std::to_string(expected / 3) + " RGB entries, got " +
                std::to_string(values.size() / 3) + ".",
            out_error);
    }

    values.resize(expected);
    size_ = parsed_size;
    title_ = parsed_title;
    table_ = std::move(values);
    is_identity_ = false;
    RebuildFastTable();
    return true;
}

bool Lut3D::LoadCubeFile(const std::string& path, std::string* out_error) {
    std::ifstream fin(path);
    if (!fin.is_open()) {
        return SetError("Could not open .cube file: " + path, out_error);
    }
    std::ostringstream oss;
    oss << fin.rdbuf();
    if (!FromCubeText(oss.str(), out_error)) {
        return false;
    }
    if (title_ == "CubeLUT") {
        const std::string stem =
            std::filesystem::path(path).stem().string();
        if (!stem.empty()) {
            title_ = stem;
        }
    }
    return true;
}

std::string Lut3D::ToCubeText(const std::string& title_override) const {
    const std::string& active_title =
        title_override.empty() ? title_ : title_override;
    std::ostringstream oss;
    oss << "TITLE \"" << active_title << "\"\n";
    oss << "LUT_3D_SIZE " << size_ << "\n";
    oss << "DOMAIN_MIN 0.0 0.0 0.0\n";
    oss << "DOMAIN_MAX 1.0 1.0 1.0\n";
    oss << std::fixed << std::setprecision(6);
    for (size_t i = 0; i + 2 < table_.size(); i += 3) {
        oss << table_[i] << " " << table_[i + 1] << " " << table_[i + 2]
            << "\n";
    }
    return oss.str();
}

bool Lut3D::SaveCubeFile(
    const std::string& path,
    const std::string& title_override,
    std::string* out_error) const {
    std::error_code ec;
    const std::filesystem::path p(path);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream fout(path);
    if (!fout.is_open()) {
        return SetError("Could not write .cube file: " + path, out_error);
    }
    fout << ToCubeText(title_override);
    if (!fout.good()) {
        return SetError("Failed writing .cube file: " + path, out_error);
    }
    return true;
}

std::array<float, 3> Lut3D::Sample(float r, float g, float b) const {
    if (size_ < 2 || table_.size() < static_cast<size_t>(size_) * size_ * size_ * 3) {
        return {
            std::clamp(r, 0.0f, 1.0f),
            std::clamp(g, 0.0f, 1.0f),
            std::clamp(b, 0.0f, 1.0f)};
    }

    const float max_idx = static_cast<float>(size_ - 1);
    const float fr = std::clamp(r, 0.0f, 1.0f) * max_idx;
    const float fg = std::clamp(g, 0.0f, 1.0f) * max_idx;
    const float fb = std::clamp(b, 0.0f, 1.0f) * max_idx;

    const int r0 = std::min(static_cast<int>(fr), size_ - 2);
    const int g0 = std::min(static_cast<int>(fg), size_ - 2);
    const int b0 = std::min(static_cast<int>(fb), size_ - 2);
    const int r1 = r0 + 1;
    const int g1 = g0 + 1;
    const int b1 = b0 + 1;

    const float dr = fr - static_cast<float>(r0);
    const float dg = fg - static_cast<float>(g0);
    const float db = fb - static_cast<float>(b0);

    auto at = [this](int ri, int gi, int bi) -> std::array<float, 3> {
        const size_t idx =
            (static_cast<size_t>(bi) * size_ * size_ +
             static_cast<size_t>(gi) * size_ +
             static_cast<size_t>(ri)) *
            3;
        return {table_[idx], table_[idx + 1], table_[idx + 2]};
    };

    const auto c000 = at(r0, g0, b0);
    const auto c100 = at(r1, g0, b0);
    const auto c010 = at(r0, g1, b0);
    const auto c110 = at(r1, g1, b0);
    const auto c001 = at(r0, g0, b1);
    const auto c101 = at(r1, g0, b1);
    const auto c011 = at(r0, g1, b1);
    const auto c111 = at(r1, g1, b1);

    std::array<float, 3> out{0.0f, 0.0f, 0.0f};
    for (size_t c = 0; c < 3; ++c) {
        const float c00 = c000[c] + (c100[c] - c000[c]) * dr;
        const float c10 = c010[c] + (c110[c] - c010[c]) * dr;
        const float c01 = c001[c] + (c101[c] - c001[c]) * dr;
        const float c11 = c011[c] + (c111[c] - c011[c]) * dr;
        const float c0 = c00 + (c10 - c00) * dg;
        const float c1 = c01 + (c11 - c01) * dg;
        out[c] = std::clamp(c0 + (c1 - c0) * db, 0.0f, 1.0f);
    }
    return out;
}

std::vector<uint8_t> Lut3D::GenerateVisualizationRgba(
    int width,
    int height) const {
    const int w = std::max(16, width);
    const int h = std::max(1, height);
    std::vector<uint8_t> rgba(static_cast<size_t>(w) * h * 4, 255);

    constexpr int kSlices = 16;
    const int slice_w = std::max(1, w / kSlices);

    for (int s = 0; s < kSlices; ++s) {
        const int x_start = s * slice_w;
        const int x_end = std::min(w, (s + 1) * slice_w);
        const int curr_w = x_end - x_start;
        if (curr_w <= 0) {
            continue;
        }
        const float b_coord =
            static_cast<float>(s) / static_cast<float>(kSlices - 1);

        for (int y = 0; y < h; ++y) {
            const float g_coord = (h > 1)
                ? (1.0f - static_cast<float>(y) / static_cast<float>(h - 1))
                : 1.0f;
            for (int x = x_start; x < x_end; ++x) {
                const float r_coord = (curr_w > 1)
                    ? (static_cast<float>(x - x_start) /
                       static_cast<float>(curr_w - 1))
                    : 0.0f;
                const auto sampled = Sample(r_coord, g_coord, b_coord);
                const size_t px =
                    (static_cast<size_t>(y) * w + static_cast<size_t>(x)) * 4;
                rgba[px] = static_cast<uint8_t>(
                    std::lround(sampled[0] * 255.0f));
                rgba[px + 1] = static_cast<uint8_t>(
                    std::lround(sampled[1] * 255.0f));
                rgba[px + 2] = static_cast<uint8_t>(
                    std::lround(sampled[2] * 255.0f));
                rgba[px + 3] = 255;
            }
        }
    }
    return rgba;
}

void Lut3D::RebuildFastTable() {
    constexpr int kFastSize = 64;
    fast_table_64_.resize(
        static_cast<size_t>(kFastSize) * kFastSize * kFastSize * 3);
    constexpr float kInv = 1.0f / 63.0f;
    size_t out_idx = 0;
    for (int b = 0; b < kFastSize; ++b) {
        const float fb = static_cast<float>(b) * kInv;
        for (int g = 0; g < kFastSize; ++g) {
            const float fg = static_cast<float>(g) * kInv;
            for (int r = 0; r < kFastSize; ++r) {
                const float fr = static_cast<float>(r) * kInv;
                const auto s = Sample(fr, fg, fb);
                fast_table_64_[out_idx] =
                    static_cast<uint8_t>(std::lround(s[0] * 255.0f));
                fast_table_64_[out_idx + 1] =
                    static_cast<uint8_t>(std::lround(s[1] * 255.0f));
                fast_table_64_[out_idx + 2] =
                    static_cast<uint8_t>(std::lround(s[2] * 255.0f));
                out_idx += 3;
            }
        }
    }
}

void Lut3D::ApplyRgba(std::vector<uint8_t>& rgba) const {
    if (is_identity_ || fast_table_64_.empty()) {
        return;
    }
    const size_t total_bytes = rgba.size() & ~size_t(3);
    const uint8_t* lut = fast_table_64_.data();
    uint8_t* px = rgba.data();
    for (size_t i = 0; i < total_bytes; i += 4) {
        const size_t ri = px[i] >> 2;
        const size_t gi = px[i + 1] >> 2;
        const size_t bi = px[i + 2] >> 2;
        const size_t lut_idx = ((bi << 12) | (gi << 6) | ri) * 3;
        px[i] = lut[lut_idx];
        px[i + 1] = lut[lut_idx + 1];
        px[i + 2] = lut[lut_idx + 2];
    }
}

}  // namespace live_renderer
