#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "live_renderer/audio/audio_mixer.hpp"
#include "live_renderer/config/config_serializer.hpp"
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/feeds/feed_stream_manager.hpp"
#include "live_renderer/feeds/rtsp_feed_reader.hpp"
#include "live_renderer/network/protocol_parser.hpp"
#include "live_renderer/network/tcp_consumer_client.hpp"
#include "live_renderer/state/live_state_store.hpp"
#include "live_renderer/windows/feed_manager_window.hpp"
#include "live_renderer/windows/main_control_window.hpp"

namespace {

using namespace live_renderer;

class FakeFeedReader : public IFeedReader {
public:
    bool simulate_error = false;
    std::string simulated_error_msg = "Simulated connection failure";
    int open_calls = 0;
    int close_calls = 0;

    bool Open(const std::string& url) override {
        ++open_calls;
        url_ = url;
        std::string err;
        if (!RtspFeedReader::ValidateFeedSource(url, err)) {
            state_ = FeedConnectionState::kError;
            error_ = err;
            return false;
        }
        if (simulate_error) {
            state_ = FeedConnectionState::kError;
            error_ = simulated_error_msg;
            return false;
        }
        state_ = FeedConnectionState::kConnected;
        error_.clear();
        width_ = 640;
        height_ = 360;
        frame_rgba_.assign(static_cast<size_t>(width_) * height_ * 4, 255);
        seq_ = 1;
        return true;
    }

    void Close() override {
        ++close_calls;
        state_ = FeedConnectionState::kDisconnected;
        frame_rgba_.clear();
    }

    bool IsOpen() const override {
        return state_ == FeedConnectionState::kConnecting ||
               state_ == FeedConnectionState::kConnected;
    }

    FeedConnectionState GetState() const override { return state_; }
    std::string GetErrorMessage() const override { return error_; }
    std::string GetUrl() const override { return url_; }
    int GetWidth() const override { return width_; }
    int GetHeight() const override { return height_; }
    uint64_t GetFrameSequence() const override { return seq_; }

    bool CopyLatestFrameRgba(
        std::vector<uint8_t>& out_rgba,
        int& out_width,
        int& out_height,
        uint64_t& in_out_seq) const override {
        if (seq_ == 0 || seq_ == in_out_seq || frame_rgba_.empty()) {
            return false;
        }
        out_rgba = frame_rgba_;
        out_width = width_;
        out_height = height_;
        in_out_seq = seq_;
        return true;
    }

    void PushSolidColor(uint8_t r, uint8_t g, uint8_t b, int w = 4, int h = 4) {
        width_ = w;
        height_ = h;
        frame_rgba_.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
        for (size_t i = 0; i < static_cast<size_t>(w) * static_cast<size_t>(h);
             ++i) {
            frame_rgba_[i * 4 + 0] = r;
            frame_rgba_[i * 4 + 1] = g;
            frame_rgba_[i * 4 + 2] = b;
            frame_rgba_[i * 4 + 3] = 255;
        }
        ++seq_;
    }

    bool HasAudio() const override { return has_audio_; }

    size_t DrainAudioSamples(std::vector<float>& out_samples) override {
        out_samples = std::move(audio_samples_);
        audio_samples_.clear();
        return out_samples.size();
    }

    void PushAudioSamples(const std::vector<float>& samples) {
        has_audio_ = true;
        audio_samples_.insert(
            audio_samples_.end(), samples.begin(), samples.end());
    }

private:
    std::string url_;
    FeedConnectionState state_ = FeedConnectionState::kDisconnected;
    std::string error_;
    int width_ = 0;
    int height_ = 0;
    uint64_t seq_ = 0;
    std::vector<uint8_t> frame_rgba_;
    bool has_audio_ = false;
    std::vector<float> audio_samples_;
};

TEST(RtspFeedReaderTest, ValidatesRtspUrls) {
    std::string err;
    EXPECT_TRUE(RtspFeedReader::ValidateRtspUrl("rtsp://192.168.1.50/stream", err));
    EXPECT_TRUE(err.empty());
    EXPECT_TRUE(RtspFeedReader::ValidateRtspUrl("rtsps://user:pass@cam.local:554/live", err));
    EXPECT_TRUE(RtspFeedReader::ValidateRtspUrl("RTSP://[::1]:8554/test", err));

    EXPECT_FALSE(RtspFeedReader::ValidateRtspUrl("", err));
    EXPECT_FALSE(err.empty());
    EXPECT_FALSE(RtspFeedReader::ValidateRtspUrl("http://192.168.1.50/stream", err));
    EXPECT_FALSE(RtspFeedReader::ValidateRtspUrl("rtsp://", err));
    EXPECT_FALSE(RtspFeedReader::ValidateRtspUrl("rtsp://cam.local:99999/live", err));
    EXPECT_FALSE(RtspFeedReader::ValidateRtspUrl("rtsp://cam.local:abc/live", err));
    EXPECT_FALSE(RtspFeedReader::ValidateRtspUrl("rtsp://cam local/live", err));
}

TEST(FeedManagerWindowTest, ComputesGridColumnsWithMinimum320pxWidth) {
    EXPECT_EQ(FeedManagerWindow::ComputeGridColumns(0.0f), 1);
    EXPECT_EQ(FeedManagerWindow::ComputeGridColumns(319.0f), 1);
    EXPECT_EQ(FeedManagerWindow::ComputeGridColumns(320.0f), 1);
    EXPECT_EQ(FeedManagerWindow::ComputeGridColumns(639.0f), 1);
    EXPECT_EQ(FeedManagerWindow::ComputeGridColumns(640.0f), 2);
    EXPECT_EQ(FeedManagerWindow::ComputeGridColumns(960.0f), 3);
    EXPECT_EQ(FeedManagerWindow::ComputeGridColumns(1280.0f), 4);
}

TEST(FeedManagerWindowTest, AddEditAndRemoveFeeds) {
    std::vector<FeedConfig> feeds;
    FeedManagerWindow mgr(feeds, []() {
        return std::make_unique<FakeFeedReader>();
    });

    int changed_count = 0;
    mgr.SetCallbacks({
        .on_feeds_changed = [&](const std::vector<FeedConfig>&) { ++changed_count; }
    });

    // Add dialog validation rejects invalid URL and empty name
    mgr.OpenAddFeedDialog();
    EXPECT_TRUE(mgr.IsFeedDialogOpen());
    EXPECT_FALSE(mgr.IsEditingExistingFeed());

    mgr.SetDialogFields("Arena Cam 1", "http://not-rtsp/stream");
    EXPECT_FALSE(mgr.ValidateAndConnectDialogUrl());
    EXPECT_FALSE(mgr.GetDialogError().empty());
    EXPECT_FALSE(mgr.ConfirmFeedDialog());
    EXPECT_EQ(feeds.size(), 0u);

    // Valid URL connects and confirms
    mgr.SetDialogFields("Arena Cam 1", "rtsp://10.0.0.10:554/stream1");
    EXPECT_TRUE(mgr.ValidateAndConnectDialogUrl());
    EXPECT_TRUE(mgr.GetDialogError().empty());
    EXPECT_EQ(mgr.GetDialogConnectionState(), FeedConnectionState::kConnected);
    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    EXPECT_FALSE(mgr.IsFeedDialogOpen());
    ASSERT_EQ(feeds.size(), 1u);
    EXPECT_EQ(feeds[0].name, "Arena Cam 1");
    EXPECT_EQ(feeds[0].url, "rtsp://10.0.0.10:554/stream1");
    EXPECT_EQ(changed_count, 1);

    // Edit existing feed
    mgr.OpenEditFeedDialog(0);
    EXPECT_TRUE(mgr.IsFeedDialogOpen());
    EXPECT_TRUE(mgr.IsEditingExistingFeed());
    EXPECT_EQ(mgr.GetDialogName(), "Arena Cam 1");
    EXPECT_EQ(mgr.GetDialogUrl(), "rtsp://10.0.0.10:554/stream1");

    mgr.SetDialogFields("Main Arena", "rtsp://10.0.0.11:554/hd");
    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    ASSERT_EQ(feeds.size(), 1u);
    EXPECT_EQ(feeds[0].name, "Main Arena");
    EXPECT_EQ(feeds[0].url, "rtsp://10.0.0.11:554/hd");
    EXPECT_EQ(changed_count, 2);

    // Remove existing feed
    mgr.OpenEditFeedDialog(0);
    EXPECT_TRUE(mgr.RemoveEditingFeed());
    EXPECT_FALSE(mgr.IsFeedDialogOpen());
    EXPECT_TRUE(feeds.empty());
    EXPECT_EQ(changed_count, 3);
}

TEST(FeedManagerWindowTest, GlobalConfigSerializesFeeds) {
    const std::string temp_path = "test_global_config_feeds.yaml";
    GlobalConfig cfg;
    cfg.host = "127.0.0.1";
    cfg.port = 8001;
    cfg.feeds.push_back({"Cam A", "rtsp://192.168.1.10/live"});
    cfg.feeds.push_back({"Cam B", "rtsps://192.168.1.11:554/sub"});

    ASSERT_TRUE(ConfigSerializer::SaveGlobalConfig(temp_path, cfg));

    GlobalConfig loaded;
    ASSERT_TRUE(ConfigSerializer::LoadGlobalConfig(temp_path, loaded));
    ASSERT_EQ(loaded.feeds.size(), 2u);
    EXPECT_EQ(loaded.feeds[0].name, "Cam A");
    EXPECT_EQ(loaded.feeds[0].url, "rtsp://192.168.1.10/live");
    EXPECT_EQ(loaded.feeds[1].name, "Cam B");
    EXPECT_EQ(loaded.feeds[1].url, "rtsps://192.168.1.11:554/sub");

    std::filesystem::remove(temp_path);
}

TEST(FeedManagerWindowTest, MainControlWindowFeedsButtonTriggersCallback) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    MainControlWindow win("test_ctrl_feeds.yaml", global_cfg, ui_cfg, store, client);
    bool feeds_opened = false;
    MainControlWindow::Callbacks cbs;
    cbs.on_open_feeds = [&]() { feeds_opened = true; };
    win.SetCallbacks(cbs);

    win.ClickFeeds();
    EXPECT_TRUE(feeds_opened);
}

TEST(FeedManagerWindowTest, ListsFeedContainersAndAssignsFeed) {
    std::vector<FeedConfig> feeds = {
        {"Cam 1", "rtsp://10.0.0.1/stream1"},
        {"Cam 2", "rtsp://10.0.0.2/stream2"},
    };

    UIConfig ui_cfg;
    SceneConfig scene1;
    scene1.id = 1;
    scene1.name = "Scene 1";
    WindowConfig win1;
    win1.id = 1;
    win1.scene_id = 1;
    ElementConfig feed_el1;
    feed_el1.type = "feed";
    feed_el1.feed_container_name = "Main Arena";
    ElementConfig text_el;
    text_el.type = "user_text";
    text_el.feed_container_name = "Ignored";
    ElementConfig unnamed_feed;
    unnamed_feed.type = "feed";
    scene1.elements = {feed_el1, text_el, unnamed_feed};

    SceneConfig scene2;
    scene2.id = 2;
    scene2.name = "Scene 2";
    WindowConfig win2;
    win2.id = 2;
    win2.scene_id = 2;
    ElementConfig feed_el2;
    feed_el2.type = "feed";
    feed_el2.feed_container_name = "Side View";
    ElementConfig dup_feed;
    dup_feed.type = "feed";
    dup_feed.feed_container_name = "Main Arena";
    scene2.elements = {feed_el2, dup_feed};

    TemplateConfig tpl;
    tpl.id = 10;
    ElementConfig tpl_feed;
    tpl_feed.type = "feed";
    tpl_feed.feed_container_name = "PiP Overlay";
    tpl.elements = {tpl_feed};

    ui_cfg.scenes = {scene1, scene2};
    ui_cfg.windows = {win1, win2};
    ui_cfg.templates = {tpl};

    FeedManagerWindow mgr(
        feeds,
        []() { return std::make_unique<FakeFeedReader>(); },
        &ui_cfg);

    int ui_changed_count = 0;
    mgr.SetCallbacks({
        .on_ui_config_changed = [&](const UIConfig&) { ++ui_changed_count; }
    });

    const std::vector<std::string> containers = mgr.GetFeedContainerNames();
    ASSERT_EQ(containers.size(), 3u);
    EXPECT_EQ(containers[0], "Main Arena");
    EXPECT_EQ(containers[1], "Side View");
    EXPECT_EQ(containers[2], "PiP Overlay");

    EXPECT_TRUE(mgr.GetAssignedContainerForFeed(0).empty());
    EXPECT_TRUE(mgr.GetAssignedContainerForFeed(1).empty());

    // Assign Cam 1 to Main Arena (updates both Main Arena elements)
    EXPECT_TRUE(mgr.AssignFeedToContainer(0, "Main Arena"));
    EXPECT_EQ(ui_changed_count, 1);
    EXPECT_EQ(mgr.GetAssignedContainerForFeed(0), "Main Arena");
    EXPECT_EQ(ui_cfg.scenes[0].elements[0].feed_name, "Cam 1");
    EXPECT_EQ(ui_cfg.scenes[1].elements[1].feed_name, "Cam 1");

    // Reassign Cam 1 to Side View (clears Main Arena, sets Side View)
    EXPECT_TRUE(mgr.AssignFeedToContainer(0, "Side View"));
    EXPECT_EQ(ui_changed_count, 2);
    EXPECT_EQ(mgr.GetAssignedContainerForFeed(0), "Side View");
    EXPECT_TRUE(ui_cfg.scenes[0].elements[0].feed_name.empty());
    EXPECT_TRUE(ui_cfg.scenes[1].elements[1].feed_name.empty());
    EXPECT_EQ(ui_cfg.scenes[1].elements[0].feed_name, "Cam 1");

    // Assign Cam 2 to Side View (replaces Cam 1 in Side View)
    EXPECT_TRUE(mgr.AssignFeedToContainer(1, "Side View"));
    EXPECT_EQ(ui_changed_count, 3);
    EXPECT_TRUE(mgr.GetAssignedContainerForFeed(0).empty());
    EXPECT_EQ(mgr.GetAssignedContainerForFeed(1), "Side View");
    EXPECT_EQ(ui_cfg.scenes[1].elements[0].feed_name, "Cam 2");

    // Clear Cam 2 assignment
    EXPECT_TRUE(mgr.AssignFeedToContainer(1, ""));
    EXPECT_EQ(ui_changed_count, 4);
    EXPECT_TRUE(mgr.GetAssignedContainerForFeed(1).empty());
    EXPECT_TRUE(ui_cfg.scenes[1].elements[0].feed_name.empty());

    // Renaming and removing an assigned feed updates UIConfig (feed & player_hud)
    ElementConfig hud_el;
    hud_el.type = "player_hud";
    hud_el.feed_name = "Cam 1";
    ui_cfg.scenes[0].elements.push_back(hud_el);

    EXPECT_TRUE(mgr.AssignFeedToContainer(0, "PiP Overlay"));
    EXPECT_EQ(ui_cfg.templates[0].elements[0].feed_name, "Cam 1");
    mgr.OpenEditFeedDialog(0);
    mgr.SetDialogFields("Cam 1 Renamed", "rtsp://10.0.0.1/stream1");
    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    EXPECT_EQ(ui_cfg.templates[0].elements[0].feed_name, "Cam 1 Renamed");
    EXPECT_EQ(ui_cfg.scenes[0].elements.back().feed_name, "Cam 1 Renamed");

    mgr.OpenEditFeedDialog(0);
    EXPECT_TRUE(mgr.RemoveEditingFeed());
    EXPECT_TRUE(ui_cfg.templates[0].elements[0].feed_name.empty());
    EXPECT_TRUE(ui_cfg.scenes[0].elements.back().feed_name.empty());
}

TEST(FeedStreamManagerTest, ConnectsImmediatelyMaintainsAndSharesReaders) {
    std::vector<FakeFeedReader*> created_readers;
    bool next_error = false;
    FeedStreamManager stream_mgr(
        [&]() {
            auto reader = std::make_unique<FakeFeedReader>();
            reader->simulate_error = next_error;
            created_readers.push_back(reader.get());
            return reader;
        },
        1000);

    std::vector<FeedConfig> feeds = {
        {"Cam 1", "rtsp://10.0.0.1/stream1"},
    };
    stream_mgr.SetFeeds(feeds);
    ASSERT_EQ(created_readers.size(), 1u);
    auto shared_reader = stream_mgr.GetReader("Cam 1");
    ASSERT_NE(shared_reader, nullptr);
    EXPECT_EQ(shared_reader->GetState(), FeedConnectionState::kConnected);
    EXPECT_EQ(created_readers[0]->open_calls, 1);

    // FeedManagerWindow using shared stream_mgr does not open a second reader
    // or close the shared reader on Close().
    FeedManagerWindow mgr(feeds);
    mgr.SetFeedStreamManager(&stream_mgr);
    EXPECT_EQ(mgr.GetFeedState(0), FeedConnectionState::kConnected);
    EXPECT_EQ(created_readers.size(), 1u);
    mgr.Close();
    EXPECT_EQ(shared_reader->GetState(), FeedConnectionState::kConnected);
    EXPECT_EQ(created_readers[0]->close_calls, 0);

    // Simulate a dropped/errored connection and verify reconnect after interval.
    created_readers[0]->Close();
    EXPECT_EQ(shared_reader->GetState(), FeedConnectionState::kDisconnected);
    stream_mgr.MaintainConnections(1000);
    EXPECT_EQ(created_readers[0]->open_calls, 1);
    stream_mgr.MaintainConnections(1500);
    EXPECT_EQ(created_readers[0]->open_calls, 1);
    stream_mgr.MaintainConnections(2000);
    EXPECT_EQ(created_readers[0]->open_calls, 2);
    EXPECT_EQ(shared_reader->GetState(), FeedConnectionState::kConnected);

    // Changing URL closes old reader and opens new one.
    feeds[0].url = "rtsp://10.0.0.1/stream2";
    stream_mgr.SetFeeds(feeds);
    EXPECT_EQ(static_cast<FakeFeedReader*>(shared_reader.get())->close_calls, 2);
    ASSERT_EQ(created_readers.size(), 2u);
    auto reader2 = stream_mgr.GetReader("Cam 1");
    ASSERT_NE(reader2, nullptr);
    EXPECT_EQ(reader2->GetUrl(), "rtsp://10.0.0.1/stream2");

    // Removing feed closes reader.
    stream_mgr.SetFeeds({});
    EXPECT_EQ(stream_mgr.GetReader("Cam 1"), nullptr);
    EXPECT_EQ(static_cast<FakeFeedReader*>(reader2.get())->close_calls, 1);
}

TEST(RtspFeedReaderTest, ValidatesFeedSourcesIncludingVideoFiles) {
    std::string err;
    EXPECT_TRUE(RtspFeedReader::ValidateFeedSource("rtsp://10.0.0.1/live", err));
    EXPECT_TRUE(RtspFeedReader::ValidateFeedSource("rtmp://10.0.0.1/live", err));
    EXPECT_TRUE(RtspFeedReader::ValidateFeedSource("rtmps://10.0.0.1:1935/live/cam", err));
    EXPECT_FALSE(RtspFeedReader::ValidateFeedSource("http://10.0.0.1/live", err));
    EXPECT_FALSE(RtspFeedReader::ValidateFeedSource("nonexistent_video_file.mp4", err));

    const std::string temp_video = "test_feed_source_dummy.mp4";
    {
        std::ofstream ofs(temp_video, std::ios::binary);
        ofs << "dummy";
    }
    EXPECT_TRUE(RtspFeedReader::ValidateFeedSource(temp_video, err));
    EXPECT_TRUE(err.empty());
    std::filesystem::remove(temp_video);
}

TEST(FeedManagerWindowTest, AcceptsExistingVideoFileAsFeed) {
    const std::string temp_video = "test_feed_manager_video.mp4";
    {
        std::ofstream ofs(temp_video, std::ios::binary);
        ofs << "dummy";
    }

    std::vector<FeedConfig> feeds;
    FeedManagerWindow mgr(feeds, []() {
        return std::make_unique<FakeFeedReader>();
    });

    mgr.OpenAddFeedDialog();
    mgr.SetDialogFields("Loop Clip", "missing_clip.mp4");
    EXPECT_FALSE(mgr.ValidateAndConnectDialogUrl());
    EXPECT_FALSE(mgr.ConfirmFeedDialog());
    EXPECT_TRUE(feeds.empty());

    mgr.SetDialogFields("Loop Clip", temp_video);
    EXPECT_TRUE(mgr.ValidateAndConnectDialogUrl());
    EXPECT_EQ(mgr.GetDialogConnectionState(), FeedConnectionState::kConnected);
    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    ASSERT_EQ(feeds.size(), 1u);
    EXPECT_EQ(feeds[0].name, "Loop Clip");
    EXPECT_EQ(feeds[0].url, temp_video);

    std::filesystem::remove(temp_video);
}

TEST(FeedManagerWindowTest, AcceptsRtmpUrlAsFeed) {
    std::vector<FeedConfig> feeds;
    FeedManagerWindow mgr(feeds, []() {
        return std::make_unique<FakeFeedReader>();
    });

    mgr.OpenAddFeedDialog();
    mgr.SetDialogFields("GoPro", "rtmp://127.0.0.1:1935/live/gopro");
    EXPECT_TRUE(mgr.ValidateAndConnectDialogUrl());
    EXPECT_EQ(mgr.GetDialogConnectionState(), FeedConnectionState::kConnected);
    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    ASSERT_EQ(feeds.size(), 1u);
    EXPECT_EQ(feeds[0].name, "GoPro");
    EXPECT_EQ(feeds[0].url, "rtmp://127.0.0.1:1935/live/gopro");
    EXPECT_EQ(feeds[0].latency_ms, 0);
}

TEST(FeedManagerWindowTest, FeedLatencyDefaultsToZeroAndRoundTrips) {
    FeedConfig default_feed;
    EXPECT_EQ(default_feed.latency_ms, 0);

    const std::string temp_path = "test_global_config_feed_latency.yaml";
    GlobalConfig cfg;
    cfg.feeds.push_back({"Cam Default", "rtsp://192.168.1.10/live"});
    cfg.feeds.push_back({"Cam Delayed", "rtmp://192.168.1.11/live", 325});
    cfg.feeds.push_back({"Cam Lead", "rtsp://192.168.1.12/live", -45});

    ASSERT_TRUE(ConfigSerializer::SaveGlobalConfig(temp_path, cfg));

    GlobalConfig loaded;
    ASSERT_TRUE(ConfigSerializer::LoadGlobalConfig(temp_path, loaded));
    ASSERT_EQ(loaded.feeds.size(), 3u);
    EXPECT_EQ(loaded.feeds[0].latency_ms, 0);
    EXPECT_EQ(loaded.feeds[1].latency_ms, 325);
    EXPECT_EQ(loaded.feeds[2].latency_ms, -45);
    std::filesystem::remove(temp_path);

    // Legacy YAML without latency_ms field defaults to 0
    const std::string legacy_path = "test_global_config_legacy_feed.yaml";
    {
        std::ofstream ofs(legacy_path);
        ofs << "feeds:\n"
            << "  - name: Legacy Cam\n"
            << "    url: rtsp://10.0.0.5/stream\n";
    }
    GlobalConfig legacy_loaded;
    ASSERT_TRUE(ConfigSerializer::LoadGlobalConfig(legacy_path, legacy_loaded));
    ASSERT_EQ(legacy_loaded.feeds.size(), 1u);
    EXPECT_EQ(legacy_loaded.feeds[0].latency_ms, 0);
    std::filesystem::remove(legacy_path);
}

TEST(FeedManagerWindowTest, FeedDialogLatencyFieldAndValidation) {
    std::vector<FeedConfig> feeds;
    FeedManagerWindow mgr(feeds, []() {
        return std::make_unique<FakeFeedReader>();
    });

    mgr.OpenAddFeedDialog();
    EXPECT_EQ(mgr.GetDialogLatencyMs(), 0);
    EXPECT_EQ(mgr.GetDialogLatencyText(), "0");
    EXPECT_TRUE(mgr.IsDialogLatencyValid());

    mgr.SetDialogFields("Arena Cam", "rtsp://10.0.0.10/stream");
    EXPECT_FALSE(mgr.SetDialogLatencyFromText("not_an_int"));
    EXPECT_FALSE(mgr.IsDialogLatencyValid());
    EXPECT_FALSE(mgr.ConfirmFeedDialog());
    EXPECT_FALSE(mgr.GetDialogError().empty());
    EXPECT_TRUE(feeds.empty());

    EXPECT_TRUE(mgr.SetDialogLatencyFromText("275"));
    EXPECT_TRUE(mgr.IsDialogLatencyValid());
    EXPECT_EQ(mgr.GetDialogLatencyMs(), 275);
    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    ASSERT_EQ(feeds.size(), 1u);
    EXPECT_EQ(feeds[0].latency_ms, 275);

    mgr.OpenEditFeedDialog(0);
    EXPECT_EQ(mgr.GetDialogLatencyMs(), 275);
    EXPECT_EQ(mgr.GetDialogLatencyText(), "275");
    EXPECT_TRUE(mgr.SetDialogLatencyFromText("150"));
    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    ASSERT_EQ(feeds.size(), 1u);
    EXPECT_EQ(feeds[0].latency_ms, 150);
}

TEST(FeedManagerWindowTest, FeedDialogManualLatencyMeasurementUpdatesFeed) {
    std::vector<FeedConfig> feeds = {
        {"Arena Cam", "rtsp://10.0.0.10/stream", 50},
    };
    FeedManagerWindow mgr(feeds, []() {
        return std::make_unique<FakeFeedReader>();
    });
    int beep_count = 0;
    mgr.SetLatencyBeepCallback([&](int, int) { ++beep_count; });

    // Cancel after measuring discards change to feed
    mgr.OpenEditFeedDialog(0);
    EXPECT_TRUE(mgr.StartDialogManualLatency(false, 1000));
    ASSERT_NE(mgr.GetFeedLatencyMeter(), nullptr);
    mgr.GetFeedLatencyMeter()->Update(6000);
    EXPECT_EQ(beep_count, 1);
    EXPECT_TRUE(mgr.GetFeedLatencyMeter()->TriggerResponse(6245));
    EXPECT_EQ(mgr.GetDialogLatencyMs(), 245);
    EXPECT_EQ(mgr.GetDialogLatencyText(), "245");
    mgr.CancelFeedDialog();
    EXPECT_EQ(feeds[0].latency_ms, 50);

    // Confirm after measuring persists new latency to feed
    mgr.OpenEditFeedDialog(0);
    EXPECT_TRUE(mgr.StartDialogManualLatency(false, 2000));
    mgr.GetFeedLatencyMeter()->Update(7000);
    EXPECT_EQ(beep_count, 2);
    EXPECT_TRUE(mgr.GetFeedLatencyMeter()->TriggerResponse(7310));
    EXPECT_EQ(mgr.GetDialogLatencyMs(), 310);
    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    EXPECT_EQ(feeds[0].latency_ms, 310);
}

TEST(FeedManagerWindowTest, FeedDialogAutomaticLatencyMeasurementUpdatesFeed) {
    std::vector<FeedConfig> feeds = {
        {"GoPro", "rtmp://127.0.0.1:1935/live/gopro", 0},
    };
    FakeFeedReader* latest_auto_reader = nullptr;
    FeedManagerWindow mgr(feeds, [&]() {
        auto reader = std::make_unique<FakeFeedReader>();
        latest_auto_reader = reader.get();
        return reader;
    });

    // Empty/invalid URL fails automatic latency startup
    mgr.OpenAddFeedDialog();
    mgr.SetDialogFields("Bad", "http://invalid/stream");
    EXPECT_FALSE(mgr.StartDialogAutomaticLatency(false, 1000));
    EXPECT_FALSE(mgr.GetDialogError().empty());
    mgr.CancelFeedDialog();

    // Valid feed URL measures red -> countdown -> green and updates feed latency
    mgr.OpenEditFeedDialog(0);
    EXPECT_TRUE(mgr.StartDialogAutomaticLatency(false, 1000));
    ASSERT_NE(latest_auto_reader, nullptr);
    EXPECT_EQ(latest_auto_reader->GetUrl(), "rtmp://127.0.0.1:1935/live/gopro");

    latest_auto_reader->PushSolidColor(220, 20, 20);
    mgr.GetFeedLatencyMeter()->Update(2000);
    EXPECT_EQ(
        mgr.GetFeedLatencyMeter()->GetAutoPhase(),
        LatencyMeterWindow::AutoPhase::kCountdownToGreen);

    mgr.GetFeedLatencyMeter()->Update(5000);
    EXPECT_EQ(
        mgr.GetFeedLatencyMeter()->GetAutoPhase(),
        LatencyMeterWindow::AutoPhase::kWaitingForGreen);

    latest_auto_reader->PushSolidColor(20, 220, 20);
    mgr.GetFeedLatencyMeter()->Update(5420);
    EXPECT_EQ(
        mgr.GetFeedLatencyMeter()->GetAutoPhase(),
        LatencyMeterWindow::AutoPhase::kMeasured);
    EXPECT_EQ(mgr.GetDialogLatencyMs(), 420);
    EXPECT_EQ(mgr.GetDialogLatencyText(), "420");

    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    EXPECT_EQ(feeds[0].latency_ms, 420);
}

TEST(FeedManagerWindowTest, AutomaticLatencyReusesExistingStreamConnection) {
    int created_count = 0;
    FakeFeedReader* shared_raw = nullptr;
    FeedStreamManager stream_mgr([&]() -> std::unique_ptr<IFeedReader> {
        ++created_count;
        auto r = std::make_unique<FakeFeedReader>();
        shared_raw = r.get();
        return r;
    });

    std::vector<FeedConfig> feeds = {
        {"Cam 1", "rtmp://127.0.0.1:1935/live/gopro", 0},
    };
    stream_mgr.SetFeeds(feeds);
    ASSERT_EQ(created_count, 1);
    ASSERT_NE(shared_raw, nullptr);
    EXPECT_EQ(shared_raw->open_calls, 1);

    FeedManagerWindow mgr(feeds, [&]() -> std::unique_ptr<IFeedReader> {
        ++created_count;
        return std::make_unique<FakeFeedReader>();
    });
    mgr.SetFeedStreamManager(&stream_mgr);

    mgr.OpenEditFeedDialog(0);
    // Editing an existing feed reuses the FeedStreamManager reader
    EXPECT_EQ(created_count, 1);
    EXPECT_EQ(shared_raw->open_calls, 1);

    // Starting automatic latency reuses the existing reader without opening a
    // second connection
    ASSERT_TRUE(mgr.StartDialogAutomaticLatency(false, 0));
    EXPECT_EQ(created_count, 1);
    EXPECT_EQ(shared_raw->open_calls, 1);

    shared_raw->PushSolidColor(220, 20, 20);
    mgr.GetFeedLatencyMeter()->Update(2000);
    mgr.GetFeedLatencyMeter()->Update(5000);
    shared_raw->PushSolidColor(20, 220, 20);
    mgr.GetFeedLatencyMeter()->Update(5350);
    EXPECT_EQ(mgr.GetDialogLatencyMs(), 350);

    // Closing the edit dialog / latency meter must NOT close the shared reader
    mgr.CancelFeedDialog();
    EXPECT_EQ(shared_raw->close_calls, 0);
    EXPECT_EQ(shared_raw->GetState(), FeedConnectionState::kConnected);
}

TEST(FeedStreamManagerTest, ComputesEffectiveFeedDelayClampedToZero) {
    EXPECT_EQ(
        FeedStreamManager::ComputeEffectiveFeedDelayMs(false, 2000, 500), 0);
    EXPECT_EQ(
        FeedStreamManager::ComputeEffectiveFeedDelayMs(true, 2000, 500), 1500);
    EXPECT_EQ(
        FeedStreamManager::ComputeEffectiveFeedDelayMs(true, 2000, 2500), 0);
    EXPECT_EQ(
        FeedStreamManager::ComputeEffectiveFeedDelayMs(true, 2000, 0), 2000);
}

TEST(FeedStreamManagerTest, BuffersAndDelaysFeedFramesInMemory) {
    FakeFeedReader* raw_reader = nullptr;
    FeedStreamManager stream_mgr([&]() -> std::unique_ptr<IFeedReader> {
        auto r = std::make_unique<FakeFeedReader>();
        raw_reader = r.get();
        return r;
    });

    std::vector<FeedConfig> feeds = {
        {"Cam 1", "rtsp://10.0.0.1/cam1", 500},
    };
    stream_mgr.SetFeeds(feeds);
    stream_mgr.SetStreamDelay(true, 2000);  // Effective delay = 1500ms
    ASSERT_NE(raw_reader, nullptr);

    // Frame 1 arrives at t=1000ms (due at t=2500ms)
    raw_reader->PushSolidColor(100, 10, 10, 2, 2);
    stream_mgr.MaintainConnections(1000);

    std::vector<uint8_t> out_rgba;
    int out_w = 0, out_h = 0;
    uint64_t out_seq = 0;

    // Not due yet at t=2499ms
    EXPECT_FALSE(stream_mgr.CopyFeedFrameRgba(
        "Cam 1", out_rgba, out_w, out_h, out_seq, 2499));

    // Frame 2 arrives at t=1500ms (due at t=3000ms)
    raw_reader->PushSolidColor(200, 20, 20, 2, 2);
    stream_mgr.MaintainConnections(1500);

    // At t=2500ms, Frame 1 is due and returned (not Frame 2!)
    EXPECT_TRUE(stream_mgr.CopyFeedFrameRgba(
        "Cam 1", out_rgba, out_w, out_h, out_seq, 2500));
    ASSERT_EQ(out_rgba.size(), 16u);
    EXPECT_EQ(out_rgba[0], 100);

    // At t=3000ms, Frame 2 is due and returned
    EXPECT_TRUE(stream_mgr.CopyFeedFrameRgba(
        "Cam 1", out_rgba, out_w, out_h, out_seq, 3000));
    ASSERT_EQ(out_rgba.size(), 16u);
    EXPECT_EQ(out_rgba[0], 200);
}

TEST(FeedManagerWindowTest, FeedFocusPlayerDefaultsToNoneAndRoundTrips) {
    FeedConfig default_feed;
    EXPECT_EQ(default_feed.focus_player_index, -1);

    const std::string temp_path = "test_global_config_feed_focus_player.yaml";
    GlobalConfig cfg;
    cfg.feeds.push_back({"Cam Unassigned", "rtsp://192.168.1.10/live"});
    cfg.feeds.push_back({"Cam FP1", "rtmp://192.168.1.11/live", 100, 0});
    cfg.feeds.push_back({"Cam FP2", "rtsp://192.168.1.12/live", 250, 1});

    ASSERT_TRUE(ConfigSerializer::SaveGlobalConfig(temp_path, cfg));

    GlobalConfig loaded;
    ASSERT_TRUE(ConfigSerializer::LoadGlobalConfig(temp_path, loaded));
    ASSERT_EQ(loaded.feeds.size(), 3u);
    EXPECT_EQ(loaded.feeds[0].focus_player_index, -1);
    EXPECT_EQ(loaded.feeds[1].focus_player_index, 0);
    EXPECT_EQ(loaded.feeds[2].focus_player_index, 1);
    std::filesystem::remove(temp_path);

    // Legacy YAML without focus_player_index field defaults to -1
    const std::string legacy_path = "test_global_config_legacy_focus.yaml";
    {
        std::ofstream ofs(legacy_path);
        ofs << "feeds:\n"
            << "  - name: Legacy Cam\n"
            << "    url: rtsp://10.0.0.5/stream\n"
            << "    latency_ms: 40\n";
    }
    GlobalConfig legacy_loaded;
    ASSERT_TRUE(ConfigSerializer::LoadGlobalConfig(legacy_path, legacy_loaded));
    ASSERT_EQ(legacy_loaded.feeds.size(), 1u);
    EXPECT_EQ(legacy_loaded.feeds[0].focus_player_index, -1);
    std::filesystem::remove(legacy_path);
}

TEST(
    FeedManagerWindowTest,
    FeedDialogFocusPlayerDropdownMatchesStreamControlAndPersists) {
    const auto dropdown_opts = FeedManagerWindow::GetFocusPlayerDropdownOptions();
    const auto stream_slots = MainControlWindow::GetFocusPlayerSlotOptions();
    ASSERT_EQ(dropdown_opts.size(), 1u + stream_slots.size());
    EXPECT_EQ(dropdown_opts[0].first, -1);
    EXPECT_EQ(dropdown_opts[0].second, "No focus player");
    EXPECT_EQ(dropdown_opts[1].first, 0);
    EXPECT_EQ(dropdown_opts[1].second, "Focus Player 1");
    EXPECT_EQ(dropdown_opts[2].first, 1);
    EXPECT_EQ(dropdown_opts[2].second, "Focus Player 2");

    std::vector<FeedConfig> feeds;
    FeedManagerWindow mgr(feeds, []() {
        return std::make_unique<FakeFeedReader>();
    });
    int feeds_changed_count = 0;
    mgr.SetCallbacks({
        .on_feeds_changed = [&](const std::vector<FeedConfig>&) {
            ++feeds_changed_count;
        }
    });

    mgr.OpenAddFeedDialog();
    EXPECT_EQ(mgr.GetDialogFocusPlayerIndex(), -1);
    EXPECT_EQ(mgr.GetDialogFocusPlayerDropdownText(), "No focus player");

    EXPECT_FALSE(mgr.SetDialogFocusPlayerIndex(99));
    EXPECT_EQ(mgr.GetDialogFocusPlayerIndex(), -1);

    mgr.SetDialogFields("Player Cam 1", "rtsp://10.0.0.10/cam1");
    EXPECT_TRUE(mgr.SetDialogFocusPlayerIndex(0));
    EXPECT_EQ(mgr.GetDialogFocusPlayerIndex(), 0);
    EXPECT_EQ(mgr.GetDialogFocusPlayerDropdownText(), "Focus Player 1");
    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    ASSERT_EQ(feeds.size(), 1u);
    EXPECT_EQ(feeds[0].focus_player_index, 0);
    EXPECT_EQ(mgr.GetFeedFocusPlayerIndex(0), 0);
    EXPECT_EQ(feeds_changed_count, 1);

    mgr.OpenEditFeedDialog(0);
    EXPECT_EQ(mgr.GetDialogFocusPlayerIndex(), 0);
    EXPECT_EQ(mgr.GetDialogFocusPlayerDropdownText(), "Focus Player 1");
    EXPECT_TRUE(mgr.SetDialogFocusPlayerIndex(1));
    EXPECT_EQ(mgr.GetDialogFocusPlayerDropdownText(), "Focus Player 2");
    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    EXPECT_EQ(feeds[0].focus_player_index, 1);
    EXPECT_EQ(feeds_changed_count, 2);

    // Direct assignment validates index and clears back to No focus player
    EXPECT_FALSE(mgr.AssignFeedFocusPlayer(0, 5));
    EXPECT_EQ(feeds[0].focus_player_index, 1);
    EXPECT_TRUE(mgr.AssignFeedFocusPlayer(0, -1));
    EXPECT_EQ(feeds[0].focus_player_index, -1);
    EXPECT_EQ(feeds_changed_count, 3);
}

TEST(FeedManagerWindowTest, FeedDialogSelectsAndPersistsColorProfile) {
    const std::filesystem::path test_dir = "test_feed_color_profile_temp";
    std::filesystem::remove_all(test_dir);
    std::filesystem::create_directories(test_dir);

    std::vector<FeedConfig> feeds;
    FeedManagerWindow mgr(
        feeds,
        []() { return std::make_unique<FakeFeedReader>(); });
    mgr.SetColorProfiles({{1, "Arena Bright"}, {2, "UV Boost"}}, test_dir.string());

    int feeds_changed_count = 0;
    mgr.SetCallbacks({
        .on_feeds_changed = [&](const std::vector<FeedConfig>&) {
            ++feeds_changed_count;
        }
    });

    const auto opts = mgr.GetColorProfileDropdownOptions();
    ASSERT_EQ(opts.size(), 3u);
    EXPECT_EQ(opts[0].first, -1);
    EXPECT_EQ(opts[0].second, "None");
    EXPECT_EQ(opts[1].first, 1);
    EXPECT_EQ(opts[2].first, 2);

    mgr.OpenAddFeedDialog();
    EXPECT_EQ(mgr.GetDialogColorProfileId(), -1);
    EXPECT_EQ(mgr.GetDialogColorProfileDropdownText(), "None");
    EXPECT_FALSE(mgr.SetDialogColorProfileId(99));

    mgr.SetDialogFields("Cam 1", "rtsp://10.0.0.10/cam1");
    EXPECT_TRUE(mgr.SetDialogColorProfileId(2));
    EXPECT_EQ(mgr.GetDialogColorProfileId(), 2);
    EXPECT_EQ(mgr.GetDialogColorProfileDropdownText(), "#2 - UV Boost");
    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    ASSERT_EQ(feeds.size(), 1u);
    EXPECT_EQ(feeds[0].color_profile_id, 2);
    EXPECT_EQ(mgr.GetFeedColorProfileId(0), 2);
    EXPECT_EQ(feeds_changed_count, 1);

    // Round-trip via GlobalConfig serialization
    GlobalConfig gcfg;
    gcfg.feeds = feeds;
    const std::string cfg_path = (test_dir / "global_config.yaml").string();
    ASSERT_TRUE(ConfigSerializer::SaveGlobalConfig(cfg_path, gcfg));
    GlobalConfig loaded;
    ASSERT_TRUE(ConfigSerializer::LoadGlobalConfig(cfg_path, loaded));
    ASSERT_EQ(loaded.feeds.size(), 1u);
    EXPECT_EQ(loaded.feeds[0].color_profile_id, 2);

    // Re-open edit dialog and clear back to None
    mgr.OpenEditFeedDialog(0);
    EXPECT_EQ(mgr.GetDialogColorProfileId(), 2);
    EXPECT_TRUE(mgr.SetDialogColorProfileId(-1));
    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    EXPECT_EQ(feeds[0].color_profile_id, -1);

    std::filesystem::remove_all(test_dir);
}

TEST(FeedStreamManagerTest, GetAttachedPlayerResolvesThroughStreamControl) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);
    MainControlWindow control_win(
        "test_stream_attached_player_cfg.yaml",
        global_cfg,
        ui_cfg,
        store,
        client);

    store.UpdateTeamDescription(1, "Fire", "#FF5000", 101);
    store.UpdateTeamDescription(2, "Earth", "#A0FF00", 102);
    store.UpdatePlayerDescription(12, "Alpha", "#102", 1, "scout");
    store.UpdatePlayerDescription(21, "Beta", "#201", 2, "heavy");

    std::vector<FakeFeedReader*> created_readers;
    FeedStreamManager stream_mgr([&]() {
        auto r = std::make_unique<FakeFeedReader>();
        created_readers.push_back(r.get());
        return r;
    });
    stream_mgr.SetStreamControl(&control_win);

    std::vector<FeedConfig> feeds = {
        {"Cam Unassigned", "rtsp://10.0.0.1/cam0", 0, -1},
        {"Cam P1", "rtsp://10.0.0.1/cam1", 0, 0},
        {"Cam P2", "rtsp://10.0.0.1/cam2", 0, 1},
    };
    stream_mgr.SetFeeds(feeds);

    EXPECT_EQ(stream_mgr.GetFocusPlayerIndex("Cam Unassigned"), -1);
    EXPECT_EQ(stream_mgr.GetFocusPlayerIndex("Cam P1"), 0);
    EXPECT_EQ(stream_mgr.GetFocusPlayerIndex("Cam P2"), 1);
    EXPECT_EQ(stream_mgr.GetFocusPlayerIndex("Missing"), -1);

    // No focus players selected in Stream Control yet
    EXPECT_FALSE(stream_mgr.GetAttachedPlayer("Cam Unassigned").has_value());
    EXPECT_FALSE(stream_mgr.GetAttachedPlayer("Cam P1").has_value());
    EXPECT_FALSE(stream_mgr.GetAttachedPlayer("Cam P2").has_value());
    EXPECT_FALSE(stream_mgr.GetAttachedPlayer("Missing").has_value());

    // Select Focus Player 1 and Focus Player 2 in Stream Control
    control_win.SelectFocusPlayer(0, 12);
    control_win.SelectFocusPlayer(1, 21);

    EXPECT_FALSE(stream_mgr.GetAttachedPlayer("Cam Unassigned").has_value());
    const auto p1 = stream_mgr.GetAttachedPlayer("Cam P1");
    ASSERT_TRUE(p1.has_value());
    EXPECT_EQ(p1->id, 12);
    EXPECT_EQ(p1->name, "Alpha");

    const auto p2 = stream_mgr.GetAttachedPlayer("Cam P2");
    ASSERT_TRUE(p2.has_value());
    EXPECT_EQ(p2->id, 21);
    EXPECT_EQ(p2->name, "Beta");

    // Reassigning focus_player_index updates lookup without reconnecting stream
    ASSERT_EQ(created_readers.size(), 3u);
    feeds[1].focus_player_index = 1;
    stream_mgr.SetFeeds(feeds);
    EXPECT_EQ(created_readers[1]->open_calls, 1);
    const auto reassigned = stream_mgr.GetAttachedPlayer("Cam P1", control_win);
    ASSERT_TRUE(reassigned.has_value());
    EXPECT_EQ(reassigned->id, 21);
    EXPECT_EQ(reassigned->name, "Beta");

    // Clearing Focus Player 2 in Stream Control clears attached player lookup
    control_win.SelectFocusPlayer(1, 0);
    EXPECT_FALSE(stream_mgr.GetAttachedPlayer("Cam P1").has_value());
    EXPECT_FALSE(stream_mgr.GetAttachedPlayer("Cam P2").has_value());
}

TEST(RtspFeedReaderTest, ParsesProbeOutputWithAndWithoutAudio) {
    int w = 0;
    int h = 0;
    bool has_audio = false;
    std::string err;

    const std::string video_and_audio =
        "codec_type=video\n"
        "width=1280\n"
        "height=720\n"
        "codec_type=audio\n";
    ASSERT_TRUE(RtspFeedReader::ParseProbeOutput(
        video_and_audio, w, h, has_audio, err));
    EXPECT_EQ(w, 640);
    EXPECT_EQ(h, 360);
    EXPECT_TRUE(has_audio);
    EXPECT_TRUE(err.empty());

    const std::string video_only =
        "width=320\n"
        "height=240\n"
        "codec_type=video\n";
    ASSERT_TRUE(RtspFeedReader::ParseProbeOutput(
        video_only, w, h, has_audio, err));
    EXPECT_EQ(w, 320);
    EXPECT_EQ(h, 240);
    EXPECT_FALSE(has_audio);

    EXPECT_FALSE(RtspFeedReader::ParseProbeOutput(
        "codec_type=audio\n", w, h, has_audio, err));
    EXPECT_FALSE(err.empty());
}

TEST(RtspFeedReaderTest, BuildsFfmpegCommandWithAndWithoutAudioPipe) {
    const std::string no_audio_cmd = RtspFeedReader::BuildFfmpegCommand(
        "rtsp://127.0.0.1:554/live", 640, 360, "");
    EXPECT_NE(no_audio_cmd.find("-an"), std::string::npos);
    EXPECT_EQ(no_audio_cmd.find("pcm_f32le"), std::string::npos);

    const std::string with_audio_cmd = RtspFeedReader::BuildFfmpegCommand(
        "rtsp://127.0.0.1:554/live",
        640,
        360,
        "\\\\.\\pipe\\lf_rtsp_audio_test");
    EXPECT_EQ(with_audio_cmd.find(" -an "), std::string::npos);
    EXPECT_NE(with_audio_cmd.find("-map 0:v:0"), std::string::npos);
    EXPECT_NE(with_audio_cmd.find("-map 0:a:0"), std::string::npos);
    EXPECT_NE(with_audio_cmd.find("-f f32le -acodec pcm_f32le -ac 2 -ar 48000"),
              std::string::npos);
    EXPECT_NE(with_audio_cmd.find("lf_rtsp_audio_test"), std::string::npos);

    const std::string rtmp_audio_cmd = RtspFeedReader::BuildFfmpegCommand(
        "rtmp://127.0.0.1:1935/live/gopro",
        640,
        360,
        "\\\\.\\pipe\\lf_rtmp_audio_test");
    EXPECT_EQ(rtmp_audio_cmd.find("-rtsp_transport"), std::string::npos);
    EXPECT_NE(rtmp_audio_cmd.find("-fflags nobuffer -flags low_delay"),
              std::string::npos);
    EXPECT_NE(rtmp_audio_cmd.find("-map 0:v:0"), std::string::npos);
    EXPECT_NE(rtmp_audio_cmd.find("-map 0:a:0"), std::string::npos);
    EXPECT_NE(rtmp_audio_cmd.find("-f f32le -acodec pcm_f32le -ac 2 -ar 48000"),
              std::string::npos);
    EXPECT_NE(rtmp_audio_cmd.find("lf_rtmp_audio_test"), std::string::npos);
    EXPECT_NE(rtmp_audio_cmd.find("ffmpeg -y "), std::string::npos);
}

TEST(RtspFeedReaderTest, ReadsVideoAndAudioFromLocalMp4File) {
    const std::string temp_mp4 = "test_av_feed_reader_tmp.mp4";
    std::filesystem::remove(temp_mp4);

    const std::string gen_cmd =
        "ffmpeg -y -loglevel error "
        "-f lavfi -i color=c=blue:s=160x120:d=1 "
        "-f lavfi -i sine=frequency=440:duration=1 "
        "-c:v libx264 -c:a aac " +
        temp_mp4;
    if (std::system(gen_cmd.c_str()) != 0 ||
        !std::filesystem::exists(temp_mp4)) {
        GTEST_SKIP() << "ffmpeg not available on PATH to generate test MP4.";
    }

    RtspFeedReader reader;
    ASSERT_TRUE(reader.Open(temp_mp4));

    std::vector<uint8_t> rgba;
    int w = 0;
    int h = 0;
    uint64_t seq = 0;
    bool got_video = false;
    bool got_audio = false;
    std::vector<float> audio;

    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline &&
           (!got_video || !got_audio)) {
        if (reader.CopyLatestFrameRgba(rgba, w, h, seq)) {
            got_video = true;
        }
        std::vector<float> drained;
        if (reader.DrainAudioSamples(drained) > 0) {
            audio.insert(audio.end(), drained.begin(), drained.end());
            got_audio = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

    reader.Close();
    std::filesystem::remove(temp_mp4);

    EXPECT_TRUE(got_video);
    EXPECT_EQ(w, 160);
    EXPECT_EQ(h, 120);
    EXPECT_TRUE(reader.HasAudio() || got_audio);
    EXPECT_TRUE(got_audio);
    EXPECT_FALSE(audio.empty());
}

TEST(FeedStreamManagerTest, RoutesDelayedAudioToMixerAndRemovesClosedFeeds) {
    std::vector<FakeFeedReader*> created_readers;
    FeedStreamManager stream_mgr([&]() -> std::unique_ptr<IFeedReader> {
        auto r = std::make_unique<FakeFeedReader>();
        created_readers.push_back(r.get());
        return r;
    });

    AudioMixer mixer;
    stream_mgr.SetAudioMixer(&mixer);
    stream_mgr.SetStreamDelay(true, 1000);
    stream_mgr.SetFeeds({
        FeedConfig{"Cam 1", "rtsp://10.0.0.1/stream1", 200, -1},
    });
    // Effective delay = 1000 - 200 = 800ms.
    ASSERT_EQ(created_readers.size(), 1u);
    EXPECT_TRUE(mixer.HasStream("Cam 1"));

    created_readers[0]->PushAudioSamples({0.5f, -0.5f});
    stream_mgr.MaintainConnections(1000);
    // Still delayed until 1800ms.
    EXPECT_EQ(mixer.GetBufferedFrameCount("Cam 1"), 0u);

    stream_mgr.MaintainConnections(1799);
    EXPECT_EQ(mixer.GetBufferedFrameCount("Cam 1"), 0u);

    stream_mgr.MaintainConnections(1800);
    EXPECT_EQ(mixer.GetBufferedFrameCount("Cam 1"), 1u);

    mixer.SetStreamVolume("Cam 1", 0.5f);
    const std::vector<float> mixed = mixer.MixFrames(1);
    ASSERT_EQ(mixed.size(), 2u);
    EXPECT_NEAR(mixed[0], 0.25f, 1e-5f);
    EXPECT_NEAR(mixed[1], -0.25f, 1e-5f);

    stream_mgr.SetFeeds({});
    EXPECT_FALSE(mixer.HasStream("Cam 1"));
}

TEST(RtspFeedReaderTest, ResolvesRelativeVideoPathsAcrossSearchDirs) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path base_dir = fs::current_path(ec) / "test_feed_search_dirs";
    const fs::path sub_dir = base_dir / "folder";
    fs::remove_all(base_dir, ec);
    fs::create_directories(sub_dir, ec);

    const fs::path video_root = base_dir / "my_video.mp4";
    const fs::path video_sub = sub_dir / "nested.mp4";
    {
        std::ofstream f1(video_root);
        f1 << "dummy";
        std::ofstream f2(video_sub);
        f2 << "dummy";
    }

    const std::vector<std::string> search_dirs = {base_dir.string()};
    std::string err;
    EXPECT_TRUE(
        RtspFeedReader::ValidateFeedSource("my_video.mp4", err, search_dirs));
    EXPECT_TRUE(
        RtspFeedReader::ValidateFeedSource(
            "folder/nested.mp4", err, search_dirs));
    EXPECT_EQ(
        RtspFeedReader::ResolveFeedSource("my_video.mp4", search_dirs),
        video_root.lexically_normal().generic_string());
    EXPECT_EQ(
        RtspFeedReader::ResolveFeedSource("folder/nested.mp4", search_dirs),
        video_sub.lexically_normal().generic_string());
    EXPECT_EQ(
        RtspFeedReader::ResolveFeedSource("rtsp://10.0.0.1/live", search_dirs),
        "rtsp://10.0.0.1/live");

    // FeedStreamManager resolves relative feed paths using its search dirs.
    std::vector<FakeFeedReader*> created_readers;
    FeedStreamManager stream_mgr([&]() -> std::unique_ptr<IFeedReader> {
        auto r = std::make_unique<FakeFeedReader>();
        created_readers.push_back(r.get());
        return r;
    });
    stream_mgr.SetSearchDirectories(search_dirs);
    stream_mgr.SetFeeds({
        FeedConfig{"Video Cam", "folder/nested.mp4", 0, -1},
    });
    ASSERT_EQ(created_readers.size(), 1u);
    EXPECT_EQ(
        created_readers[0]->GetUrl(),
        video_sub.lexically_normal().generic_string());

    // FeedManagerWindow resolves relative paths when validating & saving feeds.
    std::vector<FeedConfig> feeds;
    FeedManagerWindow mgr(feeds, []() {
        return std::make_unique<FakeFeedReader>();
    });
    mgr.SetSearchDirectories(search_dirs);
    mgr.OpenAddFeedDialog();
    mgr.SetDialogFields("Local Clip", "my_video.mp4");
    EXPECT_TRUE(mgr.ValidateAndConnectDialogUrl());
    EXPECT_TRUE(mgr.ConfirmFeedDialog());
    ASSERT_EQ(feeds.size(), 1u);
    EXPECT_EQ(feeds[0].url, video_root.lexically_normal().generic_string());

    fs::remove_all(base_dir, ec);
}

TEST(FeedManagerWindowTest, VolumeControlsAndSaveUpdateSoundMixDialog) {
    std::vector<FeedConfig> feeds = {
        FeedConfig{"Cam 1", "rtsp://10.0.0.1/cam1", 0, -1, 1.0f},
        FeedConfig{"Mic 1", "rtsp://10.0.0.2/mic1", 0, -1, 0.5f},
    };
    std::vector<SoundMixConfig> mixes;
    AudioMixer mixer;
    mixer.EnsureStream("Cam 1");
    mixer.EnsureStream("Mic 1");
    mixer.SetStreamVolume("Mic 1", 0.5f);

    FeedManagerWindow mgr(feeds, []() {
        return std::make_unique<FakeFeedReader>();
    });
    mgr.SetSoundMixes(&mixes);
    mgr.SetAudioMixer(&mixer);

    int mix_callbacks = 0;
    mgr.SetCallbacks({
        .on_sound_mixes_changed = [&](const std::vector<SoundMixConfig>&) {
            ++mix_callbacks;
        }
    });

    // Adjust volumes via FeedManagerWindow and verify AudioMixer sync.
    EXPECT_TRUE(mgr.SetFeedVolume(0, 0.35f));
    EXPECT_TRUE(mgr.SetFeedVolume(1, 0.90f));
    EXPECT_FALSE(mgr.SetFeedVolume(5, 0.5f));
    EXPECT_FLOAT_EQ(mgr.GetFeedVolume(0), 0.35f);
    EXPECT_FLOAT_EQ(mixer.GetStreamVolume("Cam 1"), 0.35f);
    EXPECT_FLOAT_EQ(mixer.GetStreamVolume("Mic 1"), 0.90f);

    // Save as a new sound mix.
    mgr.OpenSaveSoundMixDialog();
    EXPECT_TRUE(mgr.IsSaveSoundMixDialogOpen());
    EXPECT_EQ(mgr.GetSoundMixDialogTargetIndex(), -1);
    EXPECT_FALSE(mgr.ConfirmSaveSoundMixDialog());
    EXPECT_FALSE(mgr.GetSoundMixDialogError().empty());

    mgr.SetSoundMixDialogName("Intermission");
    EXPECT_TRUE(mgr.ConfirmSaveSoundMixDialog());
    EXPECT_FALSE(mgr.IsSaveSoundMixDialogOpen());
    ASSERT_EQ(mixes.size(), 1u);
    EXPECT_EQ(mixes[0].name, "Intermission");
    EXPECT_FLOAT_EQ(mixes[0].feed_volumes.at("Cam 1"), 0.35f);
    EXPECT_FLOAT_EQ(mixes[0].feed_volumes.at("Mic 1"), 0.90f);
    EXPECT_EQ(mix_callbacks, 1);

    // Duplicate name rejected when saving as a new mix.
    mgr.OpenSaveSoundMixDialog();
    mgr.SetSoundMixDialogName("Intermission");
    EXPECT_FALSE(mgr.ConfirmSaveSoundMixDialog());

    // Adjust volumes and update existing mix.
    EXPECT_TRUE(mgr.SetFeedVolume(0, 0.80f));
    EXPECT_TRUE(mgr.SetFeedVolume(1, 0.25f));
    EXPECT_TRUE(mgr.SetSoundMixDialogTargetIndex(0));
    EXPECT_EQ(mgr.GetSoundMixDialogName(), "Intermission");
    EXPECT_TRUE(mgr.ConfirmSaveSoundMixDialog());
    ASSERT_EQ(mixes.size(), 1u);
    EXPECT_FLOAT_EQ(mixes[0].feed_volumes.at("Cam 1"), 0.80f);
    EXPECT_FLOAT_EQ(mixes[0].feed_volumes.at("Mic 1"), 0.25f);
    EXPECT_EQ(mix_callbacks, 2);
}

}  // namespace
