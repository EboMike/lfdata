#ifndef LIVE_RENDERER_RENDER_SPOUT_OUTPUT_HPP_
#define LIVE_RENDERER_RENDER_SPOUT_OUTPUT_HPP_

#include <memory>
#include <string>
#include "live_renderer/config/ui_config.hpp"

namespace live_renderer {

/**
 * @brief Manages Spout sender lifecycle and frame publishing for a render window.
 *
 * Wraps Spout2's SpoutSender on Windows to expose an OpenGL window's
 * framebuffer as a named Spout source. On non-Windows platforms, all
 * operations are safe no-ops.
 */
class SpoutOutput {
public:
    SpoutOutput();
    ~SpoutOutput();

    SpoutOutput(const SpoutOutput&) = delete;
    SpoutOutput& operator=(const SpoutOutput&) = delete;
    SpoutOutput(SpoutOutput&&) noexcept;
    SpoutOutput& operator=(SpoutOutput&&) noexcept;

    /**
     * @brief Resolves the Spout sender name for a window configuration.
     *
     * Uses config.spout_name if non-empty, otherwise falls back to
     * config.title, and finally to "LF Live Renderer - Window <id>".
     */
    static std::string ResolveSenderName(const WindowConfig& config);

    /**
     * @brief Publishes the current OpenGL default framebuffer (FBO 0) to Spout.
     *
     * Must be called with the window's OpenGL context current, before
     * swapping buffers. Releases the sender if enabled is false.
     *
     * @param enabled Whether Spout output is enabled for this window.
     * @param sender_name Spout sender name to expose.
     * @param width Drawable framebuffer width in pixels.
     * @param height Drawable framebuffer height in pixels.
     * @return True if a frame was sent to Spout, false otherwise.
     */
    bool SendFrame(
        bool enabled,
        const std::string& sender_name,
        int width,
        int height);

    /**
     * @brief Releases any active Spout sender resources.
     *
     * Should be called while the owning OpenGL context is current.
     */
    void Release();

    bool IsActive() const { return active_; }
    const std::string& GetActiveName() const { return active_name_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool active_ = false;
    std::string active_name_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_RENDER_SPOUT_OUTPUT_HPP_
