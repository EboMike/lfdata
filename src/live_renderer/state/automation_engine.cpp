/**
 * @file automation_engine.cpp
 * @brief Implementation of AutomationEngine trigger detection and scheduling.
 */

#include "live_renderer/state/automation_engine.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace live_renderer {

int64_t AutomationEngine::CurrentSteadyMillis() {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}

void AutomationEngine::Reset() {
    last_in_session_ = false;
    last_game_over_ = false;
    last_session_id_ = 0;
    pending_actions_.clear();
}

void AutomationEngine::CancelPendingForAutomation(int automation_id) {
    pending_actions_.erase(
        std::remove_if(
            pending_actions_.begin(),
            pending_actions_.end(),
            [automation_id](const PendingAutomationAction& pending) {
                return pending.automation_id == automation_id;
            }),
        pending_actions_.end());
}

const AutomationConfig* AutomationEngine::FindAutomationById(
    const std::vector<AutomationConfig>& automations, int automation_id) {
    for (const auto& item : automations) {
        if (item.id == automation_id) {
            return &item;
        }
    }
    return nullptr;
}

std::vector<AutomationConfig> AutomationEngine::Update(
    const GameStateSnapshot& snapshot,
    const std::vector<AutomationConfig>& automations,
    int64_t now_ms,
    const ActionCallback& on_execute) {
    const bool session_changed =
        (snapshot.game_session_id != 0 &&
         snapshot.game_session_id != last_session_id_);
    const bool game_started =
        snapshot.in_session && !snapshot.game_over &&
        (!last_in_session_ || last_game_over_ || session_changed);
    const bool game_ended =
        snapshot.in_session && snapshot.game_over &&
        (!last_game_over_ || session_changed);

    last_in_session_ = snapshot.in_session;
    last_game_over_ = snapshot.game_over;
    last_session_id_ = snapshot.game_session_id;

    if (game_started || game_ended) {
        for (const auto& rule : automations) {
            const bool matches =
                (game_started &&
                 rule.trigger == AutomationTrigger::GameStart) ||
                (game_ended &&
                 rule.trigger == AutomationTrigger::EndOfGame);
            if (!matches) {
                continue;
            }
            const float clamped_delay = std::max(0.0f, rule.delay_seconds);
            const int64_t delay_ms = static_cast<int64_t>(
                std::llround(static_cast<double>(clamped_delay) * 1000.0));
            PendingAutomationAction pending;
            pending.automation_id = rule.id;
            pending.execute_at_ms = now_ms + delay_ms;
            pending.action = rule.action;
            pending.window_id = rule.window_id;
            pending.scene_id = rule.scene_id;
            pending_actions_.push_back(pending);
        }
    }

    std::vector<AutomationConfig> executed;
    std::vector<PendingAutomationAction> remaining;
    remaining.reserve(pending_actions_.size());
    for (const auto& pending : pending_actions_) {
        if (pending.execute_at_ms > now_ms) {
            remaining.push_back(pending);
            continue;
        }
        if (const AutomationConfig* rule =
                FindAutomationById(automations, pending.automation_id)) {
            executed.push_back(*rule);
            if (on_execute) {
                on_execute(*rule);
            }
        }
    }
    pending_actions_ = std::move(remaining);
    return executed;
}

}  // namespace live_renderer
