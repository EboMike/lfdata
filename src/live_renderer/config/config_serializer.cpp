/**
 * @file config_serializer.cpp
 * @brief Implementation of ConfigSerializer for YAML loading and saving.
 */

#include "live_renderer/config/config_serializer.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unordered_set>
#include <yaml-cpp/yaml.h>

namespace live_renderer {

namespace {

bool ReportConfigError(
    const std::string& message,
    std::string* out_error = nullptr) {
    std::cerr << "[ConfigSerializer] Error: " << message << "\n";
    if (out_error) {
        *out_error = message;
    }
    return false;
}

std::string NormalizeConfigFileReference(
    const std::string& file_path,
    const std::string& config_path) {
    if (file_path.empty()) {
        return "";
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path target(file_path);
    fs::path cfg(config_path);
    fs::path base_dir = cfg.has_parent_path() ? cfg.parent_path() : fs::path(".");

    fs::path rel = fs::relative(target, base_dir, ec);
    if (!ec && !rel.empty() && *rel.begin() != "..") {
        return rel.generic_string();
    }
    return target.generic_string();
}

std::string ResolveFromCallerDirFallback(
    const std::string& ref_path,
    const std::filesystem::path& cfg_dir,
    const std::string& caller_dir) {
    namespace fs = std::filesystem;
    const fs::path p = fs::u8path(ref_path);
    if (!caller_dir.empty()) {
        return (fs::u8path(caller_dir) / p).lexically_normal().generic_string();
    }
    if (!cfg_dir.empty()) {
        return (cfg_dir / p).lexically_normal().generic_string();
    }
    return ref_path;
}

}  // namespace

bool ConfigSerializer::IsStreamUrl(const std::string& value) {
    return value.find("://") != std::string::npos;
}

std::string ConfigSerializer::ResolvePathReference(
    const std::string& ref_path,
    const std::string& config_path,
    const std::string& caller_dir) {
    if (ref_path.empty() || IsStreamUrl(ref_path)) {
        return ref_path;
    }
    namespace fs = std::filesystem;
    const fs::path p = fs::u8path(ref_path);
    if (p.is_absolute()) {
        return ref_path;
    }

    std::error_code ec;
    const fs::path cfg = fs::u8path(config_path);
    const fs::path cfg_dir = cfg.has_parent_path() ? cfg.parent_path() : fs::path();
    if (!cfg_dir.empty()) {
        const fs::path cfg_candidate = cfg_dir / p;
        if (fs::exists(cfg_candidate, ec)) {
            return cfg_candidate.lexically_normal().generic_string();
        }
    }
    if (!caller_dir.empty()) {
        const fs::path caller_candidate = fs::u8path(caller_dir) / p;
        if (fs::exists(caller_candidate, ec)) {
            return caller_candidate.lexically_normal().generic_string();
        }
    }
    if (fs::exists(p, ec)) {
        return p.lexically_normal().generic_string();
    }
    const fs::path parent_candidate = fs::path("..") / p;
    if (fs::exists(parent_candidate, ec)) {
        return parent_candidate.lexically_normal().generic_string();
    }
    const fs::path grandparent_candidate = fs::path("../..") / p;
    if (fs::exists(grandparent_candidate, ec)) {
        return grandparent_candidate.lexically_normal().generic_string();
    }
    return ResolveFromCallerDirFallback(ref_path, cfg_dir, caller_dir);
}

void ConfigSerializer::ResolveGlobalConfigPaths(
    GlobalConfig& config,
    const std::string& config_path,
    const std::string& caller_dir) {
    config.ui_config_file =
        ResolvePathReference(config.ui_config_file, config_path, caller_dir);
    config.preferences_file =
        ResolvePathReference(config.preferences_file, config_path, caller_dir);
    for (auto& feed : config.feeds) {
        if (!feed.url.empty() && !IsStreamUrl(feed.url)) {
            feed.url = ResolvePathReference(feed.url, config_path, caller_dir);
        }
    }
}

bool ConfigSerializer::LoadGlobalConfig(
    const std::string& path,
    GlobalConfig& out_config,
    std::string* out_error) {
    if (!std::filesystem::exists(path)) {
        return ReportConfigError(
            "Global config file not found: " + path, out_error);
    }
    try {
        YAML::Node doc = YAML::LoadFile(path);
        if (doc["server"]) {
            auto server = doc["server"];
            if (server["host"]) out_config.host = server["host"].as<std::string>();
            if (server["port"]) out_config.port = server["port"].as<int>();
        }
        if (doc["ui_config_file"]) {
            out_config.ui_config_file = doc["ui_config_file"].as<std::string>();
        }
        if (doc["preferences_file"]) {
            out_config.preferences_file = doc["preferences_file"].as<std::string>();
        }
        if (doc["default_profile_picture_url"]) {
            out_config.default_profile_picture_url =
                doc["default_profile_picture_url"].as<std::string>();
        }
        if (doc["latency_ms"]) {
            out_config.latency_ms = doc["latency_ms"].as<int64_t>();
        }
        if (doc["stream_realtime_delay"]) {
            out_config.stream_realtime_delay =
                doc["stream_realtime_delay"].as<bool>();
        }
        if (doc["stream_latency_ms"]) {
            out_config.stream_latency_ms = std::max<int64_t>(
                0, doc["stream_latency_ms"].as<int64_t>());
        }
        if (doc["replay_enabled"]) {
            out_config.replay_enabled = doc["replay_enabled"].as<bool>();
        }
        if (doc["replay_buffer_seconds"]) {
            out_config.replay_buffer_seconds = std::clamp(
                doc["replay_buffer_seconds"].as<int>(),
                GlobalConfig::kMinReplayBufferSeconds,
                GlobalConfig::kMaxReplayBufferSeconds);
        }
        if (doc["vsync_enabled"]) {
            out_config.vsync_enabled = doc["vsync_enabled"].as<bool>();
        }
        if (doc["target_fps"]) {
            out_config.target_fps = std::clamp(
                doc["target_fps"].as<int>(),
                GlobalConfig::kMinTargetFps,
                GlobalConfig::kMaxTargetFps);
        }
        out_config.feeds.clear();
        if (doc["feeds"] && doc["feeds"].IsSequence()) {
            for (const auto& feed_node : doc["feeds"]) {
                FeedConfig feed;
                if (feed_node["name"]) {
                    feed.name = feed_node["name"].as<std::string>();
                }
                if (feed_node["url"]) {
                    feed.url = feed_node["url"].as<std::string>();
                }
                if (feed_node["latency_ms"]) {
                    feed.latency_ms = feed_node["latency_ms"].as<int64_t>();
                }
                if (feed_node["focus_player_index"]) {
                    feed.focus_player_index = std::max(
                        -1, feed_node["focus_player_index"].as<int>());
                }
                if (feed_node["color_profile_id"]) {
                    const int cpid = feed_node["color_profile_id"].as<int>();
                    feed.color_profile_id = (cpid > 0) ? cpid : -1;
                }
                if (feed_node["volume"]) {
                    feed.volume = std::max(0.0f, feed_node["volume"].as<float>());
                }
                if (!feed.name.empty() || !feed.url.empty()) {
                    out_config.feeds.push_back(std::move(feed));
                }
            }
        }
        out_config.sound_mixes.clear();
        if (doc["sound_mixes"] && doc["sound_mixes"].IsSequence()) {
            for (const auto& mix_node : doc["sound_mixes"]) {
                SoundMixConfig mix;
                if (mix_node["name"]) {
                    mix.name = mix_node["name"].as<std::string>();
                }
                if (mix_node["feed_volumes"] &&
                    mix_node["feed_volumes"].IsMap()) {
                    for (const auto& kv : mix_node["feed_volumes"]) {
                        const std::string fname = kv.first.as<std::string>();
                        const float fvol = std::max(0.0f, kv.second.as<float>());
                        if (!fname.empty()) {
                            mix.feed_volumes[fname] = fvol;
                        }
                    }
                }
                if (!mix.name.empty()) {
                    out_config.sound_mixes.push_back(std::move(mix));
                }
            }
        }
        out_config.color_profiles.clear();
        if (doc["color_profiles"] && doc["color_profiles"].IsSequence()) {
            for (const auto& cp_node : doc["color_profiles"]) {
                ColorProfileConfig cp;
                if (cp_node["id"]) {
                    cp.id = cp_node["id"].as<int>();
                }
                if (cp_node["name"]) {
                    cp.name = cp_node["name"].as<std::string>();
                }
                if (cp.id > 0) {
                    out_config.color_profiles.push_back(std::move(cp));
                }
            }
        }
        return true;
    } catch (const YAML::Exception& e) {
        return ReportConfigError(
            "Failed to parse global config '" + path + "': " + e.what(),
            out_error);
    } catch (const std::exception& e) {
        return ReportConfigError(
            "Failed to load global config '" + path + "': " + e.what(),
            out_error);
    } catch (...) {
        return ReportConfigError(
            "Unknown error loading global config '" + path + "'.",
            out_error);
    }
}

bool ConfigSerializer::SaveGlobalConfig(const std::string& path, const GlobalConfig& config) {
    try {
        YAML::Emitter out;
        out << YAML::BeginMap;
        out << YAML::Key << "server" << YAML::Value << YAML::BeginMap;
        out << YAML::Key << "host" << YAML::Value << config.host;
        out << YAML::Key << "port" << YAML::Value << config.port;
        out << YAML::EndMap;
        out << YAML::Key << "ui_config_file" << YAML::Value
            << NormalizeConfigFileReference(config.ui_config_file, path);
        out << YAML::Key << "preferences_file" << YAML::Value
            << NormalizeConfigFileReference(config.preferences_file, path);
        out << YAML::Key << "default_profile_picture_url" << YAML::Value
            << config.default_profile_picture_url;
        out << YAML::Key << "latency_ms" << YAML::Value << config.latency_ms;
        if (config.stream_realtime_delay) {
            out << YAML::Key << "stream_realtime_delay" << YAML::Value
                << config.stream_realtime_delay;
        }
        if (config.stream_latency_ms > 0) {
            out << YAML::Key << "stream_latency_ms" << YAML::Value
                << config.stream_latency_ms;
        }
        if (config.replay_enabled) {
            out << YAML::Key << "replay_enabled" << YAML::Value
                << config.replay_enabled;
        }
        if (config.replay_buffer_seconds !=
            GlobalConfig::kDefaultReplayBufferSeconds) {
            out << YAML::Key << "replay_buffer_seconds" << YAML::Value
                << std::clamp(
                       config.replay_buffer_seconds,
                       GlobalConfig::kMinReplayBufferSeconds,
                       GlobalConfig::kMaxReplayBufferSeconds);
        }
        if (!config.vsync_enabled) {
            out << YAML::Key << "vsync_enabled" << YAML::Value
                << config.vsync_enabled;
        }
        if (config.target_fps != GlobalConfig::kDefaultTargetFps) {
            out << YAML::Key << "target_fps" << YAML::Value
                << std::clamp(
                       config.target_fps,
                       GlobalConfig::kMinTargetFps,
                       GlobalConfig::kMaxTargetFps);
        }
        if (!config.feeds.empty()) {
            out << YAML::Key << "feeds" << YAML::Value << YAML::BeginSeq;
            for (const auto& feed : config.feeds) {
                out << YAML::BeginMap;
                out << YAML::Key << "name" << YAML::Value << feed.name;
                out << YAML::Key << "url" << YAML::Value
                    << (IsStreamUrl(feed.url)
                            ? feed.url
                            : NormalizeConfigFileReference(feed.url, path));
                out << YAML::Key << "latency_ms" << YAML::Value
                    << feed.latency_ms;
                if (feed.focus_player_index >= 0) {
                    out << YAML::Key << "focus_player_index" << YAML::Value
                        << feed.focus_player_index;
                }
                if (feed.color_profile_id >= 0) {
                    out << YAML::Key << "color_profile_id" << YAML::Value
                        << feed.color_profile_id;
                }
                if (feed.volume != 1.0f) {
                    out << YAML::Key << "volume" << YAML::Value
                        << std::max(0.0f, feed.volume);
                }
                out << YAML::EndMap;
            }
            out << YAML::EndSeq;
        }
        if (!config.sound_mixes.empty()) {
            out << YAML::Key << "sound_mixes" << YAML::Value << YAML::BeginSeq;
            for (const auto& mix : config.sound_mixes) {
                out << YAML::BeginMap;
                out << YAML::Key << "name" << YAML::Value << mix.name;
                out << YAML::Key << "feed_volumes" << YAML::Value
                    << YAML::BeginMap;
                for (const auto& [fname, fvol] : mix.feed_volumes) {
                    out << YAML::Key << fname << YAML::Value
                        << std::max(0.0f, fvol);
                }
                out << YAML::EndMap;
                out << YAML::EndMap;
            }
            out << YAML::EndSeq;
        }
        if (!config.color_profiles.empty()) {
            out << YAML::Key << "color_profiles" << YAML::Value << YAML::BeginSeq;
            for (const auto& cp : config.color_profiles) {
                out << YAML::BeginMap;
                out << YAML::Key << "id" << YAML::Value << cp.id;
                out << YAML::Key << "name" << YAML::Value << cp.name;
                out << YAML::EndMap;
            }
            out << YAML::EndSeq;
        }
        out << YAML::EndMap;

        std::ofstream fout(path);
        if (!fout.is_open()) {
            return ReportConfigError(
                "Failed to open global config for writing: " + path);
        }
        fout << out.c_str() << "\n";
        return true;
    } catch (const std::exception& e) {
        return ReportConfigError(
            "Failed to save global config '" + path + "': " + e.what());
    } catch (...) {
        return ReportConfigError(
            "Unknown error saving global config '" + path + "'.");
    }
}

static void ParseBackgroundConfigNode(
    const YAML::Node& bg, BackgroundConfig& out_bg) {
    out_bg.enabled = true;
    if (bg["enabled"]) {
        out_bg.enabled = bg["enabled"].as<bool>();
    }
    if (bg["color"]) {
        out_bg.color = bg["color"].as<std::string>();
    }
    if (bg["image_file"]) {
        out_bg.image_file = bg["image_file"].as<std::string>();
    }
    if (bg["movie_file"]) {
        out_bg.movie_file = bg["movie_file"].as<std::string>();
    }
    if (bg["fit"]) {
        out_bg.fit = bg["fit"].as<std::string>();
    }
    if (bg["zoom"]) {
        out_bg.zoom = bg["zoom"].as<float>();
    }
    if (bg["zoom_anchor_x"]) {
        out_bg.zoom_anchor_x = bg["zoom_anchor_x"].as<float>();
    }
    if (bg["zoom_anchor_y"]) {
        out_bg.zoom_anchor_y = bg["zoom_anchor_y"].as<float>();
    }
    if (bg["aliasing"]) {
        out_bg.aliasing = bg["aliasing"].as<std::string>();
    }
    if (bg["playback_speed"]) {
        out_bg.playback_speed = bg["playback_speed"].as<float>();
    }
    if (bg["tint_team_color"]) {
        out_bg.tint_team_color = bg["tint_team_color"].as<float>();
    }
    if (bg["opacity"]) {
        out_bg.opacity = bg["opacity"].as<float>();
    }
    if (bg["corner_radius"]) {
        out_bg.corner_radius = bg["corner_radius"].as<float>();
    }
}

static void ParseInsetsNode(
    const YAML::Node& insets_node, InsetsConfig& insets) {
    if (!insets_node) return;
    if (insets_node.IsSequence() && insets_node.size() == 4) {
        insets.left = insets_node[0].as<float>();
        insets.right = insets_node[1].as<float>();
        insets.up = insets_node[2].as<float>();
        insets.down = insets_node[3].as<float>();
    } else if (insets_node.IsMap()) {
        if (insets_node["left"]) {
            insets.left = insets_node["left"].as<float>();
        }
        if (insets_node["right"]) {
            insets.right = insets_node["right"].as<float>();
        }
        if (insets_node["up"]) {
            insets.up = insets_node["up"].as<float>();
        } else if (insets_node["top"]) {
            insets.up = insets_node["top"].as<float>();
        }
        if (insets_node["down"]) {
            insets.down = insets_node["down"].as<float>();
        } else if (insets_node["bottom"]) {
            insets.down = insets_node["bottom"].as<float>();
        }
    }
}

static void ParseShakeConfigNode(
    const YAML::Node& node, ShakeConfig& out_shake) {
    if (!node) return;
    if (node.IsMap()) {
        if (node["duration"]) {
            out_shake.duration = node["duration"].as<float>();
        }
        if (node["strength"]) {
            out_shake.strength = node["strength"].as<float>();
        }
    } else if (node.IsScalar()) {
        out_shake.strength = node.as<float>();
        if (out_shake.duration <= 0.0f) {
            out_shake.duration = 0.5f;
        }
    }
}

static void ParseBorderConfigNode(
    const YAML::Node& bnode,
    BorderConfig& border) {
    if (!bnode || !bnode.IsMap()) return;
    if (bnode["color"]) border.color = bnode["color"].as<std::string>();
    if (bnode["thickness"]) {
        border.thickness = std::max(0.0f, bnode["thickness"].as<float>());
    }
    if (bnode["hardness"]) {
        border.hardness =
            std::clamp(bnode["hardness"].as<float>(), 0.0f, 1.0f);
    }
    if (bnode["roundness"]) {
        border.roundness = std::max(0.0f, bnode["roundness"].as<float>());
    }
    if (bnode["tint_team_color"]) {
        border.tint_team_color =
            std::clamp(bnode["tint_team_color"].as<float>(), 0.0f, 1.0f);
    }
}

static ElementConfig ParseElementNode(const YAML::Node& node) {
    ElementConfig el;
    if (node["type"]) el.type = node["type"].as<std::string>();
    if (node["name"]) el.name = node["name"].as<std::string>();
    if (node["rect"] && node["rect"].IsSequence() &&
        node["rect"].size() == 4) {
        el.rect = {
            node["rect"][0].as<float>(),
            node["rect"][1].as<float>(),
            node["rect"][2].as<float>(),
            node["rect"][3].as<float>()
        };
    }
    ParseInsetsNode(node["padding"], el.padding);
    ParseInsetsNode(node["margin"], el.margin);
    ParseBorderConfigNode(node["border"], el.border);
    if (node["z_position"]) el.z_position = node["z_position"].as<int>();
    if (node["text"]) el.text = node["text"].as<std::string>();
    if (node["font"]) el.font = node["font"].as<std::string>();
    if (node["color"]) el.color = node["color"].as<std::string>();
    if (node["font_size"]) el.font_size = node["font_size"].as<float>();
    if (node["alignment"]) el.alignment = node["alignment"].as<std::string>();
    if (node["vertical_alignment"]) {
        el.vertical_alignment = node["vertical_alignment"].as<std::string>();
    }
    if (node["timer_mode"]) el.timer_mode = node["timer_mode"].as<std::string>();
    if (node["render_mode"]) el.render_mode = node["render_mode"].as<std::string>();
    if (node["label"]) el.label = node["label"].as<std::string>();
    if (node["tick_full_image"]) {
        el.tick_full_image = node["tick_full_image"].as<std::string>();
    }
    if (node["tick_empty_image"]) {
        el.tick_empty_image = node["tick_empty_image"].as<std::string>();
    }
    if (node["tick_minimum"]) el.tick_minimum = node["tick_minimum"].as<int>();
    if (node["tick_maximum"]) el.tick_maximum = node["tick_maximum"].as<int>();
    if (node["tick_frequency"]) {
        el.tick_frequency = node["tick_frequency"].as<int>();
    }
    if (node["tick_scale"]) el.tick_scale = node["tick_scale"].as<float>();
    if (node["image_file"]) el.image_file = node["image_file"].as<std::string>();
    if (node["movie_file"]) el.movie_file = node["movie_file"].as<std::string>();
    if (node["feed_name"]) el.feed_name = node["feed_name"].as<std::string>();
    if (node["feed_element_name"]) {
        el.feed_element_name = node["feed_element_name"].as<std::string>();
    }
    if (node["feed_container_name"]) {
        el.feed_container_name = node["feed_container_name"].as<std::string>();
    }
    if (node["fit"]) el.fit = node["fit"].as<std::string>();
    if (node["zoom"]) el.zoom = node["zoom"].as<float>();
    if (node["zoom_anchor_x"]) {
        el.zoom_anchor_x = node["zoom_anchor_x"].as<float>();
    }
    if (node["zoom_anchor_y"]) {
        el.zoom_anchor_y = node["zoom_anchor_y"].as<float>();
    }
    if (node["aliasing"]) el.aliasing = node["aliasing"].as<std::string>();
    if (node["playback_speed"]) {
        el.playback_speed = node["playback_speed"].as<float>();
    }
    if (node["opacity"]) el.opacity = node["opacity"].as<float>();
    if (node["tilt"]) el.tilt = node["tilt"].as<float>();
    if (node["orientation"]) el.orientation = node["orientation"].as<std::string>();
    if (node["sort_order"]) el.sort_order = node["sort_order"].as<std::string>();
    if (node["add_totals"]) el.add_totals = node["add_totals"].as<bool>();
    if (node["team_index"]) el.team_index = node["team_index"].as<int>();
    if (node["row_template_id"]) el.row_template_id = node["row_template_id"].as<int>();
    if (node["header_template_id"]) el.header_template_id = node["header_template_id"].as<int>();
    if (node["player_profile_template_id"]) {
        el.player_profile_template_id = node["player_profile_template_id"].as<int>();
    }
    if (node["player_hud_template_id"]) {
        el.player_hud_template_id = node["player_hud_template_id"].as<int>();
    }
    if (node["focus_player_index"]) {
        el.focus_player_index = std::max(
            -1, node["focus_player_index"].as<int>());
    }
    if (node["change_animation"]) {
        el.change_animation = node["change_animation"].as<std::string>();
        el.player_change_animation = el.change_animation;
        el.team_change_animation = el.change_animation;
    }
    if (node["animation_duration"]) {
        el.animation_duration = node["animation_duration"].as<float>();
        el.player_animation_duration = el.animation_duration;
        el.team_animation_duration = el.animation_duration;
    }
    if (node["player_change_animation"]) {
        el.player_change_animation =
            node["player_change_animation"].as<std::string>();
    }
    if (node["player_animation_duration"]) {
        el.player_animation_duration =
            node["player_animation_duration"].as<float>();
    }
    if (node["team_change_animation"]) {
        el.team_change_animation =
            node["team_change_animation"].as<std::string>();
    }
    if (node["team_animation_duration"]) {
        el.team_animation_duration =
            node["team_animation_duration"].as<float>();
    }
    if (node["vertical_spacing"]) {
        el.vertical_spacing = node["vertical_spacing"].as<float>();
    }
    if (node["tint_team_color"]) {
        el.tint_team_color = node["tint_team_color"].as<float>();
    }
    if (node["lines"]) {
        el.lines = node["lines"].as<int>();
    }
    if (node["display_time"]) {
        el.display_time = node["display_time"].as<float>();
    }
    if (node["fadeout_time"]) {
        el.fadeout_time = node["fadeout_time"].as<float>();
    }
    if (node["background"] && node["background"].IsMap()) {
        ParseBackgroundConfigNode(node["background"], el.background);
    }
    if (node["team_background"] && node["team_background"].IsMap()) {
        ParseBackgroundConfigNode(node["team_background"], el.team_background);
    }
    if (node["shake_on_down"]) {
        ParseShakeConfigNode(node["shake_on_down"], el.shake_on_down);
    }
    if (node["shake_on_down_duration"]) {
        el.shake_on_down.duration = node["shake_on_down_duration"].as<float>();
    }
    if (node["shake_on_down_strength"]) {
        el.shake_on_down.strength = node["shake_on_down_strength"].as<float>();
    }
    if (node["dim_while_down"]) {
        el.dim_while_down = node["dim_while_down"].as<float>();
    }
    if (node["text_border_alpha"]) {
        el.text_border_alpha = std::clamp(
            node["text_border_alpha"].as<float>(), 0.0f, 1.0f);
    }
    if (node["text_border_size"]) {
        el.text_border_size = node["text_border_size"].as<float>();
    }
    if (node["text_tint_team_color"]) {
        el.text_tint_team_color = std::clamp(
            node["text_tint_team_color"].as<float>(), 0.0f, 1.0f);
    }
    if (node["momentum_max_diff"]) {
        el.momentum_max_diff = std::max(
            1, node["momentum_max_diff"].as<int>());
    }
    if (node["momentum_scale"]) {
        el.momentum_scale = node["momentum_scale"].as<std::string>();
    }
    if (node["map_definition_file"]) {
        el.map_definition_file = node["map_definition_file"].as<std::string>();
    }
    if (node["map_image_name"]) {
        el.map_image_name = node["map_image_name"].as<std::string>();
    }
    if (node["duration_hp_s"]) {
        el.border_duration_hp_s = std::max(
            0.01f, node["duration_hp_s"].as<float>());
    }
    if (node["duration_down_s"]) {
        el.border_duration_down_s = std::max(
            0.01f, node["duration_down_s"].as<float>());
    }
    if (node["max_scale"]) {
        el.border_max_scale = std::max(1.0f, node["max_scale"].as<float>());
    }
    if (node["color_zapped_hp"]) {
        el.border_color_zapped_hp = node["color_zapped_hp"].as<std::string>();
    }
    if (node["color_resupplied"]) {
        el.border_color_resupplied = node["color_resupplied"].as<std::string>();
    }
    if (node["color_other"]) {
        el.border_color_other = node["color_other"].as<std::string>();
    }
    if (node["color_penalty"]) {
        el.border_color_penalty = node["color_penalty"].as<std::string>();
    }
    if (node["color_ball_carrier"]) {
        el.border_color_ball_carrier =
            node["color_ball_carrier"].as<std::string>();
    }
    if (node["ball_pulse_speed"]) {
        el.border_ball_pulse_speed = std::max(
            0.0f, node["ball_pulse_speed"].as<float>());
    }
    if (node["elements"] && node["elements"].IsSequence()) {
        for (const auto& child_node : node["elements"]) {
            el.elements.push_back(ParseElementNode(child_node));
        }
    }
    return el;
}

static void EmitBackgroundConfigNode(
    YAML::Emitter& out,
    const std::string& key_name,
    const BackgroundConfig& bg) {
    if (!bg.enabled && bg.color.empty() && bg.image_file.empty() &&
        bg.movie_file.empty()) {
        return;
    }
    out << YAML::Key << key_name << YAML::Value << YAML::BeginMap;
    out << YAML::Key << "enabled" << YAML::Value << bg.enabled;
    if (!bg.color.empty()) {
        out << YAML::Key << "color" << YAML::Value << bg.color;
    }
    if (!bg.image_file.empty()) {
        out << YAML::Key << "image_file" << YAML::Value << bg.image_file;
    }
    if (!bg.movie_file.empty()) {
        out << YAML::Key << "movie_file" << YAML::Value << bg.movie_file;
    }
    if (!bg.fit.empty() && bg.fit != "stretch") {
        out << YAML::Key << "fit" << YAML::Value << bg.fit;
    }
    if (bg.zoom != 1.0f) {
        out << YAML::Key << "zoom" << YAML::Value << bg.zoom;
    }
    if (bg.zoom_anchor_x != 0.5f) {
        out << YAML::Key << "zoom_anchor_x" << YAML::Value
            << bg.zoom_anchor_x;
    }
    if (bg.zoom_anchor_y != 0.5f) {
        out << YAML::Key << "zoom_anchor_y" << YAML::Value
            << bg.zoom_anchor_y;
    }
    if (!bg.aliasing.empty() && bg.aliasing != "trilinear") {
        out << YAML::Key << "aliasing" << YAML::Value << bg.aliasing;
    }
    if (bg.playback_speed != 1.0f) {
        out << YAML::Key << "playback_speed" << YAML::Value
            << bg.playback_speed;
    }
    if (bg.tint_team_color > 0.0f) {
        out << YAML::Key << "tint_team_color" << YAML::Value
            << bg.tint_team_color;
    }
    if (bg.opacity != 1.0f) {
        out << YAML::Key << "opacity" << YAML::Value << bg.opacity;
    }
    if (bg.corner_radius > 0.0f) {
        out << YAML::Key << "corner_radius" << YAML::Value
            << bg.corner_radius;
    }
    out << YAML::EndMap;
}

static void EmitInsetsNode(
    YAML::Emitter& out, const char* name, const InsetsConfig& insets) {
    if (insets.IsZero()) return;
    out << YAML::Key << name << YAML::Value << YAML::BeginMap;
    if (insets.left != 0.0f) {
        out << YAML::Key << "left" << YAML::Value << insets.left;
    }
    if (insets.right != 0.0f) {
        out << YAML::Key << "right" << YAML::Value << insets.right;
    }
    if (insets.up != 0.0f) {
        out << YAML::Key << "up" << YAML::Value << insets.up;
    }
    if (insets.down != 0.0f) {
        out << YAML::Key << "down" << YAML::Value << insets.down;
    }
    out << YAML::EndMap;
}

static void EmitShakeConfigNode(
    YAML::Emitter& out,
    const char* key_name,
    const ShakeConfig& shake) {
    if (!shake.IsEnabled()) return;
    out << YAML::Key << key_name << YAML::Value << YAML::BeginMap;
    out << YAML::Key << "duration" << YAML::Value << shake.duration;
    out << YAML::Key << "strength" << YAML::Value << shake.strength;
    out << YAML::EndMap;
}

static void EmitBorderConfigNode(
    YAML::Emitter& out,
    const BorderConfig& border) {
    if (!border.IsEnabled() && border.hardness == 1.0f &&
        border.roundness <= 0.0f && border.tint_team_color <= 0.0f &&
        (border.color.empty() || border.color == "#ffffff")) {
        return;
    }
    out << YAML::Key << "border" << YAML::Value << YAML::BeginMap;
    out << YAML::Key << "color" << YAML::Value << border.color;
    out << YAML::Key << "thickness" << YAML::Value << border.thickness;
    out << YAML::Key << "hardness" << YAML::Value << border.hardness;
    out << YAML::Key << "roundness" << YAML::Value << border.roundness;
    if (border.tint_team_color > 0.0f) {
        out << YAML::Key << "tint_team_color" << YAML::Value
            << border.tint_team_color;
    }
    out << YAML::EndMap;
}

static void EmitElementNode(YAML::Emitter& out, const ElementConfig& el) {
    out << YAML::BeginMap;
    out << YAML::Key << "type" << YAML::Value << el.type;
    if (!el.name.empty()) {
        out << YAML::Key << "name" << YAML::Value << el.name;
    }
    out << YAML::Key << "rect" << YAML::Value << YAML::Flow << YAML::BeginSeq
        << el.rect[0] << el.rect[1] << el.rect[2] << el.rect[3] << YAML::EndSeq;
    EmitInsetsNode(out, "padding", el.padding);
    EmitInsetsNode(out, "margin", el.margin);
    EmitBorderConfigNode(out, el.border);
    if (el.z_position != 0) out << YAML::Key << "z_position" << YAML::Value << el.z_position;
    if (!el.text.empty()) out << YAML::Key << "text" << YAML::Value << el.text;
    if (!el.font.empty() && el.font != "default") {
        out << YAML::Key << "font" << YAML::Value << el.font;
    }
    if (!el.color.empty()) out << YAML::Key << "color" << YAML::Value << el.color;
    out << YAML::Key << "font_size" << YAML::Value << el.font_size;
    out << YAML::Key << "alignment" << YAML::Value << el.alignment;
    if (!el.vertical_alignment.empty() && el.vertical_alignment != "middle") {
        out << YAML::Key << "vertical_alignment" << YAML::Value
            << el.vertical_alignment;
    }
    if (!el.image_file.empty()) out << YAML::Key << "image_file" << YAML::Value << el.image_file;
    if (!el.movie_file.empty()) out << YAML::Key << "movie_file" << YAML::Value << el.movie_file;
    if (!el.feed_name.empty()) out << YAML::Key << "feed_name" << YAML::Value << el.feed_name;
    if (!el.feed_element_name.empty()) {
        out << YAML::Key << "feed_element_name" << YAML::Value
            << el.feed_element_name;
    }
    if (!el.feed_container_name.empty()) {
        out << YAML::Key << "feed_container_name" << YAML::Value
            << el.feed_container_name;
    }
    if (!el.fit.empty() && el.fit != "stretch") {
        out << YAML::Key << "fit" << YAML::Value << el.fit;
    }
    if (el.zoom != 1.0f) {
        out << YAML::Key << "zoom" << YAML::Value << el.zoom;
    }
    if (el.zoom_anchor_x != 0.5f) {
        out << YAML::Key << "zoom_anchor_x" << YAML::Value
            << el.zoom_anchor_x;
    }
    if (el.zoom_anchor_y != 0.5f) {
        out << YAML::Key << "zoom_anchor_y" << YAML::Value
            << el.zoom_anchor_y;
    }
    if (!el.aliasing.empty() && el.aliasing != "trilinear") {
        out << YAML::Key << "aliasing" << YAML::Value << el.aliasing;
    }
    if (el.playback_speed != 1.0f) {
        out << YAML::Key << "playback_speed" << YAML::Value << el.playback_speed;
    }
    if (el.tint_team_color > 0.0f) {
        out << YAML::Key << "tint_team_color" << YAML::Value
            << el.tint_team_color;
    }
    if (el.opacity < 1.0f) out << YAML::Key << "opacity" << YAML::Value << el.opacity;
    if (el.tilt != 10.0f) out << YAML::Key << "tilt" << YAML::Value << el.tilt;
    if (el.team_index >= 0) {
        out << YAML::Key << "team_index" << YAML::Value << el.team_index;
    }
    if (el.player_hud_template_id >= 0) {
        out << YAML::Key << "player_hud_template_id" << YAML::Value
            << el.player_hud_template_id;
    }
    if (el.focus_player_index >= 0) {
        out << YAML::Key << "focus_player_index" << YAML::Value
            << el.focus_player_index;
    }
    if (el.type == "game_scorecard" || el.type == "team_scorecard" || el.type == "team_roster") {
        out << YAML::Key << "orientation" << YAML::Value << el.orientation;
        out << YAML::Key << "sort_order" << YAML::Value << el.sort_order;
        out << YAML::Key << "add_totals" << YAML::Value << el.add_totals;
        if (el.row_template_id >= 0) out << YAML::Key << "row_template_id" << YAML::Value << el.row_template_id;
        if (el.header_template_id >= 0) out << YAML::Key << "header_template_id" << YAML::Value << el.header_template_id;
        if (el.player_profile_template_id >= 0) {
            out << YAML::Key << "player_profile_template_id" << YAML::Value << el.player_profile_template_id;
        }
        if (!el.player_change_animation.empty() &&
            el.player_change_animation != "none") {
            out << YAML::Key << "player_change_animation" << YAML::Value
                << el.player_change_animation;
            out << YAML::Key << "player_animation_duration" << YAML::Value
                << el.player_animation_duration;
        } else if (!el.change_animation.empty() &&
                   el.change_animation != "none") {
            out << YAML::Key << "change_animation" << YAML::Value
                << el.change_animation;
            if (el.animation_duration != 0.5f) {
                out << YAML::Key << "animation_duration" << YAML::Value
                    << el.animation_duration;
            }
        }
        if (!el.team_change_animation.empty() &&
            el.team_change_animation != "none") {
            out << YAML::Key << "team_change_animation" << YAML::Value
                << el.team_change_animation;
            out << YAML::Key << "team_animation_duration" << YAML::Value
                << el.team_animation_duration;
        }
    }
    if (el.vertical_spacing != 0.0f) {
        out << YAML::Key << "vertical_spacing"
            << YAML::Value << el.vertical_spacing;
    }
    EmitBackgroundConfigNode(out, "background", el.background);
    EmitBackgroundConfigNode(out, "team_background", el.team_background);
    if (el.type == "important_game_messages" ||
        el.type == "messages_display" ||
        el.type == "player_hud_player_events") {
        out << YAML::Key << "lines" << YAML::Value << el.lines;
        if (el.display_time != 4.0f) {
            out << YAML::Key << "display_time" << YAML::Value
                << el.display_time;
        }
        if (el.fadeout_time != 1.0f) {
            out << YAML::Key << "fadeout_time" << YAML::Value
                << el.fadeout_time;
        }
    }
    if (el.type == "game_timer" && el.timer_mode != "remaining" &&
        !el.timer_mode.empty()) {
        out << YAML::Key << "timer_mode" << YAML::Value << el.timer_mode;
    }
    if (!el.render_mode.empty() && el.render_mode != "number") {
        out << YAML::Key << "render_mode" << YAML::Value << el.render_mode;
    }
    if (!el.label.empty() && el.label != "right_full") {
        out << YAML::Key << "label" << YAML::Value << el.label;
    }
    if (el.render_mode == "ticks" && !el.orientation.empty() &&
        el.orientation != "vertical") {
        out << YAML::Key << "orientation" << YAML::Value << el.orientation;
    }
    if (!el.tick_full_image.empty()) {
        out << YAML::Key << "tick_full_image" << YAML::Value
            << el.tick_full_image;
    }
    if (!el.tick_empty_image.empty()) {
        out << YAML::Key << "tick_empty_image" << YAML::Value
            << el.tick_empty_image;
    }
    if (el.tick_minimum != 0) {
        out << YAML::Key << "tick_minimum" << YAML::Value << el.tick_minimum;
    }
    if (el.tick_maximum != 5) {
        out << YAML::Key << "tick_maximum" << YAML::Value << el.tick_maximum;
    }
    if (el.tick_frequency != 1) {
        out << YAML::Key << "tick_frequency" << YAML::Value
            << el.tick_frequency;
    }
    if (el.tick_scale != 1.0f) {
        out << YAML::Key << "tick_scale" << YAML::Value << el.tick_scale;
    }
    if (el.momentum_max_diff != 30000) {
        out << YAML::Key << "momentum_max_diff" << YAML::Value
            << el.momentum_max_diff;
    }
    if (!el.momentum_scale.empty() && el.momentum_scale != "linear") {
        out << YAML::Key << "momentum_scale" << YAML::Value
            << el.momentum_scale;
    }
    if (!el.map_definition_file.empty()) {
        out << YAML::Key << "map_definition_file" << YAML::Value
            << el.map_definition_file;
    }
    if (!el.map_image_name.empty()) {
        out << YAML::Key << "map_image_name" << YAML::Value
            << el.map_image_name;
    }
    if (el.border_duration_hp_s != 0.5f) {
        out << YAML::Key << "duration_hp_s" << YAML::Value
            << el.border_duration_hp_s;
    }
    if (el.border_duration_down_s != 1.0f) {
        out << YAML::Key << "duration_down_s" << YAML::Value
            << el.border_duration_down_s;
    }
    if (el.border_max_scale != 1.2f) {
        out << YAML::Key << "max_scale" << YAML::Value << el.border_max_scale;
    }
    if (el.border_color_zapped_hp != "#ffff00") {
        out << YAML::Key << "color_zapped_hp" << YAML::Value
            << el.border_color_zapped_hp;
    }
    if (el.border_color_resupplied != "#ffffff") {
        out << YAML::Key << "color_resupplied" << YAML::Value
            << el.border_color_resupplied;
    }
    if (el.border_color_other != "#ff0000") {
        out << YAML::Key << "color_other" << YAML::Value
            << el.border_color_other;
    }
    if (el.border_color_penalty != "#ffff00") {
        out << YAML::Key << "color_penalty" << YAML::Value
            << el.border_color_penalty;
    }
    if (el.border_color_ball_carrier != "#0000ff") {
        out << YAML::Key << "color_ball_carrier" << YAML::Value
            << el.border_color_ball_carrier;
    }
    if (el.border_ball_pulse_speed != 1.0f) {
        out << YAML::Key << "ball_pulse_speed" << YAML::Value
            << el.border_ball_pulse_speed;
    }
    EmitShakeConfigNode(out, "shake_on_down", el.shake_on_down);
    if (el.dim_while_down > 0.0f) {
        out << YAML::Key << "dim_while_down" << YAML::Value
            << el.dim_while_down;
    }
    if (el.text_border_alpha.has_value()) {
        out << YAML::Key << "text_border_alpha" << YAML::Value
            << *el.text_border_alpha;
    }
    if (el.text_border_size.has_value()) {
        out << YAML::Key << "text_border_size" << YAML::Value
            << *el.text_border_size;
    }
    if (!el.elements.empty()) {
        out << YAML::Key << "elements" << YAML::Value << YAML::BeginSeq;
        for (const auto& child : el.elements) {
            EmitElementNode(out, child);
        }
        out << YAML::EndSeq;
    }
    if (el.text_tint_team_color.has_value()) {
        out << YAML::Key << "text_tint_team_color" << YAML::Value
            << *el.text_tint_team_color;
    }
    out << YAML::EndMap;
}

static void ParseAspectRatioNode(
    const YAML::Node& node, std::array<float, 2>& out_ratio) {
    if (!node) return;
    if (node.IsSequence() && node.size() == 2) {
        const float w = node[0].as<float>();
        const float h = node[1].as<float>();
        if (w > 0.0f && h > 0.0f) {
            out_ratio = {w, h};
        }
        return;
    }
    if (node.IsScalar()) {
        const std::string text = node.as<std::string>();
        const size_t colon_pos = text.find(':');
        if (colon_pos != std::string::npos) {
            try {
                const float w = std::stof(text.substr(0, colon_pos));
                const float h = std::stof(text.substr(colon_pos + 1));
                if (w > 0.0f && h > 0.0f) {
                    out_ratio = {w, h};
                }
            } catch (...) {}
        } else {
            try {
                const float val = std::stof(text);
                if (val > 0.0f) {
                    out_ratio = {val, 1.0f};
                }
            } catch (...) {}
        }
    }
}

bool ConfigSerializer::LoadUIConfig(
    const std::string& path,
    UIConfig& out_config,
    std::string* out_error) {
    if (!std::filesystem::exists(path)) {
        return ReportConfigError(
            "UI config file not found: " + path, out_error);
    }
    try {
        YAML::Node doc = YAML::LoadFile(path);
        out_config.templates.clear();
        out_config.scenes.clear();
        out_config.windows.clear();

        if (doc["default_font"]) {
            out_config.default_font = doc["default_font"].as<std::string>();
        } else {
            out_config.default_font = "default";
        }
        if (doc["default_text_border_alpha"]) {
            out_config.text_border_alpha = std::clamp(
                doc["default_text_border_alpha"].as<float>(), 0.0f, 1.0f);
        } else {
            out_config.text_border_alpha = 1.0f;
        }
        if (doc["default_text_border_size"]) {
            out_config.text_border_size =
                doc["default_text_border_size"].as<float>();
        } else {
            out_config.text_border_size = -1.0f;
        }

        if (doc["templates"] && doc["templates"].IsSequence()) {
            for (const auto& tmpl_node : doc["templates"]) {
                TemplateConfig tmpl;
                if (tmpl_node["id"]) tmpl.id = tmpl_node["id"].as<int>();
                if (tmpl_node["name"]) tmpl.name = tmpl_node["name"].as<std::string>();
                if (tmpl_node["type"]) tmpl.type = tmpl_node["type"].as<std::string>();
                if (tmpl_node["aspect_ratio"]) {
                    ParseAspectRatioNode(
                        tmpl_node["aspect_ratio"], tmpl.aspect_ratio);
                } else if (tmpl_node["size"] && tmpl_node["size"].IsSequence() &&
                           tmpl_node["size"].size() == 2) {
                    const float w = tmpl_node["size"][0].as<float>();
                    const float h = tmpl_node["size"][1].as<float>();
                    if (w > 0.0f && h > 0.0f) {
                        tmpl.aspect_ratio = {w * 16.0f, h * 9.0f};
                    }
                } else if (tmpl.type == "player_profile") {
                    tmpl.aspect_ratio = {1.0f, 1.0f};
                } else if (tmpl.type == "player_hud") {
                    tmpl.aspect_ratio = {16.0f, 9.0f};
                }
                if (tmpl_node["elements"] && tmpl_node["elements"].IsSequence()) {
                    for (const auto& el_node : tmpl_node["elements"]) {
                        tmpl.elements.push_back(ParseElementNode(el_node));
                    }
                }
                ParseInsetsNode(tmpl_node["padding"], tmpl.padding);
                ParseInsetsNode(tmpl_node["margin"], tmpl.margin);
                ParseBorderConfigNode(tmpl_node["border"], tmpl.border);
                if (tmpl_node["background"]) {
                    ParseBackgroundConfigNode(
                        tmpl_node["background"], tmpl.background);
                }
                if (tmpl_node["shake_on_down"]) {
                    ParseShakeConfigNode(
                        tmpl_node["shake_on_down"], tmpl.shake_on_down);
                }
                if (tmpl_node["shake_on_down_duration"]) {
                    tmpl.shake_on_down.duration =
                        tmpl_node["shake_on_down_duration"].as<float>();
                }
                if (tmpl_node["shake_on_down_strength"]) {
                    tmpl.shake_on_down.strength =
                        tmpl_node["shake_on_down_strength"].as<float>();
                }
                if (tmpl_node["dim_while_down"]) {
                    tmpl.dim_while_down =
                        tmpl_node["dim_while_down"].as<float>();
                }
                out_config.templates.push_back(tmpl);
            }
        }

        std::unordered_set<int> used_scene_ids;
        int max_scene_id = 0;
        if (doc["scenes"] && doc["scenes"].IsSequence()) {
            for (const auto& scene_node : doc["scenes"]) {
                SceneConfig scene;
                if (scene_node["id"]) {
                    scene.id = scene_node["id"].as<int>();
                }
                if (scene_node["name"]) {
                    scene.name = scene_node["name"].as<std::string>();
                }
                if (scene_node["elements"] &&
                    scene_node["elements"].IsSequence()) {
                    for (const auto& el_node : scene_node["elements"]) {
                        scene.elements.push_back(ParseElementNode(el_node));
                    }
                }
                if (scene.id <= 0 || used_scene_ids.contains(scene.id)) {
                    scene.id = max_scene_id + 1;
                }
                used_scene_ids.insert(scene.id);
                max_scene_id = std::max(max_scene_id, scene.id);
                out_config.scenes.push_back(std::move(scene));
            }
        }

        if (doc["windows"] && doc["windows"].IsSequence()) {
            for (const auto& win_node : doc["windows"]) {
                WindowConfig win;
                if (win_node["id"]) win.id = win_node["id"].as<int>();
                if (win_node["title"]) win.title = win_node["title"].as<std::string>();
                if (win_node["rect"] && win_node["rect"].IsSequence() && win_node["rect"].size() == 4) {
                    win.rect = {
                        win_node["rect"][0].as<int>(),
                        win_node["rect"][1].as<int>(),
                        win_node["rect"][2].as<int>(),
                        win_node["rect"][3].as<int>()
                    };
                }
                if (win_node["monitor_id"]) win.monitor_id = win_node["monitor_id"].as<int>();
                if (win_node["aspect_ratio"]) {
                    ParseAspectRatioNode(
                        win_node["aspect_ratio"], win.aspect_ratio);
                }
                if (win_node["spout_support"]) {
                    win.spout_support = SpoutSupportFromString(
                        win_node["spout_support"].as<std::string>());
                }
                if (win_node["spout_enabled"]) {
                    win.spout_enabled = win_node["spout_enabled"].as<bool>();
                }
                if (win_node["spout_source_name"]) {
                    win.spout_source_name =
                        win_node["spout_source_name"].as<std::string>();
                } else if (win_node["spout_name"]) {
                    win.spout_source_name =
                        win_node["spout_name"].as<std::string>();
                }
                if (win_node["scene_id"]) {
                    win.scene_id = win_node["scene_id"].as<int>();
                }
                if (win_node["eligible_scene_ids"] &&
                    win_node["eligible_scene_ids"].IsSequence()) {
                    for (const auto& id_node : win_node["eligible_scene_ids"]) {
                        win.eligible_scene_ids.push_back(id_node.as<int>());
                    }
                }

                // Migrate legacy window-level elements into a dedicated scene.
                std::vector<ElementConfig> legacy_elements;
                const bool has_legacy_elements =
                    win_node["elements"] && win_node["elements"].IsSequence();
                if (has_legacy_elements) {
                    for (const auto& el_node : win_node["elements"]) {
                        legacy_elements.push_back(ParseElementNode(el_node));
                    }
                }

                if (win.scene_id < 0 ||
                    (has_legacy_elements &&
                     out_config.FindScene(win.scene_id) == nullptr)) {
                    SceneConfig migrated_scene;
                    if (win.scene_id > 0 &&
                        !used_scene_ids.contains(win.scene_id)) {
                        migrated_scene.id = win.scene_id;
                    } else if (win.id > 0 &&
                               !used_scene_ids.contains(win.id)) {
                        migrated_scene.id = win.id;
                    } else {
                        migrated_scene.id = max_scene_id + 1;
                    }
                    migrated_scene.name = !win.title.empty()
                        ? win.title
                        : ("Scene " + std::to_string(migrated_scene.id));
                    migrated_scene.elements = std::move(legacy_elements);
                    used_scene_ids.insert(migrated_scene.id);
                    max_scene_id = std::max(max_scene_id, migrated_scene.id);
                    win.scene_id = migrated_scene.id;
                    out_config.scenes.push_back(std::move(migrated_scene));
                }

                out_config.NormalizeWindowEligibleScenes(win);
                out_config.windows.push_back(win);
            }
        }

        // Automations
        if (doc["automations"] && doc["automations"].IsSequence()) {
            int next_auto_id = 1;
            for (const auto& auto_node : doc["automations"]) {
                AutomationConfig item;
                if (auto_node["id"]) {
                    item.id = auto_node["id"].as<int>();
                }
                if (item.id <= 0) {
                    item.id = next_auto_id;
                }
                next_auto_id = std::max(next_auto_id, item.id + 1);
                if (auto_node["trigger"]) {
                    item.trigger = AutomationTriggerFromString(
                        auto_node["trigger"].as<std::string>());
                }
                if (auto_node["delay_seconds"]) {
                    item.delay_seconds = std::max(
                        0.0f, auto_node["delay_seconds"].as<float>());
                }
                if (auto_node["action"]) {
                    item.action = AutomationActionTypeFromString(
                        auto_node["action"].as<std::string>());
                }
                if (auto_node["window_id"]) {
                    item.window_id = auto_node["window_id"].as<int>();
                }
                if (auto_node["scene_id"]) {
                    item.scene_id = auto_node["scene_id"].as<int>();
                }
                out_config.automations.push_back(item);
            }
        }
        return true;
    } catch (const YAML::Exception& e) {
        return ReportConfigError(
            "Failed to parse UI config '" + path + "': " + e.what(),
            out_error);
    } catch (const std::exception& e) {
        return ReportConfigError(
            "Failed to load UI config '" + path + "': " + e.what(),
            out_error);
    } catch (...) {
        return ReportConfigError(
            "Unknown error loading UI config '" + path + "'.",
            out_error);
    }
}

bool ConfigSerializer::SaveUIConfig(const std::string& path, const UIConfig& config) {
    try {
        YAML::Emitter out;
        out << YAML::BeginMap;

        if (!config.default_font.empty() && config.default_font != "default") {
            out << YAML::Key << "default_font"
                << YAML::Value << config.default_font;
        }
        if (config.text_border_alpha != 1.0f) {
            out << YAML::Key << "default_text_border_alpha"
                << YAML::Value << config.text_border_alpha;
        }
        if (config.text_border_size >= 0.0f) {
            out << YAML::Key << "default_text_border_size"
                << YAML::Value << config.text_border_size;
        }

        // Templates
        out << YAML::Key << "templates" << YAML::Value << YAML::BeginSeq;
        for (const auto& tmpl : config.templates) {
            out << YAML::BeginMap;
            out << YAML::Key << "id" << YAML::Value << tmpl.id;
            out << YAML::Key << "name" << YAML::Value << tmpl.name;
            out << YAML::Key << "type" << YAML::Value << tmpl.type;
            out << YAML::Key << "aspect_ratio" << YAML::Value << YAML::Flow
                << YAML::BeginSeq << tmpl.aspect_ratio[0] << tmpl.aspect_ratio[1]
                << YAML::EndSeq;
            out << YAML::Key << "elements" << YAML::Value << YAML::BeginSeq;
            for (const auto& el : tmpl.elements) {
                EmitElementNode(out, el);
            }
            out << YAML::EndSeq;
            EmitInsetsNode(out, "padding", tmpl.padding);
            EmitInsetsNode(out, "margin", tmpl.margin);
            EmitBorderConfigNode(out, tmpl.border);
            EmitBackgroundConfigNode(out, "background", tmpl.background);
            EmitShakeConfigNode(out, "shake_on_down", tmpl.shake_on_down);
            if (tmpl.dim_while_down > 0.0f) {
                out << YAML::Key << "dim_while_down" << YAML::Value
                    << tmpl.dim_while_down;
            }
            out << YAML::EndMap;
        }
        out << YAML::EndSeq;

        // Scenes
        out << YAML::Key << "scenes" << YAML::Value << YAML::BeginSeq;
        for (const auto& scene : config.scenes) {
            out << YAML::BeginMap;
            out << YAML::Key << "id" << YAML::Value << scene.id;
            out << YAML::Key << "name" << YAML::Value << scene.name;
            out << YAML::Key << "elements" << YAML::Value << YAML::BeginSeq;
            for (const auto& el : scene.elements) {
                EmitElementNode(out, el);
            }
            out << YAML::EndSeq;
            out << YAML::EndMap;
        }
        out << YAML::EndSeq;

        // Windows
        out << YAML::Key << "windows" << YAML::Value << YAML::BeginSeq;
        for (const auto& win : config.windows) {
            out << YAML::BeginMap;
            out << YAML::Key << "id" << YAML::Value << win.id;
            out << YAML::Key << "title" << YAML::Value << win.title;
            out << YAML::Key << "rect" << YAML::Value << YAML::Flow << YAML::BeginSeq
                << win.rect[0] << win.rect[1] << win.rect[2] << win.rect[3] << YAML::EndSeq;
            out << YAML::Key << "monitor_id" << YAML::Value << win.monitor_id;
            out << YAML::Key << "scene_id" << YAML::Value << win.scene_id;
            if (!win.eligible_scene_ids.empty()) {
                out << YAML::Key << "eligible_scene_ids" << YAML::Value
                    << YAML::Flow << YAML::BeginSeq;
                for (int eligible_id : win.eligible_scene_ids) {
                    out << eligible_id;
                }
                out << YAML::EndSeq;
            }
            if (win.HasAspectRatio()) {
                out << YAML::Key << "aspect_ratio" << YAML::Value
                    << YAML::Flow << YAML::BeginSeq
                    << win.aspect_ratio[0] << win.aspect_ratio[1]
                    << YAML::EndSeq;
            }
            if (win.spout_support != SpoutSupport::kNone) {
                out << YAML::Key << "spout_support" << YAML::Value
                    << SpoutSupportToString(win.spout_support);
            }
            if (win.spout_enabled) {
                out << YAML::Key << "spout_enabled" << YAML::Value
                    << win.spout_enabled;
            }
            if (!win.spout_source_name.empty()) {
                out << YAML::Key << "spout_source_name" << YAML::Value
                    << win.spout_source_name;
            }
            out << YAML::EndMap;
        }
        out << YAML::EndSeq;

        if (!config.automations.empty()) {
            out << YAML::Key << "automations" << YAML::Value << YAML::BeginSeq;
            for (const auto& item : config.automations) {
                out << YAML::BeginMap;
                out << YAML::Key << "id" << YAML::Value << item.id;
                out << YAML::Key << "trigger" << YAML::Value
                    << AutomationTriggerToString(item.trigger);
                out << YAML::Key << "delay_seconds" << YAML::Value
                    << std::max(0.0f, item.delay_seconds);
                out << YAML::Key << "action" << YAML::Value
                    << AutomationActionTypeToString(item.action);
                out << YAML::Key << "window_id" << YAML::Value << item.window_id;
                out << YAML::Key << "scene_id" << YAML::Value << item.scene_id;
                out << YAML::EndMap;
            }
            out << YAML::EndSeq;
        }

        out << YAML::EndMap;

        std::ofstream fout(path);
        if (!fout.is_open()) {
            return ReportConfigError(
                "Failed to open global config for writing: " + path);
        }
        fout << out.c_str() << "\n";
        return true;
    } catch (const std::exception& e) {
        return ReportConfigError(
            "Failed to save global config '" + path + "': " + e.what());
    } catch (...) {
        return ReportConfigError(
            "Unknown error saving global config '" + path + "'.");
    }
}

static WindowPreference ParseWindowPreference(const YAML::Node& node) {
    WindowPreference pref;
    if (node["id"]) pref.window_id = node["id"].as<int>();
    if (node["window_id"]) pref.window_id = node["window_id"].as<int>();
    if (node["rect"] && node["rect"].IsSequence() && node["rect"].size() == 4) {
        pref.x = node["rect"][0].as<int>();
        pref.y = node["rect"][1].as<int>();
        pref.width = node["rect"][2].as<int>();
        pref.height = node["rect"][3].as<int>();
    }
    if (node["x"]) pref.x = node["x"].as<int>();
    if (node["y"]) pref.y = node["y"].as<int>();
    if (node["width"]) pref.width = node["width"].as<int>();
    if (node["height"]) pref.height = node["height"].as<int>();
    if (node["display_index"]) pref.display_index = node["display_index"].as<int>();
    if (node["monitor_id"]) pref.display_index = node["monitor_id"].as<int>();
    if (node["display_name"]) pref.display_name = node["display_name"].as<std::string>();
    return pref;
}

static void EmitWindowPreference(
    YAML::Emitter& out,
    const WindowPreference& pref,
    bool include_id = true) {
    out << YAML::BeginMap;
    if (include_id) {
        out << YAML::Key << "id" << YAML::Value << pref.window_id;
    }
    out << YAML::Key << "x" << YAML::Value << pref.x;
    out << YAML::Key << "y" << YAML::Value << pref.y;
    out << YAML::Key << "width" << YAML::Value << pref.width;
    out << YAML::Key << "height" << YAML::Value << pref.height;
    out << YAML::Key << "display_index" << YAML::Value << pref.display_index;
    if (!pref.display_name.empty()) {
        out << YAML::Key << "display_name" << YAML::Value << pref.display_name;
    }
    out << YAML::EndMap;
}

bool ConfigSerializer::LoadPreferences(
    const std::string& path,
    LocalPreferences& out_preferences,
    std::string* out_error) {
    if (!std::filesystem::exists(path)) {
        if (out_error) {
            *out_error = "Preferences file not found: " + path;
        }
        return false;
    }
    try {
        YAML::Node doc = YAML::LoadFile(path);
        out_preferences.windows.clear();
        out_preferences.main_control_window.reset();
        out_preferences.selected_competition_slug.clear();
        out_preferences.audio_output_device.clear();
        out_preferences.selected_sound_mix_name.clear();

        if (doc["main_control_window"]) {
            out_preferences.main_control_window = ParseWindowPreference(
                doc["main_control_window"]);
        }

        if (doc["selected_competition_slug"] &&
            !doc["selected_competition_slug"].IsNull()) {
            out_preferences.selected_competition_slug =
                doc["selected_competition_slug"].as<std::string>();
        }

        if (doc["audio_output_device"] &&
            !doc["audio_output_device"].IsNull()) {
            out_preferences.audio_output_device =
                doc["audio_output_device"].as<std::string>();
        }

        if (doc["selected_sound_mix_name"] &&
            !doc["selected_sound_mix_name"].IsNull()) {
            out_preferences.selected_sound_mix_name =
                doc["selected_sound_mix_name"].as<std::string>();
        }

        if (doc["windows"] && doc["windows"].IsSequence()) {
            for (const auto& win_node : doc["windows"]) {
                out_preferences.windows.push_back(
                    ParseWindowPreference(win_node));
            }
        }
        return true;
    } catch (const YAML::Exception& e) {
        return ReportConfigError(
            "Failed to parse preferences '" + path + "': " + e.what(),
            out_error);
    } catch (const std::exception& e) {
        return ReportConfigError(
            "Failed to load preferences '" + path + "': " + e.what(),
            out_error);
    } catch (...) {
        return ReportConfigError(
            "Unknown error loading preferences '" + path + "'.",
            out_error);
    }
}

bool ConfigSerializer::SavePreferences(
    const std::string& path,
    const LocalPreferences& preferences) {
    try {
        YAML::Emitter out;
        out << YAML::BeginMap;

        if (preferences.main_control_window.has_value()) {
            out << YAML::Key << "main_control_window" << YAML::Value;
            EmitWindowPreference(out, *preferences.main_control_window, false);
        }

        if (!preferences.selected_competition_slug.empty()) {
            out << YAML::Key << "selected_competition_slug" << YAML::Value
                << preferences.selected_competition_slug;
        }

        if (!preferences.audio_output_device.empty()) {
            out << YAML::Key << "audio_output_device" << YAML::Value
                << preferences.audio_output_device;
        }

        if (!preferences.selected_sound_mix_name.empty()) {
            out << YAML::Key << "selected_sound_mix_name" << YAML::Value
                << preferences.selected_sound_mix_name;
        }

        out << YAML::Key << "windows" << YAML::Value << YAML::BeginSeq;
        for (const auto& win : preferences.windows) {
            EmitWindowPreference(out, win, true);
        }
        out << YAML::EndSeq;

        out << YAML::EndMap;

        std::ofstream fout(path);
        if (!fout.is_open()) {
            return ReportConfigError(
                "Failed to open global config for writing: " + path);
        }
        fout << out.c_str() << "\n";
        return true;
    } catch (const std::exception& e) {
        return ReportConfigError(
            "Failed to save global config '" + path + "': " + e.what());
    } catch (...) {
        return ReportConfigError(
            "Unknown error saving global config '" + path + "'.");
    }
}

}  // namespace live_renderer
