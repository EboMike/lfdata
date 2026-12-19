#include <gtest/gtest.h>
#include <filesystem>
#include <string>
#include "live_renderer/color/lut_3d.hpp"

using namespace live_renderer;

TEST(Lut3DTest, IdentityLutSamplesUnchangedAndVisualizes) {
    Lut3D lut(17);
    EXPECT_EQ(lut.GetSize(), 17);
    EXPECT_EQ(lut.GetTitle(), "Identity");
    EXPECT_EQ(lut.GetTable().size(), 17u * 17u * 17u * 3u);

    const auto s1 = lut.Sample(0.25f, 0.50f, 0.75f);
    EXPECT_NEAR(s1[0], 0.25f, 1e-4f);
    EXPECT_NEAR(s1[1], 0.50f, 1e-4f);
    EXPECT_NEAR(s1[2], 0.75f, 1e-4f);

    const auto rgba = lut.GenerateVisualizationRgba(128, 32);
    ASSERT_EQ(rgba.size(), 128u * 32u * 4u);
    // Top-left pixel of first slice (b=0, r=0, g=1): (0, 255, 0, 255)
    EXPECT_EQ(rgba[0], 0);
    EXPECT_EQ(rgba[1], 255);
    EXPECT_EQ(rgba[2], 0);
    EXPECT_EQ(rgba[3], 255);
}

TEST(Lut3DTest, CubeFileRoundTripAndSampling) {
    const std::string cube_text =
        "# Test 2x2x2 LUT\n"
        "TITLE \"WarmBoost\"\n"
        "LUT_3D_SIZE 2\n"
        "DOMAIN_MIN 0.0 0.0 0.0\n"
        "DOMAIN_MAX 1.0 1.0 1.0\n"
        "0.1 0.0 0.0\n"
        "1.0 0.0 0.0\n"
        "0.1 1.0 0.0\n"
        "1.0 1.0 0.0\n"
        "0.1 0.0 0.8\n"
        "1.0 0.0 0.8\n"
        "0.1 1.0 0.8\n"
        "1.0 1.0 0.8\n";

    Lut3D lut;
    std::string err;
    ASSERT_TRUE(lut.FromCubeText(cube_text, &err)) << err;
    EXPECT_EQ(lut.GetSize(), 2);
    EXPECT_EQ(lut.GetTitle(), "WarmBoost");

    const auto s = lut.Sample(0.0f, 0.5f, 1.0f);
    EXPECT_NEAR(s[0], 0.1f, 1e-4f);
    EXPECT_NEAR(s[1], 0.5f, 1e-4f);
    EXPECT_NEAR(s[2], 0.8f, 1e-4f);

    const std::filesystem::path tmp_path =
        "test_lut_roundtrip_temp/sub/test.cube";
    std::filesystem::remove_all("test_lut_roundtrip_temp");
    ASSERT_TRUE(lut.SaveCubeFile(tmp_path.string(), "", &err)) << err;

    Lut3D reloaded;
    ASSERT_TRUE(reloaded.LoadCubeFile(tmp_path.string(), &err)) << err;
    EXPECT_EQ(reloaded.GetSize(), 2);
    EXPECT_EQ(reloaded.GetTitle(), "WarmBoost");
    const auto s2 = reloaded.Sample(0.0f, 0.5f, 1.0f);
    EXPECT_NEAR(s2[0], 0.1f, 1e-4f);
    EXPECT_NEAR(s2[1], 0.5f, 1e-4f);
    EXPECT_NEAR(s2[2], 0.8f, 1e-4f);

    // ApplyRgba transforms pixel buffers in-place
    std::vector<uint8_t> rgba = {0, 128, 255, 200};
    lut.ApplyRgba(rgba);
    EXPECT_EQ(rgba[0], 26);   // 0.1 * 255
    EXPECT_NEAR(rgba[1], 128, 3);  // ~0.5 * 255 (6-bit fast LUT)
    EXPECT_EQ(rgba[2], 204);  // 0.8 * 255
    EXPECT_EQ(rgba[3], 200);  // alpha preserved

    std::filesystem::remove_all("test_lut_roundtrip_temp");
}
