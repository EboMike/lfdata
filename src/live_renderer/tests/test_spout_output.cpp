#include <gtest/gtest.h>
#include "live_renderer/config/ui_config.hpp"
#include "live_renderer/render/spout_output.hpp"

namespace live_renderer {
namespace {

TEST(SpoutOutputTest, ResolveSenderNamePrefersExplicitSpoutName) {
    WindowConfig cfg;
    cfg.id = 3;
    cfg.title = "Main Window";
    cfg.spout_source_name = "LF Overlay Feed";

    EXPECT_EQ(SpoutOutput::ResolveSenderName(cfg), "LF Overlay Feed");
}

TEST(SpoutOutputTest, ResolveSenderNameFallsBackToWindowTitle) {
    WindowConfig cfg;
    cfg.id = 3;
    cfg.title = "Main Window";
    cfg.spout_source_name = "";

    EXPECT_EQ(SpoutOutput::ResolveSenderName(cfg), "Main Window");
}

TEST(SpoutOutputTest, ResolveSenderNameFallsBackToWindowIdWhenTitleEmpty) {
    WindowConfig cfg;
    cfg.id = 7;
    cfg.title = "";
    cfg.spout_source_name = "";

    EXPECT_EQ(
        SpoutOutput::ResolveSenderName(cfg), "LF Live Renderer - Window 7");
}

TEST(SpoutOutputTest, StartsInactiveAndIgnoresDisabledOrInvalidFrames) {
    SpoutOutput output;
    EXPECT_FALSE(output.IsActive());
    EXPECT_TRUE(output.GetActiveName().empty());

    EXPECT_FALSE(output.SendFrame(false, "MySpout", 1280, 720));
    EXPECT_FALSE(output.IsActive());

    EXPECT_FALSE(output.SendFrame(true, "MySpout", 0, 720));
    EXPECT_FALSE(output.IsActive());

    EXPECT_FALSE(output.SendFrame(true, "MySpout", 1280, -1));
    EXPECT_FALSE(output.IsActive());

    EXPECT_FALSE(output.SendFrame(true, "", 1280, 720));
    EXPECT_FALSE(output.IsActive());

    output.Release();
    EXPECT_FALSE(output.IsActive());
    EXPECT_TRUE(output.GetActiveName().empty());
}

}  // namespace
}  // namespace live_renderer
