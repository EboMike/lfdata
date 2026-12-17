#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <gtest/gtest.h>
#include <imgui.h>
#include "live_renderer/config/config_serializer.hpp"
#include "live_renderer/config/map_definition.hpp"
#include "live_renderer/windows/element_property_inspector.hpp"
#include "live_renderer/windows/ui_editor_constants.hpp"
#include "live_renderer/windows/visualization_window.hpp"

namespace live_renderer {
namespace {

class ScopedTempFile {
public:
    explicit ScopedTempFile(const std::string& filename)
        : path_(filename) {}
    ~ScopedTempFile() {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }

    void Write(const std::string& contents) const {
        std::ofstream fout(path_);
        fout << contents;
    }

    const std::string& Path() const { return path_; }

private:
    std::string path_;
};

TEST(MapDefinitionTest, LoadsExampleMapDefinitionFile) {
    MapDefinition def;
    std::string err;
    ASSERT_TRUE(MapDefinitionLoader::LoadFromFile(
        "configs/maps/example_map.example.yaml", def, &err))
        << err;
    EXPECT_GE(def.locations.size(), 3u);

    const MapLocation* red = def.FindLocation("Red Base");
    ASSERT_NE(red, nullptr);
    EXPECT_FLOAT_EQ(red->x, 0.12f);
    EXPECT_FLOAT_EQ(red->y, 0.25f);

    const MapLocation* center = def.FindLocation("Center Beacon");
    ASSERT_NE(center, nullptr);
    EXPECT_FLOAT_EQ(center->x, 0.50f);
    EXPECT_FLOAT_EQ(center->y, 0.50f);

    EXPECT_EQ(def.FindLocation("Nonexistent"), nullptr);
}

TEST(MapDefinitionTest, MapsNormalizedCoordinatesToImageRect) {
    const std::array<float, 4> img_rect{100.0f, 200.0f, 400.0f, 300.0f};

    const MapLocation top_left{"TL", 0.0f, 0.0f};
    const auto tl_px = MapDefinition::MapToImageRect(top_left, img_rect);
    EXPECT_FLOAT_EQ(tl_px[0], 100.0f);
    EXPECT_FLOAT_EQ(tl_px[1], 200.0f);

    const MapLocation bottom_right{"BR", 1.0f, 1.0f};
    const auto br_px = MapDefinition::MapToImageRect(bottom_right, img_rect);
    EXPECT_FLOAT_EQ(br_px[0], 500.0f);
    EXPECT_FLOAT_EQ(br_px[1], 500.0f);

    const MapLocation mid{"Mid", 0.25f, 0.75f};
    const auto mid_px = MapDefinition::MapToImageRect(mid, img_rect);
    EXPECT_FLOAT_EQ(mid_px[0], 200.0f);
    EXPECT_FLOAT_EQ(mid_px[1], 425.0f);
}

TEST(MapDefinitionTest, FindsTargetUserImageByName) {
    ElementConfig text_el;
    text_el.type = "user_text";
    text_el.name = "arena_map";

    ElementConfig img_el;
    img_el.type = "user_image";
    img_el.name = "arena_map";
    img_el.image_file = "assets/map.png";

    std::vector<ElementConfig> elements{text_el, img_el};
    const ElementConfig* found =
        MapDefinition::FindTargetUserImage(elements, "arena_map");
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->type, "user_image");
    EXPECT_EQ(found->image_file, "assets/map.png");

    EXPECT_EQ(MapDefinition::FindTargetUserImage(elements, "missing"), nullptr);
    EXPECT_EQ(MapDefinition::FindTargetUserImage(elements, ""), nullptr);
}

TEST(MapDefinitionTest, RejectsInvalidMapDefinitions) {
    MapDefinition def;
    std::string err;

    EXPECT_FALSE(MapDefinitionLoader::LoadFromFile(
        "nonexistent_map_file_12345.yaml", def, &err));
    EXPECT_FALSE(err.empty());

    ScopedTempFile bad_coords("test_bad_map_coords.yaml");
    bad_coords.Write(
        "locations:\n"
        "  - name: \"Out of Bounds\"\n"
        "    x: 1.2\n"
        "    y: 0.5\n");
    EXPECT_FALSE(MapDefinitionLoader::LoadFromFile(
        bad_coords.Path(), def, &err));
    EXPECT_NE(err.find("0.0 and 1.0"), std::string::npos);

    ScopedTempFile neg_coords("test_neg_map_coords.yaml");
    neg_coords.Write(
        "locations:\n"
        "  - name: \"Negative\"\n"
        "    x: -0.1\n"
        "    y: 0.5\n");
    EXPECT_FALSE(MapDefinitionLoader::LoadFromFile(
        neg_coords.Path(), def, &err));

    ScopedTempFile empty_name("test_empty_name_map.yaml");
    empty_name.Write(
        "locations:\n"
        "  - name: \"\"\n"
        "    x: 0.5\n"
        "    y: 0.5\n");
    EXPECT_FALSE(MapDefinitionLoader::LoadFromFile(
        empty_name.Path(), def, &err));
}

TEST(MapDefinitionTest, SerializesAndDeserializesMapAndNamedImageElements) {
    UIConfig config;
    WindowConfig win;
    win.id = 1;
    win.title = "Map Window";

    ElementConfig img;
    img.type = "user_image";
    img.name = "arena_map_img";
    img.image_file = "assets/arena.png";
    img.rect = {0.1f, 0.1f, 0.5f, 0.8f};

    ElementConfig map_el;
    map_el.type = "map";
    map_el.name = "arena_map_overlay";
    map_el.rect = {0.1f, 0.1f, 0.5f, 0.8f};
    map_el.map_definition_file = "configs/maps/example_map.example.yaml";
    map_el.map_image_name = "arena_map_img";

    SceneConfig scene;
    scene.id = 1;
    scene.name = "Map Scene";
    scene.elements.push_back(img);
    scene.elements.push_back(map_el);
    win.scene_id = 1;
    config.scenes.push_back(scene);
    config.windows.push_back(win);

    ScopedTempFile cfg_file("test_map_ui_config.yaml");
    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(cfg_file.Path(), config));

    UIConfig loaded;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(cfg_file.Path(), loaded));
    ASSERT_EQ(loaded.windows.size(), 1u);
    ASSERT_EQ(loaded.scenes.size(), 1u);
    ASSERT_EQ(loaded.scenes[0].elements.size(), 2u);

    EXPECT_EQ(loaded.scenes[0].elements[0].name, "arena_map_img");
    EXPECT_EQ(loaded.scenes[0].elements[1].type, "map");
    EXPECT_EQ(loaded.scenes[0].elements[1].name, "arena_map_overlay");
    EXPECT_EQ(
        loaded.scenes[0].elements[1].map_definition_file,
        "configs/maps/example_map.example.yaml");
    EXPECT_EQ(loaded.scenes[0].elements[1].map_image_name, "arena_map_img");
}

TEST(MapDefinitionTest, MapIsRegisteredInTopLevelElementsAndRendersInInspector) {
    bool found_in_top_level = std::any_of(
        std::begin(kTopLevelElementTypes),
        std::end(kTopLevelElementTypes),
        [](const char* t) { return std::string(t) == "map"; });
    EXPECT_TRUE(found_in_top_level);

    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1024.0f, 768.0f);
    unsigned char* pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    UIConfig ui_cfg;
    SceneConfig scene;
    scene.id = 1;
    scene.name = "Map Scene";
    WindowConfig win;
    win.id = 1;
    win.scene_id = 1;
    ElementConfig img;
    img.type = "user_image";
    img.name = "arena_img";
    ElementConfig map_el;
    map_el.type = "map";
    map_el.map_definition_file = "configs/maps/example_map.example.yaml";
    map_el.map_image_name = "arena_img";
    scene.elements = {img, map_el};
    ui_cfg.scenes.push_back(scene);
    ui_cfg.windows.push_back(win);

    ElementPropertyInspector inspector;
    ImGui::NewFrame();
    ImGui::Begin("TestInspector");
    inspector.Render(ui_cfg.scenes[0].elements[1], ui_cfg, {}, {}, 0);
    ImGui::End();
    ImGui::Render();

    ImGui::DestroyContext(ctx);

    VisualizationWindow viz(win, ui_cfg);
    GameStateSnapshot state;
    RenderBatch batch = viz.GenerateBatch(state, 1000);
    EXPECT_TRUE(batch.commands.empty());
}

}  // namespace
}  // namespace live_renderer
