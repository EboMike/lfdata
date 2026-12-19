/**
 * @file lut_3d.hpp
 * @brief 3D Color Look-Up Table (LUT) parsing, serialization, and visualization.
 *
 * Provides the Lut3D class for loading and saving Adobe .cube 3D LUT files,
 * evaluating trilinear color lookups, and generating a 2D strip preview image
 * for the Color Correction editor.
 */

#ifndef LIVE_RENDERER_COLOR_LUT_3D_HPP_
#define LIVE_RENDERER_COLOR_LUT_3D_HPP_

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace live_renderer {

/**
 * @brief Manages a 3D Color Look-Up Table with .cube I/O and preview rendering.
 */
class Lut3D {
public:
    static constexpr int kDefaultSize = 17;

    explicit Lut3D(int size = kDefaultSize);

    void ResetToIdentity(int size = kDefaultSize);

    int GetSize() const { return size_; }
    const std::string& GetTitle() const { return title_; }
    void SetTitle(const std::string& title) { title_ = title; }
    const std::vector<float>& GetTable() const { return table_; }

    bool FromCubeText(
        const std::string& text,
        std::string* out_error = nullptr);
    bool LoadCubeFile(
        const std::string& path,
        std::string* out_error = nullptr);

    std::string ToCubeText(const std::string& title_override = "") const;
    bool SaveCubeFile(
        const std::string& path,
        const std::string& title_override = "",
        std::string* out_error = nullptr) const;

    /**
     * @brief Evaluates the 3D LUT at normalized [0, 1] RGB coordinates.
     */
    std::array<float, 3> Sample(float r, float g, float b) const;

    /**
     * @brief Applies this 3D LUT in-place to an RGBA8 pixel buffer.
     */
    void ApplyRgba(std::vector<uint8_t>& rgba) const;
    bool IsIdentity() const { return is_identity_; }

    /**
     * @brief Generates an RGBA8 2D strip visualization (16 Blue slices).
     *
     * Matches lfdata's Lut3D.generate_visualization_image layout: 16 horizontal
     * slices for Blue [0..1], with Red across X [0..1] and Green [1..0] down Y.
     */
    std::vector<uint8_t> GenerateVisualizationRgba(
        int width = 272,
        int height = 64) const;

private:
    void RebuildFastTable();

    int size_ = kDefaultSize;
    std::string title_ = "Identity";
    std::vector<float> table_;  // size^3 * 3 floats in [0, 1], R fastest
    std::vector<uint8_t> fast_table_64_;  // 64^3 * 3 pre-sampled RGB8 table
    bool is_identity_ = true;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_COLOR_LUT_3D_HPP_
