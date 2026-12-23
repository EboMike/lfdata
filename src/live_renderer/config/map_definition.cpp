/**
 * @file map_definition.cpp
 * @brief Implementation of MapDefinition helpers and MapDefinitionLoader.
 */

#include "live_renderer/config/map_definition.hpp"
#include <filesystem>
#include <iostream>
#include <yaml-cpp/yaml.h>

namespace live_renderer {

namespace {

bool ReportMapError(
    const std::string& message,
    std::string* out_error = nullptr) {
    std::cerr << "[MapDefinitionLoader] Error: " << message << "\n";
    if (out_error) {
        *out_error = message;
    }
    return false;
}

std::string ResolveMapPath(
    const std::string& path_str,
    const std::string& base_dir) {
    if (path_str.empty()) {
        return "";
    }
    namespace fs = std::filesystem;
    fs::path p(path_str);
    if (p.is_relative() && !base_dir.empty()) {
        fs::path candidate = fs::path(base_dir) / p;
        if (fs::exists(candidate)) {
            return candidate.string();
        }
    }
    return path_str;
}

}  // namespace

const MapLocation* MapDefinition::FindLocation(const std::string& name) const {
    for (const auto& loc : locations) {
        if (loc.name == name) {
            return &loc;
        }
    }
    return nullptr;
}

std::array<float, 2> MapDefinition::MapToImageRect(
    const MapLocation& loc,
    const std::array<float, 4>& image_rect) {
    return {
        image_rect[0] + loc.x * image_rect[2],
        image_rect[1] + loc.y * image_rect[3]
    };
}

const ElementConfig* MapDefinition::FindTargetUserImage(
    const std::vector<ElementConfig>& elements,
    const std::string& image_name) {
    if (image_name.empty()) {
        return nullptr;
    }
    for (const auto& el : elements) {
        if ((el.type == "user_image" || el.type == "image") &&
            el.name == image_name) {
            return &el;
        }
        if (!el.elements.empty()) {
            if (const ElementConfig* found =
                    FindTargetUserImage(el.elements, image_name)) {
                return found;
            }
        }
    }
    return nullptr;
}

bool MapDefinitionLoader::LoadFromFile(
    const std::string& path,
    MapDefinition& out_def,
    std::string* out_error,
    const std::string& base_dir) {
    if (path.empty()) {
        return ReportMapError("Map definition file path is empty.", out_error);
    }
    const std::string resolved_path = ResolveMapPath(path, base_dir);
    if (!std::filesystem::exists(resolved_path)) {
        return ReportMapError(
            "Map definition file not found: " + resolved_path, out_error);
    }

    try {
        YAML::Node doc = YAML::LoadFile(resolved_path);
        const YAML::Node locations_node = doc["locations"];
        if (!locations_node || !locations_node.IsSequence()) {
            return ReportMapError(
                "Map definition must contain a 'locations' list: " +
                resolved_path,
                out_error);
        }

        MapDefinition parsed;
        parsed.locations.reserve(locations_node.size());
        for (size_t i = 0; i < locations_node.size(); ++i) {
            const YAML::Node& item = locations_node[i];
            if (!item.IsMap()) {
                return ReportMapError(
                    "Map location at index " + std::to_string(i) +
                    " must be a YAML map.",
                    out_error);
            }
            if (!item["name"] || !item["name"].IsScalar()) {
                return ReportMapError(
                    "Map location at index " + std::to_string(i) +
                    " is missing 'name'.",
                    out_error);
            }
            MapLocation loc;
            loc.name = item["name"].as<std::string>();
            if (loc.name.empty()) {
                return ReportMapError(
                    "Map location at index " + std::to_string(i) +
                    " has an empty 'name'.",
                    out_error);
            }
            if (!item["x"] || !item["y"]) {
                return ReportMapError(
                    "Map location '" + loc.name +
                    "' must specify both 'x' and 'y'.",
                    out_error);
            }
            loc.x = item["x"].as<float>();
            loc.y = item["y"].as<float>();
            if (loc.x < 0.0f || loc.x > 1.0f ||
                loc.y < 0.0f || loc.y > 1.0f) {
                return ReportMapError(
                    "Map location '" + loc.name +
                    "' coordinates must be between 0.0 and 1.0.",
                    out_error);
            }
            parsed.locations.push_back(std::move(loc));
        }

        out_def = std::move(parsed);
        return true;
    } catch (const YAML::Exception& e) {
        return ReportMapError(
            "Failed to parse map definition '" + resolved_path + "': " +
            e.what(),
            out_error);
    } catch (const std::exception& e) {
        return ReportMapError(
            "Failed to load map definition '" + resolved_path + "': " +
            e.what(),
            out_error);
    } catch (...) {
        return ReportMapError(
            "Unknown error loading map definition '" + resolved_path + "'.",
            out_error);
    }
}

}  // namespace live_renderer
