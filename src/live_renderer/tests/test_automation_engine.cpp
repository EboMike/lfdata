#include <gtest/gtest.h>
#include "live_renderer/state/automation_engine.hpp"
#include "live_renderer/state/live_state_store.hpp"

namespace live_renderer {
namespace {

TEST(AutomationEngineTest, FiresGameStartWithAndWithoutDelay) {
    LiveStateStore store;
    AutomationEngine engine;

    AutomationConfig immediate_rule;
    immediate_rule.id = 1;
    immediate_rule.trigger = AutomationTrigger::GameStart;
    immediate_rule.delay_seconds = 0.0f;
    immediate_rule.action = AutomationActionType::SetScene;
    immediate_rule.window_id = 1;
    immediate_rule.scene_id = 2;

    AutomationConfig delayed_rule;
    delayed_rule.id = 2;
    delayed_rule.trigger = AutomationTrigger::GameStart;
    delayed_rule.delay_seconds = 5.0f;
    delayed_rule.action = AutomationActionType::SetScene;
    delayed_rule.window_id = 1;
    delayed_rule.scene_id = 3;

    const std::vector<AutomationConfig> rules = {immediate_rule, delayed_rule};

    // Idle state triggers nothing.
    auto fired = engine.Update(store.GetSnapshot(), rules, 1000);
    EXPECT_TRUE(fired.empty());
    EXPECT_EQ(engine.GetPendingActionCount(), 0u);

    // Game start fires immediate rule immediately and queues delayed rule.
    store.ResetSession();
    fired = engine.Update(store.GetSnapshot(), rules, 2000);
    ASSERT_EQ(fired.size(), 1u);
    EXPECT_EQ(fired[0].id, 1);
    EXPECT_EQ(fired[0].scene_id, 2);
    EXPECT_EQ(engine.GetPendingActionCount(), 1u);

    // Subsequent start-time update on same session does NOT re-trigger.
    store.SetGameStartTime("20261219000000000");
    fired = engine.Update(store.GetSnapshot(), rules, 6999);
    EXPECT_TRUE(fired.empty());
    EXPECT_EQ(engine.GetPendingActionCount(), 1u);

    // Delayed rule fires once now_ms reaches trigger_ms + 5000 ms.
    fired = engine.Update(store.GetSnapshot(), rules, 7000);
    ASSERT_EQ(fired.size(), 1u);
    EXPECT_EQ(fired[0].id, 2);
    EXPECT_EQ(fired[0].scene_id, 3);
    EXPECT_EQ(engine.GetPendingActionCount(), 0u);
}

TEST(AutomationEngineTest, FiresEndOfGameAfterDelayAndHandlesConsecutiveGames) {
    LiveStateStore store;
    AutomationEngine engine;

    AutomationConfig start_rule;
    start_rule.id = 10;
    start_rule.trigger = AutomationTrigger::GameStart;
    start_rule.delay_seconds = 0.0f;
    start_rule.window_id = 1;
    start_rule.scene_id = 1;

    AutomationConfig end_rule;
    end_rule.id = 20;
    end_rule.trigger = AutomationTrigger::EndOfGame;
    end_rule.delay_seconds = 3.5f;
    end_rule.window_id = 1;
    end_rule.scene_id = 4;

    const std::vector<AutomationConfig> rules = {start_rule, end_rule};

    // Game 1 starts.
    store.ResetSession();
    auto fired = engine.Update(store.GetSnapshot(), rules, 1000);
    ASSERT_EQ(fired.size(), 1u);
    EXPECT_EQ(fired[0].id, 10);

    // Game 1 completes -> schedules end_rule for 10000 + 3500 = 13500.
    store.SetGameOver(900000);
    fired = engine.Update(store.GetSnapshot(), rules, 10000);
    EXPECT_TRUE(fired.empty());
    EXPECT_EQ(engine.GetPendingActionCount(), 1u);

    // Still waiting at 13499 ms.
    fired = engine.Update(store.GetSnapshot(), rules, 13499);
    EXPECT_TRUE(fired.empty());

    // Fires at 13500 ms.
    fired = engine.Update(store.GetSnapshot(), rules, 13500);
    ASSERT_EQ(fired.size(), 1u);
    EXPECT_EQ(fired[0].id, 20);
    EXPECT_EQ(fired[0].scene_id, 4);

    // Repeating same game_over snapshot does not re-trigger.
    fired = engine.Update(store.GetSnapshot(), rules, 14000);
    EXPECT_TRUE(fired.empty());

    // Game 2 starts immediately without ClearState -> start_rule fires again.
    store.ResetSession();
    fired = engine.Update(store.GetSnapshot(), rules, 20000);
    ASSERT_EQ(fired.size(), 1u);
    EXPECT_EQ(fired[0].id, 10);
}

TEST(AutomationEngineTest, SkipsRemovedAutomationBeforeExecution) {
    LiveStateStore store;
    AutomationEngine engine;

    AutomationConfig rule;
    rule.id = 7;
    rule.trigger = AutomationTrigger::EndOfGame;
    rule.delay_seconds = 2.0f;
    rule.window_id = 1;
    rule.scene_id = 2;

    store.ResetSession();
    engine.Update(store.GetSnapshot(), {rule}, 1000);
    store.SetGameOver(60000);
    engine.Update(store.GetSnapshot(), {rule}, 2000);
    EXPECT_EQ(engine.GetPendingActionCount(), 1u);

    // User deletes the rule before the 2s delay elapses.
    auto fired = engine.Update(store.GetSnapshot(), {}, 5000);
    EXPECT_TRUE(fired.empty());
    EXPECT_EQ(engine.GetPendingActionCount(), 0u);
}

}  // namespace
}  // namespace live_renderer
