#include "live_renderer/render/spout_output.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <SpoutSender.h>
#endif

namespace live_renderer {

struct SpoutOutput::Impl {
#ifdef _WIN32
    SpoutSender sender;
#endif
};

SpoutOutput::SpoutOutput() : impl_(std::make_unique<Impl>()) {}

SpoutOutput::~SpoutOutput() {
    Release();
}

SpoutOutput::SpoutOutput(SpoutOutput&&) noexcept = default;
SpoutOutput& SpoutOutput::operator=(SpoutOutput&&) noexcept = default;

std::string SpoutOutput::ResolveSenderName(const WindowConfig& config) {
    if (!config.spout_source_name.empty()) {
        return config.spout_source_name;
    }
    if (!config.title.empty()) {
        return config.title;
    }
    return "LF Live Renderer - Window " + std::to_string(config.id);
}

bool SpoutOutput::SendFrame(
    bool enabled,
    const std::string& sender_name,
    int width,
    int height) {
    if (!enabled) {
        if (active_) {
            Release();
        }
        return false;
    }

    if (width <= 0 || height <= 0 || sender_name.empty()) {
        return false;
    }

#ifdef _WIN32
    if (!impl_) {
        impl_ = std::make_unique<Impl>();
    }

    if (active_ && active_name_ != sender_name) {
        Release();
    }

    if (!active_) {
        impl_->sender.SetSenderName(sender_name.c_str());
        active_name_ = sender_name;
        active_ = true;
    }

    return impl_->sender.SendFbo(
        0,
        static_cast<unsigned int>(width),
        static_cast<unsigned int>(height),
        true);
#else
    (void)sender_name;
    return false;
#endif
}

void SpoutOutput::Release() {
#ifdef _WIN32
    if (active_ && impl_) {
        impl_->sender.ReleaseSender();
    }
#endif
    active_ = false;
    active_name_.clear();
}

}  // namespace live_renderer
