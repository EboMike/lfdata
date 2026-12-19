#include <gtest/gtest.h>

#include <vector>

#include "live_renderer/audio/audio_format.hpp"
#include "live_renderer/audio/audio_mixer.hpp"
#include "live_renderer/audio/audio_output.hpp"
#include "live_renderer/audio/sdl_audio_output.hpp"

namespace {

using namespace live_renderer;

TEST(AudioFormatTest, DefaultsAndValidation) {
    AudioFormat fmt;
    EXPECT_EQ(fmt.sample_rate, 48000);
    EXPECT_EQ(fmt.channels, 2);
    EXPECT_TRUE(fmt.IsValid());

    AudioFormat invalid_rate{0, 2};
    EXPECT_FALSE(invalid_rate.IsValid());

    AudioFormat invalid_channels{48000, 0};
    EXPECT_FALSE(invalid_channels.IsValid());
}

TEST(AudioMixerTest, StreamLifecycleAndVolumeControls) {
    AudioMixer mixer;
    EXPECT_EQ(mixer.GetStreamCount(), 0u);
    EXPECT_FALSE(mixer.HasStream("Cam 1"));
    EXPECT_FLOAT_EQ(mixer.GetStreamVolume("Cam 1"), 1.0f);
    EXPECT_FALSE(mixer.IsStreamMuted("Cam 1"));

    mixer.SetStreamVolume("Cam 1", 0.6f);
    EXPECT_TRUE(mixer.HasStream("Cam 1"));
    EXPECT_EQ(mixer.GetStreamCount(), 1u);
    EXPECT_FLOAT_EQ(mixer.GetStreamVolume("Cam 1"), 0.6f);

    mixer.SetStreamVolume("Cam 1", -0.5f);
    EXPECT_FLOAT_EQ(mixer.GetStreamVolume("Cam 1"), 0.0f);

    mixer.SetStreamMuted("Cam 1", true);
    EXPECT_TRUE(mixer.IsStreamMuted("Cam 1"));

    mixer.SetMasterVolume(0.8f);
    EXPECT_FLOAT_EQ(mixer.GetMasterVolume(), 0.8f);
    mixer.SetMasterVolume(-1.0f);
    EXPECT_FLOAT_EQ(mixer.GetMasterVolume(), 0.0f);

    mixer.SetMasterMuted(true);
    EXPECT_TRUE(mixer.IsMasterMuted());

    mixer.RemoveStream("Cam 1");
    EXPECT_FALSE(mixer.HasStream("Cam 1"));
    EXPECT_EQ(mixer.GetStreamCount(), 0u);
}

TEST(AudioMixerTest, MixesMultipleStreamsWithVolumesAndClamping) {
    AudioMixer mixer(AudioFormat{48000, 2});
    mixer.SetStreamVolume("Cam 1", 0.5f);
    mixer.SetStreamVolume("Cam 2", 0.25f);
    mixer.SetMasterVolume(0.8f);

    // 2 stereo frames = 4 floats per stream.
    mixer.PushInterleavedSamples("Cam 1", {0.8f, -0.4f, 1.0f, -1.0f});
    mixer.PushInterleavedSamples("Cam 2", {0.4f, 0.8f, 1.0f, -1.0f});

    EXPECT_EQ(mixer.GetBufferedFrameCount("Cam 1"), 2u);
    EXPECT_EQ(mixer.GetBufferedFrameCount("Cam 2"), 2u);

    const std::vector<float> mixed = mixer.MixFrames(2);
    ASSERT_EQ(mixed.size(), 4u);

    // Frame 0 L: (0.8 * 0.5 + 0.4 * 0.25) * 0.8 = (0.4 + 0.1) * 0.8 = 0.4
    EXPECT_NEAR(mixed[0], 0.4f, 1e-5f);
    // Frame 0 R: (-0.4 * 0.5 + 0.8 * 0.25) * 0.8 = (-0.2 + 0.2) * 0.8 = 0.0
    EXPECT_NEAR(mixed[1], 0.0f, 1e-5f);
    // Frame 1 L: (1.0 * 0.5 + 1.0 * 0.25) * 0.8 = 0.6
    EXPECT_NEAR(mixed[2], 0.6f, 1e-5f);
    // Frame 1 R: (-1.0 * 0.5 + -1.0 * 0.25) * 0.8 = -0.6
    EXPECT_NEAR(mixed[3], -0.6f, 1e-5f);

    EXPECT_EQ(mixer.GetBufferedFrameCount("Cam 1"), 0u);
    EXPECT_EQ(mixer.GetBufferedFrameCount("Cam 2"), 0u);

    // Verify clamping to [-1.0, 1.0] when summed gain exceeds unity.
    mixer.SetMasterVolume(1.0f);
    mixer.SetStreamVolume("Cam 1", 1.0f);
    mixer.SetStreamVolume("Cam 2", 1.0f);
    mixer.PushInterleavedSamples("Cam 1", {0.9f, -0.9f});
    mixer.PushInterleavedSamples("Cam 2", {0.9f, -0.9f});
    const std::vector<float> clipped = mixer.MixFrames(1);
    ASSERT_EQ(clipped.size(), 2u);
    EXPECT_FLOAT_EQ(clipped[0], 1.0f);
    EXPECT_FLOAT_EQ(clipped[1], -1.0f);
}

TEST(AudioMixerTest, MutedStreamStillDrainsOldSamples) {
    AudioMixer mixer(AudioFormat{48000, 2});
    mixer.SetStreamMuted("Cam 1", true);
    mixer.PushInterleavedSamples("Cam 1", {0.5f, 0.5f, 0.5f, 0.5f});

    const std::vector<float> silent = mixer.MixFrames(2);
    ASSERT_EQ(silent.size(), 4u);
    for (float s : silent) {
        EXPECT_FLOAT_EQ(s, 0.0f);
    }
    EXPECT_EQ(mixer.GetBufferedFrameCount("Cam 1"), 0u);
}

TEST(AudioMixerTest, CapsBufferedSamplesAtMaxDuration) {
    AudioMixer mixer(AudioFormat{100, 2});
    // Max buffered frames = 100 * 2s = 200 frames = 400 samples.
    std::vector<float> burst(600, 0.25f);
    mixer.PushInterleavedSamples("Cam 1", burst);
    EXPECT_EQ(mixer.GetBufferedFrameCount("Cam 1"), 200u);
}

TEST(AudioMixerTest, FadesStreamVolumeLinearlyOverOneSecond) {
    AudioMixer mixer(AudioFormat{100, 1});
    mixer.SetStreamVolume("Cam 1", 1.0f);
    mixer.EnsureStream("Cam 2");
    mixer.SetStreamVolume("Cam 2", 0.0f);

    // Push 100 unity samples (1.0 second at 100 Hz) for Cam 1.
    std::vector<float> ones(100, 1.0f);
    mixer.PushInterleavedSamples("Cam 1", ones);

    mixer.FadeStreamVolume("Cam 1", 0.0f, 1.0f);
    mixer.FadeStreamVolume("Cam 2", 0.8f, 1.0f);

    // Halfway through (50 frames = 0.5s), Cam 1 is ~0.5 and Cam 2 is ~0.4.
    const std::vector<float> first_half = mixer.MixFrames(50);
    ASSERT_EQ(first_half.size(), 50u);
    EXPECT_NEAR(first_half.front(), 0.99f, 1e-4f);
    EXPECT_NEAR(first_half.back(), 0.50f, 1e-4f);
    EXPECT_NEAR(mixer.GetStreamVolume("Cam 1"), 0.50f, 1e-4f);
    EXPECT_NEAR(mixer.GetStreamVolume("Cam 2"), 0.40f, 1e-4f);

    // Remaining 50 frames complete the 1.0-second linear fade.
    const std::vector<float> second_half = mixer.MixFrames(50);
    ASSERT_EQ(second_half.size(), 50u);
    EXPECT_NEAR(second_half.back(), 0.0f, 1e-4f);
    EXPECT_FLOAT_EQ(mixer.GetStreamVolume("Cam 1"), 0.0f);
    EXPECT_FLOAT_EQ(mixer.GetStreamVolume("Cam 2"), 0.8f);

    // AdvanceFades works even without buffered/pulled frames, and SetStreamVolume cancels fade.
    mixer.FadeStreamVolume("Cam 1", 1.0f, 1.0f);
    mixer.AdvanceFades(0.25f);
    EXPECT_NEAR(mixer.GetStreamVolume("Cam 1"), 0.25f, 1e-3f);
    mixer.SetStreamVolume("Cam 1", 0.6f);
    mixer.AdvanceFades(0.5f);
    EXPECT_FLOAT_EQ(mixer.GetStreamVolume("Cam 1"), 0.6f);
}

TEST(AudioOutputTest, NullAudioOutputLifecycleAndMixerPull) {
    NullAudioOutput output;
    EXPECT_FALSE(output.IsOpen());

    EXPECT_FALSE(output.Open(AudioFormat{0, 2}, [](float*, size_t, const AudioFormat&) {}));
    EXPECT_FALSE(output.GetLastError().empty());

    EXPECT_FALSE(output.Open(AudioFormat{}, nullptr));
    EXPECT_FALSE(output.GetLastError().empty());

    AudioMixer mixer;
    mixer.SetStreamVolume("Cam 1", 0.5f);
    mixer.PushInterleavedSamples("Cam 1", {0.6f, -0.8f});

    ASSERT_TRUE(output.Open(
        mixer.GetFormat(),
        [&mixer](float* out, size_t frames, const AudioFormat&) {
            mixer.MixFrames(out, frames);
        }));
    EXPECT_TRUE(output.IsOpen());
    EXPECT_TRUE(output.GetLastError().empty());
    EXPECT_EQ(output.GetFormat(), mixer.GetFormat());

    const std::vector<float> pulled = output.PullFramesForTest(1);
    ASSERT_EQ(pulled.size(), 2u);
    EXPECT_NEAR(pulled[0], 0.3f, 1e-5f);
    EXPECT_NEAR(pulled[1], -0.4f, 1e-5f);

    output.Close();
    EXPECT_FALSE(output.IsOpen());
    EXPECT_TRUE(output.PullFramesForTest(1).empty());
}

TEST(AudioOutputTest, SdlAudioOutputValidatesInputsAndEnumeratesDevices) {
    SdlAudioOutput output;
    EXPECT_FALSE(output.IsOpen());
    EXPECT_TRUE(output.GetDeviceName().empty());

    EXPECT_FALSE(output.Open(
        AudioFormat{0, 2}, [](float*, size_t, const AudioFormat&) {}));
    EXPECT_FALSE(output.GetLastError().empty());

    EXPECT_FALSE(output.Open(AudioFormat{}, nullptr));
    EXPECT_FALSE(output.GetLastError().empty());

    // Enumerating devices should succeed without crashing even if empty in CI.
    const auto devices = output.GetAvailableDevices();
    for (const auto& d : devices) {
        EXPECT_FALSE(d.empty());
    }

    EXPECT_TRUE(output.SetDevice("Test Device"));
    EXPECT_EQ(output.GetDeviceName(), "Test Device");
    EXPECT_TRUE(output.SetDevice(""));
    EXPECT_TRUE(output.GetDeviceName().empty());
}

}  // namespace
