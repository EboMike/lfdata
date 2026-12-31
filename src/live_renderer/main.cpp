#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_opengl.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>

#include "live_renderer/audio/audio_mixer.hpp"
#include "live_renderer/audio/sdl_audio_output.hpp"
#include "live_renderer/config/config_serializer.hpp"
#include "live_renderer/config/env_loader.hpp"
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/config/preferences_manager.hpp"
#include "live_renderer/config/ui_config.hpp"
#include "live_renderer/feeds/feed_stream_manager.hpp"
#include "live_renderer/network/protocol_parser.hpp"
#include "live_renderer/network/stream_event_delayer.hpp"
#include "live_renderer/network/tcp_consumer_client.hpp"
#include "live_renderer/state/automation_engine.hpp"
#include "live_renderer/state/live_state_store.hpp"
#include "live_renderer/state/mock_game_state.hpp"
#include "live_renderer/state/replay_store.hpp"
#include "live_renderer/windows/feed_manager_window.hpp"
#include "live_renderer/windows/main_control_window.hpp"
#include "live_renderer/windows/ui_editor_window.hpp"
#include "live_renderer/diagnostics/crash_handler.hpp"
#include "live_renderer/iplaylaserforce/iplaylaserforce_fetcher.hpp"
#include "live_renderer/lfstats/lfstats_fetcher.hpp"
#include "live_renderer/version.hpp"
#include "live_renderer/windows/window_manager.hpp"

namespace {
std::atomic<bool> g_shutdown_requested{false};

void SignalHandler(int) {
    g_shutdown_requested.store(true);
}

std::string ResolveFromCallerDir(
    const std::string& caller_dir,
    const std::string& path) {
    if (path.empty() || caller_dir.empty()) {
        return path;
    }
    std::filesystem::path p(path);
    if (p.is_absolute()) {
        return path;
    }
    return (std::filesystem::path(caller_dir) / p).lexically_normal().string();
}

std::vector<std::string> BuildFeedSearchDirs(
    const std::string& config_path,
    const std::string& caller_dir) {
    std::vector<std::string> dirs;
    std::filesystem::path cfg(config_path);
    if (cfg.has_parent_path()) {
        std::string cfg_dir = cfg.parent_path().lexically_normal().string();
        if (!cfg_dir.empty()) {
            dirs.push_back(cfg_dir);
        }
    }
    if (!caller_dir.empty()) {
        if (std::find(dirs.begin(), dirs.end(), caller_dir) == dirs.end()) {
            dirs.push_back(caller_dir);
        }
    }
    return dirs;
}
}  // namespace

int main(int argc, char* argv[]) {
    live_renderer::CrashHandler::Install("crash.log");
    std::signal(SIGINT, SignalHandler);
    std::signal(SIGTERM, SignalHandler);

    std::string config_path = "live_renderer_config.yaml";
    std::string caller_dir;
    int max_frames = -1;
    bool lfstats_test_mode = false;
    std::string lfstats_test_data_dir;
    std::string lfstats_api_key;
    bool has_cli_api_key = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if ((arg == "--caller-dir" || arg == "--caller_dir") && i + 1 < argc) {
            caller_dir = argv[++i];
        } else if (arg.rfind("--caller-dir=", 0) == 0) {
            caller_dir = arg.substr(13);
        } else if (arg.rfind("--caller_dir=", 0) == 0) {
            caller_dir = arg.substr(13);
        } else if (arg == "--config" && i + 1 < argc) {
            config_path = argv[++i];
        } else if (arg.rfind("--config=", 0) == 0) {
            config_path = arg.substr(9);
        } else if (arg == "--max-frames" && i + 1 < argc) {
            max_frames = std::stoi(argv[++i]);
        } else if (
            arg == "--lfstats-test-mode" || arg == "--lfstats-test_mode" ||
            arg == "--lfstats-test") {
            lfstats_test_mode = true;
        } else if (
            (arg == "--lfstats-test-data-dir" ||
             arg == "--lfstats-test_data_dir" ||
             arg == "--test-data-dir" ||
             arg == "--test_data_dir") &&
            i + 1 < argc) {
            lfstats_test_data_dir = argv[++i];
        } else if (
            (arg == "--lfstats-api-key" ||
             arg == "--lfstats_api_key" ||
             arg == "--api-key" ||
             arg == "--api_key") &&
            i + 1 < argc) {
            lfstats_api_key = argv[++i];
            has_cli_api_key = true;
        }
    }

    live_renderer::EnvLoader::Load();
    if (!caller_dir.empty()) {
        live_renderer::EnvLoader::Load(
            ResolveFromCallerDir(caller_dir, ".env"));
    }
    if (!has_cli_api_key) {
        lfstats_api_key = live_renderer::EnvLoader::Get("LFSTATS_API_KEY");
    }

    config_path = ResolveFromCallerDir(caller_dir, config_path);
    lfstats_test_data_dir = ResolveFromCallerDir(caller_dir, lfstats_test_data_dir);

    std::cout << "[live_renderer] LF Live Renderer v"
              << live_renderer::MainControlWindow::GetApplicationVersion()
              << " (built " << __DATE__ << " " << __TIME__ << ")\n";

    live_renderer::GlobalConfig global_cfg;
    std::string config_err;
    if (!live_renderer::ConfigSerializer::LoadGlobalConfig(
            config_path, global_cfg, &config_err)) {
        std::cerr << "[live_renderer] Fatal error: Could not load global "
                  << "configuration '" << config_path << "': " << config_err
                  << "\n";
        return 1;
    }

    // Allow CLI override of preferences file and default profile picture URL
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--preferences" && i + 1 < argc) {
            global_cfg.preferences_file = argv[++i];
        } else if (arg.rfind("--preferences=", 0) == 0) {
            global_cfg.preferences_file = arg.substr(14);
        } else if (
            (arg == "--default-profile-picture-url" ||
             arg == "--default_profile_picture_url") &&
            i + 1 < argc) {
            global_cfg.default_profile_picture_url = argv[++i];
        }
    }

    live_renderer::ConfigSerializer::ResolveGlobalConfigPaths(
        global_cfg, config_path, caller_dir);

    std::string env_pic =
        live_renderer::EnvLoader::Get("DEFAULT_PROFILE_PICTURE_URL");
    if (!env_pic.empty()) {
        global_cfg.default_profile_picture_url = env_pic;
    }

    live_renderer::PreferencesManager pref_manager(global_cfg.preferences_file);
    if (!pref_manager.Load()) {
        std::cout << "[live_renderer] Starting fresh preferences at "
                  << global_cfg.preferences_file << "\n";
    }

    live_renderer::UIConfig ui_cfg;
    std::string ui_err;
    if (!live_renderer::ConfigSerializer::LoadUIConfig(
            global_cfg.ui_config_file, ui_cfg, &ui_err)) {
        std::cerr << "[live_renderer] Fatal error: Could not load UI "
                  << "configuration '" << global_cfg.ui_config_file
                  << "': " << ui_err << "\n";
        return 1;
    }

    live_renderer::LiveStateStore state_store;
    state_store.SetDefaultProfilePictureUrl(global_cfg.default_profile_picture_url);
    live_renderer::ProtocolParser parser(state_store);
    live_renderer::StreamEventDelayer event_delayer(parser);
    event_delayer.SetEnabled(global_cfg.stream_realtime_delay);
    event_delayer.SetLatencyMs(global_cfg.stream_latency_ms);
    live_renderer::TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);
    client.SetEventDelayer(&event_delayer);
    std::string resolved_test_dir =
        live_renderer::LFStatsFetcher::ResolveDefaultTestDataDir(
            lfstats_test_data_dir);
    if (lfstats_test_mode) {
        std::cout << "[live_renderer] Running in LFstats test mode with test data directory: "
                  << resolved_test_dir << "\n";
    }
    auto stats_fetcher = std::make_shared<live_renderer::LFStatsFetcher>(
        lfstats_test_mode, resolved_test_dir);
    if (!lfstats_api_key.empty()) {
        stats_fetcher->SetApiKey(lfstats_api_key);
    }
    live_renderer::IPlayLaserforceFetcherOptions iplay_opts;
    iplay_opts.test_mode = lfstats_test_mode;
    auto iplay_fetcher =
        std::make_shared<live_renderer::IPlayLaserforceFetcher>(iplay_opts);
    live_renderer::MainControlWindow control_window(
        config_path, global_cfg, ui_cfg, state_store, client,
        stats_fetcher, iplay_fetcher);
    control_window.SetCallerDirectory(caller_dir);
    live_renderer::UIEditorWindow editor_window(ui_cfg, global_cfg.ui_config_file);
    editor_window.SetAvailableFeeds(global_cfg.feeds);
    live_renderer::AudioMixer audio_mixer;
    std::unique_ptr<live_renderer::IAudioOutput> audio_output =
        std::make_unique<live_renderer::SdlAudioOutput>();

    const auto initial_feed_dirs = BuildFeedSearchDirs(config_path, caller_dir);
    live_renderer::FeedStreamManager feed_stream_manager;
    feed_stream_manager.SetSearchDirectories(initial_feed_dirs);
    feed_stream_manager.SetAudioMixer(&audio_mixer);
    feed_stream_manager.SetStreamControl(&control_window);
    feed_stream_manager.SetFeeds(global_cfg.feeds);
    feed_stream_manager.SetStreamDelay(
        global_cfg.stream_realtime_delay, global_cfg.stream_latency_ms);
    live_renderer::FeedManagerWindow feed_manager_window(
        global_cfg.feeds, nullptr, &ui_cfg);
    const std::string initial_config_dir =
        std::filesystem::path(config_path).parent_path().string();
    feed_manager_window.SetSearchDirectories(initial_feed_dirs);
    feed_manager_window.SetColorProfiles(
        global_cfg.color_profiles, initial_config_dir);
    feed_manager_window.SetSoundMixes(&global_cfg.sound_mixes);
    feed_manager_window.SetAudioMixer(&audio_mixer);
    feed_manager_window.SetFeedStreamManager(&feed_stream_manager);
    control_window.SetAudioMixer(&audio_mixer);

    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_AUDIO) != 0) {
        std::cerr << "[live_renderer] SDL_Init Error: " << SDL_GetError() << "\n";
        return 1;
    }

    auto audio_pull_cb = [&audio_mixer](
                             float* out_interleaved,
                             size_t frame_count,
                             const live_renderer::AudioFormat&) {
        audio_mixer.MixFrames(out_interleaved, frame_count);
    };
    const std::string& saved_audio_device =
        pref_manager.GetPreferences().audio_output_device;
    if (!saved_audio_device.empty()) {
        audio_output->SetDevice(saved_audio_device);
    }
    if (!audio_output->Open(audio_mixer.GetFormat(), audio_pull_cb)) {
        if (!saved_audio_device.empty()) {
            std::cerr << "[live_renderer] Saved audio device '"
                      << saved_audio_device << "' unavailable ("
                      << audio_output->GetLastError()
                      << "); falling back to System Default.\n";
            audio_output->SetDevice("");
            if (!audio_output->Open(audio_mixer.GetFormat(), audio_pull_cb)) {
                std::cerr << "[live_renderer] Warning: Audio output disabled: "
                          << audio_output->GetLastError() << "\n";
            }
        } else {
            std::cerr << "[live_renderer] Warning: Audio output disabled: "
                      << audio_output->GetLastError() << "\n";
        }
    }
    control_window.SetAudioOutput(audio_output.get());
    control_window.SetOnAudioDeviceChangedCallback(
        [&](const std::string& device_name) {
            pref_manager.GetPreferences().audio_output_device = device_name;
            pref_manager.Save();
        });

    // OpenGL 3.3 Core context attributes
    const char* glsl_version = "#version 330";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(
        SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);

    SDL_WindowFlags window_flags = static_cast<SDL_WindowFlags>(
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    SDL_Window* main_window = SDL_CreateWindow(
        "LF Live Renderer - Control",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        420,
        400,
        window_flags);
    if (!main_window) {
        std::cerr << "[live_renderer] SDL_CreateWindow Error: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }

    pref_manager.ApplyToMainWindow(main_window);

    SDL_GLContext gl_context = SDL_GL_CreateContext(main_window);
    if (!gl_context) {
        std::cerr << "[live_renderer] SDL_GL_CreateContext Error: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(main_window);
        SDL_Quit();
        return 1;
    }

    SDL_GL_MakeCurrent(main_window, gl_context);
    SDL_GL_SetSwapInterval(global_cfg.vsync_enabled ? 1 : 0);

    // Initialize Dear ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;  // Manage layout via YAML configuration

    ImGui::StyleColorsDark();
    ImGui_ImplSDL2_InitForOpenGL(main_window, gl_context);
    ImGui_ImplOpenGL3_Init(glsl_version);

    // Initialize all visualization windows from UI config on startup
    live_renderer::WindowManager window_manager(
        ui_cfg, gl_context, &pref_manager);
    window_manager.SetVsyncEnabled(global_cfg.vsync_enabled);
    window_manager.SetCallerDirectory(caller_dir);
    window_manager.SetMainWindow(main_window);
    window_manager.SetFeedStreamManager(&feed_stream_manager);
    window_manager.SetFeeds(global_cfg.feeds);
    window_manager.SetColorProfiles(
        global_cfg.color_profiles, initial_config_dir);
    live_renderer::AutomationEngine automation_engine;
    live_renderer::ReplayStore replay_store("replay_buffer");
    replay_store.SetBufferDurationSeconds(global_cfg.replay_buffer_seconds);
    replay_store.SetEnabled(global_cfg.replay_enabled);

    control_window.SetCallbacks({
        .on_reconnect = [&]() {
            automation_engine.Reset();
        },
        .on_enter_ui_editor = [&]() {
            editor_window.ResetUndoHistory();
            SDL_SetWindowTitle(main_window, "LF Live Renderer - UI Editor");
        },
        .on_open_feeds = [&]() {
            feed_manager_window.Open();
        },
        .on_open_configuration = [&](const std::string& opened_config_path) {
            config_path = opened_config_path;
            const auto updated_dirs =
                BuildFeedSearchDirs(config_path, caller_dir);
            const std::string opened_dir =
                std::filesystem::path(config_path).parent_path().string();
            feed_stream_manager.SetSearchDirectories(updated_dirs);
            feed_manager_window.SetSearchDirectories(updated_dirs);
            feed_manager_window.SetColorProfiles(
                global_cfg.color_profiles, opened_dir);
            editor_window.SetUIConfigFile(global_cfg.ui_config_file);
            editor_window.ResetUndoHistory();
            editor_window.SetAvailableFeeds(global_cfg.feeds);
            feed_stream_manager.SetFeeds(global_cfg.feeds);
            feed_stream_manager.SetStreamDelay(
                global_cfg.stream_realtime_delay, global_cfg.stream_latency_ms);
            window_manager.SetFeeds(global_cfg.feeds);
            window_manager.SetColorProfiles(
                global_cfg.color_profiles, opened_dir);
            window_manager.SyncWithConfig(ui_cfg);
            feed_manager_window.SyncFeedsFromConfig();
            automation_engine.Reset();
            replay_store.Clear();
            replay_store.SetBufferDurationSeconds(
                global_cfg.replay_buffer_seconds);
            replay_store.SetEnabled(global_cfg.replay_enabled);
        },
        .on_save_settings = [&](const live_renderer::GlobalConfig&) {
            editor_window.SetUIConfigFile(global_cfg.ui_config_file);
            pref_manager.SetPath(global_cfg.preferences_file);
            control_window.SetPreferredCompetitionSlug(
                pref_manager.GetPreferences().selected_competition_slug);
            const std::string& opened_sound_mix =
                pref_manager.GetPreferences().selected_sound_mix_name;
            if (!opened_sound_mix.empty()) {
                control_window.SelectSoundMixByName(opened_sound_mix);
            }
            window_manager.SyncWithConfig(ui_cfg);
            SDL_GL_MakeCurrent(main_window, gl_context);
            SDL_GL_SetSwapInterval(global_cfg.vsync_enabled ? 1 : 0);
            window_manager.SetVsyncEnabled(global_cfg.vsync_enabled);
        },
        .on_stream_settings_changed = [&](bool enabled, int64_t latency_ms) {
            event_delayer.SetEnabled(enabled);
            event_delayer.SetLatencyMs(latency_ms);
            feed_stream_manager.SetStreamDelay(enabled, latency_ms);
        },
        .on_replay_settings_changed = [&](bool enabled, int buffer_seconds) {
            replay_store.SetBufferDurationSeconds(buffer_seconds);
            replay_store.SetEnabled(enabled);
        },
        .on_render_settings_changed = [&](bool vsync_enabled, int target_fps) {
            (void)target_fps;
            SDL_GL_MakeCurrent(main_window, gl_context);
            SDL_GL_SetSwapInterval(vsync_enabled ? 1 : 0);
            window_manager.SetVsyncEnabled(vsync_enabled);
        },
        .on_window_scene_selected = [&](size_t window_index, int scene_id) {
            window_manager.SwitchWindowScene(window_index, scene_id);
        },
        .on_ui_config_changed = [&](const live_renderer::UIConfig& updated_ui) {
            window_manager.SyncWithConfig(updated_ui);
            live_renderer::ConfigSerializer::SaveUIConfig(
                global_cfg.ui_config_file, updated_ui);
        },
        .on_automations_changed = [&](const std::vector<live_renderer::AutomationConfig>&) {
            live_renderer::ConfigSerializer::SaveUIConfig(
                global_cfg.ui_config_file, ui_cfg);
        },
        .on_sound_mix_selected = [&](const live_renderer::SoundMixConfig& mix) {
            pref_manager.GetPreferences().selected_sound_mix_name = mix.name;
            pref_manager.Save();
        },
        .on_color_profiles_changed = [&]() {
            const std::string cfg_dir =
                std::filesystem::path(config_path).parent_path().string();
            feed_manager_window.SetColorProfiles(
                global_cfg.color_profiles, cfg_dir);
            window_manager.SetColorProfiles(
                global_cfg.color_profiles, cfg_dir);
        },
        .on_competition_selected = [&](const live_renderer::CompetitionInfo& comp) {
            pref_manager.GetPreferences().selected_competition_slug =
                comp.GetSlug();
            pref_manager.Save();
            if (!comp.GetSlug().empty()) {
                std::cout << "[live_renderer] Selected competition: "
                          << comp.GetName() << " (" << comp.GetSlug() << ")\n";
            } else {
                std::cout << "[live_renderer] Selected competition: Social\n";
            }
        }
    });
    control_window.SetPreferredCompetitionSlug(
        pref_manager.GetPreferences().selected_competition_slug);
    const std::string& saved_sound_mix =
        pref_manager.GetPreferences().selected_sound_mix_name;
    if (!saved_sound_mix.empty()) {
        control_window.SelectSoundMixByName(saved_sound_mix);
    }

    feed_manager_window.SetCallbacks({
        .on_feeds_changed = [&](const std::vector<live_renderer::FeedConfig>&) {
            editor_window.SetAvailableFeeds(global_cfg.feeds);
            feed_stream_manager.SetFeeds(global_cfg.feeds);
            feed_stream_manager.SetStreamDelay(
                global_cfg.stream_realtime_delay, global_cfg.stream_latency_ms);
            window_manager.SetFeeds(global_cfg.feeds);
            live_renderer::ConfigSerializer::SaveGlobalConfig(config_path, global_cfg);
        },
        .on_ui_config_changed = [&](const live_renderer::UIConfig& updated_ui) {
            window_manager.SyncWithConfig(updated_ui);
            live_renderer::ConfigSerializer::SaveUIConfig(
                global_cfg.ui_config_file, updated_ui);
        },
        .on_sound_mixes_changed = [&](const std::vector<live_renderer::SoundMixConfig>&) {
            live_renderer::ConfigSerializer::SaveGlobalConfig(
                config_path, global_cfg);
        }
    });

    editor_window.SetCallbacks({
        .on_save_and_back = [&]() {
            control_window.SetUIEditorMode(false);
            SDL_SetWindowTitle(main_window, "LF Live Renderer - Control");
            window_manager.SyncWithConfig(ui_cfg);
        },
        .on_active_window_changed = [](int) {},
        .on_active_template_changed = [](int) {}
    });

    std::cout << "[live_renderer] Connecting to lflive at " << global_cfg.host << ":"
              << global_cfg.port << "...\n";
    client.Start();

    int frame_count = 0;
    int64_t last_loop_ms =
        live_renderer::AutomationEngine::CurrentSteadyMillis();
    auto next_frame_time = std::chrono::steady_clock::now();
    while (!g_shutdown_requested.load() && !control_window.IsQuitConfirmed()) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (feed_manager_window.HandleEvent(event)) {
                continue;
            }
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (control_window.IsInUIEditorMode()) {
                const bool want_text_input =
                    (event.type == SDL_KEYDOWN &&
                     event.key.windowID == SDL_GetWindowID(main_window) &&
                     ImGui::GetIO().WantTextInput);
                if (editor_window.HandleSdlEvent(event, want_text_input)) {
                    continue;
                }
            }
            window_manager.HandleEvent(
                event,
                control_window.IsInUIEditorMode(),
                control_window.IsInUIEditorMode() ? &editor_window : nullptr);
            if (event.type == SDL_QUIT) {
                if (control_window.IsInUIEditorMode()) {
                    editor_window.SaveAndExit();
                } else {
                    control_window.ClickQuit();
                }
            } else if (
                event.type == SDL_WINDOWEVENT &&
                event.window.event == SDL_WINDOWEVENT_CLOSE &&
                event.window.windowID == SDL_GetWindowID(main_window)) {
                if (control_window.IsInUIEditorMode()) {
                    editor_window.SaveAndExit();
                } else {
                    control_window.ClickQuit();
                }
            } else if (
                event.type == SDL_WINDOWEVENT &&
                event.window.windowID == SDL_GetWindowID(main_window)) {
                if (event.window.event == SDL_WINDOWEVENT_MOVED ||
                    event.window.event == SDL_WINDOWEVENT_RESIZED ||
                    event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    pref_manager.CaptureMainWindow(main_window);
                }
            }
        }

        feed_stream_manager.MaintainConnections();
        event_delayer.ProcessDueEvents();

        const int64_t loop_now_ms =
            live_renderer::AutomationEngine::CurrentSteadyMillis();
        const int64_t dt_ms = std::max<int64_t>(0, loop_now_ms - last_loop_ms);
        last_loop_ms = loop_now_ms;
        if (!audio_output || !audio_output->IsOpen()) {
            audio_mixer.AdvanceFades(static_cast<float>(dt_ms) / 1000.0f);
        }

        live_renderer::GameStateSnapshot current_state = state_store.GetSnapshot();
        replay_store.RecordIfChanged(current_state, loop_now_ms);
        if (!control_window.IsInUIEditorMode() && replay_store.IsReplaying()) {
            replay_store.GetCurrentReplayState(loop_now_ms, current_state);
        }
        if (!control_window.IsInUIEditorMode()) {
            automation_engine.Update(
                current_state,
                ui_cfg.automations,
                live_renderer::AutomationEngine::CurrentSteadyMillis(),
                [&](const live_renderer::AutomationConfig& rule) {
                    if (rule.action !=
                        live_renderer::AutomationActionType::SetScene) {
                        return;
                    }
                    if (ui_cfg.FindScene(rule.scene_id) == nullptr) {
                        return;
                    }
                    for (size_t i = 0; i < ui_cfg.windows.size(); ++i) {
                        if (ui_cfg.windows[i].id == rule.window_id) {
                            ui_cfg.windows[i].scene_id = rule.scene_id;
                            window_manager.SwitchWindowScene(i, rule.scene_id);
                            break;
                        }
                    }
                });
        }
        // Render all visualization windows with current game state (or mock state in editor)
        if (control_window.IsInUIEditorMode() && !current_state.in_session) {
            current_state = live_renderer::MockGameState::CreateMockSM5State();
        }

        if (window_manager.GetWindowCount() != ui_cfg.windows.size()) {
            window_manager.SyncWithConfig(ui_cfg);
        }

        window_manager.RenderAllWindows(
            current_state,
            control_window.IsInUIEditorMode(),
            editor_window.GetActiveWindowIndex(),
            editor_window.GetSelectedTemplateId(),
            editor_window.GetSelectedElementIndex(),
            editor_window.GetActiveSceneId(),
            editor_window.GetSelectedElementIndices());

        // Make control window context current before ImGui rendering
        SDL_GL_MakeCurrent(main_window, gl_context);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        if (control_window.IsInUIEditorMode()) {
            editor_window.RenderImGui();
        } else {
            control_window.RenderImGui();
        }

        ImGui::Render();
        int display_w = 0;
        int display_h = 0;
        SDL_GL_GetDrawableSize(main_window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0.10f, 0.11f, 0.13f, 1.00f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(main_window);

        feed_manager_window.Render();

        if (!global_cfg.vsync_enabled) {
            const int fps = std::clamp(
                global_cfg.target_fps,
                live_renderer::GlobalConfig::kMinTargetFps,
                live_renderer::GlobalConfig::kMaxTargetFps);
            const auto frame_duration =
                std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                    std::chrono::duration<double>(
                        1.0 / static_cast<double>(fps)));
            next_frame_time += frame_duration;
            const auto now = std::chrono::steady_clock::now();
            if (next_frame_time > now) {
                const auto remaining = next_frame_time - now;
                if (remaining > std::chrono::milliseconds(2)) {
                    std::this_thread::sleep_for(
                        remaining - std::chrono::milliseconds(1));
                }
                while (std::chrono::steady_clock::now() < next_frame_time) {
                    std::this_thread::yield();
                }
            } else if (now - next_frame_time > frame_duration) {
                next_frame_time = now;
            }
        } else {
            next_frame_time = std::chrono::steady_clock::now();
        }

        if (max_frames > 0 && ++frame_count >= max_frames) {
            break;
        }
    }

    std::cout << "[live_renderer] Shutting down...\n";
    if (audio_output) {
        audio_output->Close();
    }
    feed_manager_window.Close();
    feed_stream_manager.CloseAll();
    window_manager.DestroyAllWindows();
    pref_manager.Save();
    client.Stop();

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();

    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(main_window);
    SDL_Quit();
    return 0;
}
