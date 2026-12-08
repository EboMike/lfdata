/**
 * @file map_definition.hpp
 * @brief Data model and YAML loader for arena map definitions.
 *
 * Defines MapLocation and MapDefinition structures representing named
 * normalized (0.0 to 1.0) coordinates on a referenced user_image element,
 * along with MapDefinitionLoader for parsing map definition YAML files.
 */

#ifndef LIVE_RENDERER_CONFIG_MAP_DEFINITION_HPP_
#define LIVE_RENDERER_CONFIG_MAP_DEFINITION_HPP_

#include <array>
#include <string>
#include <vector>
#include "live_renderer/config/ui_config.hpp"

namespace live_renderer {

/**
 * @brief Named coordinate on a map image in normalized [0.0, 1.0] space.
 *
 * (0.0, 0.0) corresponds to the top-left of the referenced user_image element,
 * and (1.0, 1.0) corresponds to its bottom-right.
 */
struct MapLocation {
    std::string name;
    float x = 0.0f;
    float y = 0.0f;

    bool operator==(const MapLocation&) const = default;
};

/**
 * @brief Parsed map definition containing a list of named map locations.
 */
struct MapDefinition {
    std::vector<MapLocation> locations;

    /**
     * @brief Finds a location by exact name.
     *
     * @param name Location name to look up.
     * @return Pointer to matching MapLocation, or nullptr if not found.
     */
    const MapLocation* FindLocation(const std::string& name) const;

    /**
     * @brief Maps a location's normalized [0.0, 1.0] coordinates into the
     *        coordinate space of a target rectangle [x, y, width, height].
     *
     * @param loc Map location with x and y in [0.0, 1.0].
     * @param image_rect Target rectangle [x, y, width, height].
     * @return Mapped [x, y] coordinates inside image_rect.
     */
    static std::array<float, 2> MapToImageRect(
        const MapLocation& loc,
        const std::array<float, 4>& image_rect);

    /**
     * @brief Finds the referenced user_image element by name in an element list.
     *
     * @param elements List of elements in a window.
     * @param image_name Name of the target user_image element.
     * @return Pointer to matching ElementConfig, or nullptr if not found.
     */
    static const ElementConfig* FindTargetUserImage(
        const std::vector<ElementConfig>& elements,
        const std::string& image_name);

    bool operator==(const MapDefinition&) const = default;
};

/**
 * @brief Loads and validates map definition YAML files.
 */
class MapDefinitionLoader {
public:
    /**
     * @brief Loads a MapDefinition from a YAML file.
     *
     * @param path Path to the map definition YAML file.
     * @param out_def Output MapDefinition populated on success.
     * @param out_error Optional error message output on failure.
     * @param base_dir Optional base directory for resolving relative paths.
     * @return True if loaded and validated successfully, false otherwise.
     */
    static bool LoadFromFile(
        const std::string& path,
        MapDefinition& out_def,
        std::string* out_error = nullptr,
        const std::string& base_dir = "");
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_CONFIG_MAP_DEFINITION_HPP_
