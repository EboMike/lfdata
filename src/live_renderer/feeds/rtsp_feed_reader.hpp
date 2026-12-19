/**
 * @file rtsp_feed_reader.hpp
 * @brief Interface and implementation for live RTSP video feed decoding.
 *
 * Provides URL validation and non-blocking background decoding of RTSP streams
 * into 32-bit RGBA pixel buffers so render threads never block on network I/O.
 *
 * Usage example:
 * @code
 * live_renderer::RtspFeedReader reader;
 * reader.Open("rtsp://192.168.1.100:554/stream1");
 * std::vector<uint8_t> rgba;
 * int w = 0, h = 0;
 * uint64_t seq = 0;
 * if (reader.CopyLatestFrameRgba(rgba, w, h, seq)) {
 *     // Upload rgba to GPU texture
 * }
 * @endcode
 */

#ifndef LIVE_RENDERER_FEEDS_RTSP_FEED_READER_HPP_
#define LIVE_RENDERER_FEEDS_RTSP_FEED_READER_HPP_

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "live_renderer/audio/audio_format.hpp"

namespace live_renderer {

/**
 * @brief Connection lifecycle states for a live feed stream.
 */
enum class FeedConnectionState {
    kDisconnected,
    kConnecting,
    kConnected,
    kError
};

/**
 * @brief Abstract interface for a live video feed reader.
 */
class IFeedReader {
public:
    virtual ~IFeedReader() = default;

    /**
     * @brief Validates the URL and begins connecting asynchronously.
     *
     * @param url Stream URL (e.g. rtsp://...).
     * @return True if the URL is syntactically valid and connection started,
     *         false if the URL is invalid (sets error message).
     */
    virtual bool Open(const std::string& url) = 0;

    /**
     * @brief Closes the stream and stops any background decoding thread.
     */
    virtual void Close() = 0;

    /**
     * @brief Returns true if a stream is currently connecting or connected.
     */
    virtual bool IsOpen() const = 0;

    /**
     * @brief Returns the current connection state.
     */
    virtual FeedConnectionState GetState() const = 0;

    /**
     * @brief Returns the last error message if state is kError, or empty.
     */
    virtual std::string GetErrorMessage() const = 0;

    /**
     * @brief Returns the URL passed to Open().
     */
    virtual std::string GetUrl() const = 0;

    /**
     * @brief Returns the decoded frame width in pixels, or 0 if unknown.
     */
    virtual int GetWidth() const = 0;

    /**
     * @brief Returns the decoded frame height in pixels, or 0 if unknown.
     */
    virtual int GetHeight() const = 0;

    /**
     * @brief Returns the monotonic frame sequence number (0 if no frame yet).
     */
    virtual uint64_t GetFrameSequence() const = 0;

    /**
     * @brief Copies the latest decoded RGBA frame if newer than out_seq.
     *
     * @param out_rgba Destination buffer for RGBA bytes (w * h * 4).
     * @param out_width Receives frame width in pixels.
     * @param out_height Receives frame height in pixels.
     * @param in_out_seq In: last seen sequence; Out: new sequence if copied.
     * @return True if a new frame was copied, false otherwise.
     */
    virtual bool CopyLatestFrameRgba(
        std::vector<uint8_t>& out_rgba,
        int& out_width,
        int& out_height,
        uint64_t& in_out_seq) const = 0;

    /**
     * @brief Returns true if the stream has an active audio track.
     */
    virtual bool HasAudio() const { return false; }

    /**
     * @brief Returns the PCM audio format produced by this reader.
     */
    virtual AudioFormat GetAudioFormat() const { return AudioFormat{}; }

    /**
     * @brief Drains newly decoded interleaved float PCM samples.
     *
     * Clears out_samples and fills it with all buffered samples since the last
     * drain.
     *
     * @param out_samples Destination buffer for interleaved float samples.
     * @return Number of float samples written to out_samples.
     */
    virtual size_t DrainAudioSamples(std::vector<float>& out_samples) {
        out_samples.clear();
        return 0;
    }
};

using FeedReaderFactory = std::function<std::unique_ptr<IFeedReader>()>;

/**
 * @brief Live RTSP stream reader backed by ffprobe/ffmpeg on a worker thread.
 *
 * Probes stream dimensions, launches an ffmpeg subprocess outputting raw RGBA
 * frames over stdout, and buffers the latest frame for non-blocking render
 * thread consumption.
 */
class RtspFeedReader : public IFeedReader {
public:
    explicit RtspFeedReader(bool allow_rtmp = false);
    ~RtspFeedReader() override;

    RtspFeedReader(const RtspFeedReader&) = delete;
    RtspFeedReader& operator=(const RtspFeedReader&) = delete;

    /**
     * @brief Validates whether a string is a syntactically valid RTSP URL.
     *
     * Requires rtsp:// or rtsps:// scheme, a non-empty host, and if a port
     * is specified, a valid integer in [1, 65535].
     *
     * @param url URL string to validate.
     * @param out_error Receives a human-readable error message on failure.
     * @return True if valid, false otherwise.
     */
    static bool ValidateRtspUrl(const std::string& url, std::string& out_error);

    /**
     * @brief Validates whether a string is a syntactically valid stream URL.
     *
     * Accepts rtsp:// and rtsps://, and optionally rtmp:// and rtmps:// when
     * allow_rtmp is true.
     *
     * @param url URL string to validate.
     * @param allow_rtmp Whether rtmp:// and rtmps:// schemes are permitted.
     * @param out_error Receives a human-readable error message on failure.
     * @return True if valid, false otherwise.
     */
    static bool ValidateStreamUrl(
        const std::string& url,
        bool allow_rtmp,
        std::string& out_error);

    /**
     * @brief Expands a relative local video file path against search directories
     *        (or CWD / ../ / ../../), leaving stream URLs unchanged.
     */
    static std::string ResolveFeedSource(
        const std::string& source,
        const std::vector<std::string>& search_dirs = {});

    /**
     * @brief Validates whether a string is a valid RTSP/RTMP URL or existing video file.
     *
     * @param source RTSP/RTMP URL or local video file path.
     * @param out_error Receives a human-readable error message on failure.
     * @param search_dirs Optional base directories for relative file paths.
     * @return True if valid, false otherwise.
     */
    static bool ValidateFeedSource(
        const std::string& source,
        std::string& out_error,
        const std::vector<std::string>& search_dirs = {});

    void SetSearchDirectories(std::vector<std::string> dirs);
    const std::vector<std::string>& GetSearchDirectories() const {
        return search_dirs_;
    }

    /**
     * @brief Parses ffprobe key=value stream output for video size and audio presence.
     *
     * @param output Raw stdout from ffprobe with `-show_entries stream=codec_type,width,height -of default=noprint_wrappers=1`.
     * @param out_width Receives scaled video width in pixels.
     * @param out_height Receives scaled video height in pixels.
     * @param out_has_audio Receives true if an audio stream was detected.
     * @param out_error Receives an error message on failure.
     * @return True if valid video dimensions were parsed, false otherwise.
     */
    static bool ParseProbeOutput(
        const std::string& output,
        int& out_width,
        int& out_height,
        bool& out_has_audio,
        std::string& out_error);

    /**
     * @brief Builds the ffmpeg command line for video (and optional audio) decoding.
     *
     * @param url Stream URL or local file path.
     * @param width Target output video width.
     * @param height Target output video height.
     * @param audio_pipe_name Named pipe path for PCM f32le audio output, or empty to disable audio.
     * @return Command line string for launching ffmpeg.
     */
    static std::string BuildFfmpegCommand(
        const std::string& url,
        int width,
        int height,
        const std::string& audio_pipe_name);

    bool Open(const std::string& url) override;
    void Close() override;
    bool IsOpen() const override;
    FeedConnectionState GetState() const override;
    std::string GetErrorMessage() const override;
    std::string GetUrl() const override;
    int GetWidth() const override;
    int GetHeight() const override;
    uint64_t GetFrameSequence() const override;
    bool CopyLatestFrameRgba(
        std::vector<uint8_t>& out_rgba,
        int& out_width,
        int& out_height,
        uint64_t& in_out_seq) const override;
    bool HasAudio() const override;
    AudioFormat GetAudioFormat() const override;
    size_t DrainAudioSamples(std::vector<float>& out_samples) override;

private:
    static constexpr size_t kMaxBufferedAudioSeconds = 5;

    void WorkerLoop(std::string url);
    void AppendAudioSamples(const float* samples, size_t sample_count);

    bool allow_rtmp_ = false;
    std::vector<std::string> search_dirs_;
    mutable std::mutex mutex_;
    std::string url_;
    FeedConnectionState state_ = FeedConnectionState::kDisconnected;
    std::string error_message_;
    int width_ = 0;
    int height_ = 0;
    uint64_t frame_seq_ = 0;
    std::vector<uint8_t> latest_frame_rgba_;
    bool has_audio_ = false;
    std::deque<float> audio_buffer_;

    std::atomic<bool> stop_requested_{false};
    std::thread worker_thread_;

#if defined(_WIN32)
    std::mutex process_mutex_;
    void* active_process_handle_ = nullptr;
    void* active_read_pipe_ = nullptr;
    void* active_audio_pipe_ = nullptr;
#endif
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_FEEDS_RTSP_FEED_READER_HPP_
