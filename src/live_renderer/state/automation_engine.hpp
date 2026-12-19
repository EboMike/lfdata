/**
 * @file automation_engine.hpp
 * @brief Tracks game lifecycle transitions and schedules delayed automations.
 *
 * Evaluates live GameStateSnapshot transitions for "game start" and
 * "end of game" triggers, schedules configured actions after their delay in
 * seconds, and emits due actions on subsequent ticks.
 *
 * Example:
 *   AutomationEngine engine;
 *   engine.Update(snapshot, ui_cfg.automations, now_ms, [&](const auto& rule) {
 *       // Execute rule.action
 *   });
 */

#ifndef LIVE_RENDERER_STATE_AUTOMATION_ENGINE_HPP_
#define LIVE_RENDERER_STATE_AUTOMATION_ENGINE_HPP_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>
#include "live_renderer/config/ui_config.hpp"
#include "live_renderer/state/game_state_snapshot.hpp"

namespace live_renderer {

/**
 * @brief A scheduled automation action waiting for its execution timestamp.
 */
struct PendingAutomationAction {
    int automation_id = 0;
    int64_t execute_at_ms = 0;
    AutomationActionType action = AutomationActionType::SetScene;
    int window_id = -1;
    int scene_id = -1;
};

/**
 * @brief Evaluates game lifecycle triggers and fires delayed automation rules.
 */
class AutomationEngine {
public:
    using ActionCallback = std::function<void(const AutomationConfig& rule)>;

    AutomationEngine() = default;

    /**
     * @brief Clears pending delayed actions and resets trigger tracking state.
     */
    void Reset();

    /**
     * @brief Removes any pending delayed actions queued for an automation ID.
     */
    void CancelPendingForAutomation(int automation_id);

    /**
     * @brief Evaluates triggers for the current snapshot and fires due actions.
     *
     * @param snapshot Current immutable game state snapshot.
     * @param automations Configured list of automation rules.
     * @param now_ms Current monotonic timestamp in milliseconds.
     * @param on_execute Optional callback invoked for each due automation.
     * @return List of automation rules executed during this update.
     */
    std::vector<AutomationConfig> Update(
        const GameStateSnapshot& snapshot,
        const std::vector<AutomationConfig>& automations,
        int64_t now_ms,
        const ActionCallback& on_execute = nullptr);

    size_t GetPendingActionCount() const { return pending_actions_.size(); }
    const std::vector<PendingAutomationAction>& GetPendingActions() const {
        return pending_actions_;
    }

    /**
     * @brief Returns the current steady-clock timestamp in milliseconds.
     */
    static int64_t CurrentSteadyMillis();

private:
    static const AutomationConfig* FindAutomationById(
        const std::vector<AutomationConfig>& automations, int automation_id);

    bool last_in_session_ = false;
    bool last_game_over_ = false;
    uint64_t last_session_id_ = 0;
    std::vector<PendingAutomationAction> pending_actions_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_STATE_AUTOMATION_ENGINE_HPP_
