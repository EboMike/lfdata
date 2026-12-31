/**
 * @file global_config.hpp
 * @brief Global configuration parameters for the live_renderer application.
 */

#ifndef LIVE_RENDERER_CONFIG_GLOBAL_CONFIG_HPP_
#define LIVE_RENDERER_CONFIG_GLOBAL_CONFIG_HPP_

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace live_renderer {

constexpr const char* kDefaultProfilePictureAsset = "assets/default_player.png";
constexpr const char* kDefaultEliminationImageAsset = "assets/x.png";
constexpr const char* kDefaultDowntimeFullAsset = "assets/downtime-full.png";
constexpr const char* kDefaultDowntimeEmptyAsset = "assets/downtime-empty.png";
constexpr const char* kDefaultHitBorderAsset = "assets/hit_border.png";

constexpr const char* kDefaultProfilePictureUrl =
    "https://lfstats-modern-images.s3.us-west-1.amazonaws.com/8c3b3ffc-85f7-49aa-a6a0-78ce8b0f658f";

/**
 * @brief Configuration for a single live video feed (e.g., RTSP stream).
 */
struct FeedConfig {
    std::string name;
    std::string url;
    int64_t latency_ms = 0;
    int focus_player_index = -1;  // 0-based Stream Control focus player index (-1 = none)
    float volume = 1.0f;          // Linear audio playback volume multiplier
    int color_profile_id = -1;    // ColorProfileConfig::id (-1 = none)

    bool operator==(const FeedConfig& other) const = default;
};

/**
 * @brief Named preset storing per-feed audio playback volumes.
 */
struct SoundMixConfig {
    std::string name;
    std::map<std::string, float> feed_volumes;

    bool operator==(const SoundMixConfig& other) const = default;
};

/**
 * @brief Named color correction profile backed by colorprofiles/lut_<id>.cube.
 */
struct ColorProfileConfig {
    int id = 0;
    std::string name;

    std::string GetCubeRelativePath() const {
        return "colorprofiles/lut_" + std::to_string(id) + ".cube";
    }

    bool operator==(const ColorProfileConfig& other) const = default;
};

/**
 * @brief Global configuration parameters for the live_renderer application.
 *
 * Holds connection target for the lflive TCP consumer port, the path
 * to the UI layout configuration file, the path to local preferences,
 * the default fallback URL for player profile pictures, and configured feeds.
 */
struct GlobalConfig {
    static constexpr int kDefaultReplayBufferSeconds = 300;
    static constexpr int kMinReplayBufferSeconds = 1;
    static constexpr int kMaxReplayBufferSeconds = 900;  // 15 minutes
    static constexpr int kDefaultTargetFps = 60;
    static constexpr int kMinTargetFps = 1;
    static constexpr int kMaxTargetFps = 240;

    std::string host = "127.0.0.1";
    int port = 8001;
    std::string ui_config_file = "ui_layout.yaml";
    std::string preferences_file = "preferences.yaml";
    std::string default_profile_picture_url = kDefaultProfilePictureUrl;
    int64_t latency_ms = 0;
    bool stream_realtime_delay = false;
    int64_t stream_latency_ms = 0;
    bool replay_enabled = false;
    int replay_buffer_seconds = kDefaultReplayBufferSeconds;
    bool vsync_enabled = true;
    int target_fps = kDefaultTargetFps;
    std::vector<FeedConfig> feeds;
    std::vector<SoundMixConfig> sound_mixes;
    std::vector<ColorProfileConfig> color_profiles;

    bool operator==(const GlobalConfig& other) const = default;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_CONFIG_GLOBAL_CONFIG_HPP_
