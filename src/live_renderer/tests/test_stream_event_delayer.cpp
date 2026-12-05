/**
 * @file test_stream_event_delayer.cpp
 * @brief Unit tests for StreamEventDelayer wall-clock event delaying.
 */

#include <gtest/gtest.h>
#include "live_renderer/network/stream_event_delayer.hpp"

namespace live_renderer {

TEST(StreamEventDelayerTest, ParsesGameStartWallTimeMs) {
    int64_t t1 = 0;
    int64_t t2 = 0;
    ASSERT_TRUE(StreamEventDelayer::ParseGameStartWallTimeMs(
        "20261205162310000", t1));
    ASSERT_TRUE(StreamEventDelayer::ParseGameStartWallTimeMs(
        "20261205162317000", t2));
    EXPECT_EQ(t2 - t1, 7000);

    int64_t t3 = 0;
    ASSERT_TRUE(StreamEventDelayer::ParseGameStartWallTimeMs(
        "20261205162310", t3));
    EXPECT_EQ(t3, t1);

    int64_t bad = 0;
    EXPECT_FALSE(StreamEventDelayer::ParseGameStartWallTimeMs("invalid", bad));
    EXPECT_FALSE(StreamEventDelayer::ParseGameStartWallTimeMs("2026", bad));
}

TEST(StreamEventDelayerTest, DelaysEventsBasedOnGameStartAndLatency) {
    LiveStateStore store;
    ProtocolParser parser(store);
    StreamEventDelayer delayer(parser);

    int64_t start_wall_ms = 0;
    ASSERT_TRUE(StreamEventDelayer::ParseGameStartWallTimeMs(
        "20261205162310000", start_wall_ms));  // 4:23:10pm

    delayer.SetEnabled(true);
    delayer.SetLatencyMs(2000);

    // At 4:23:10pm: game start (type 2) arrives, delayed until 4:23:12pm
    delayer.SubmitLine("2\t0\t20261205162310000\r\n", start_wall_ms);
    delayer.SubmitLine("15\t0\t1\tRed\t#ff0000\t101\r\n", start_wall_ms);
    EXPECT_EQ(delayer.GetQueuedCount(), 2u);
    EXPECT_FALSE(store.GetSnapshot().in_session);

    // At 4:23:15pm (5s into game), an event at offset 5000ms arrives.
    // With 2000ms latency, it must not be processed until 4:23:17pm.
    const int64_t at_5s = start_wall_ms + 5000;
    EXPECT_EQ(delayer.ProcessDueEvents(at_5s), 2u);  // type 2 + type 15 due at +2s
    EXPECT_TRUE(store.GetSnapshot().in_session);

    delayer.SubmitLine("1\t5000\t1\t1500\r\n", at_5s);
    EXPECT_EQ(delayer.GetQueuedCount(), 1u);
    EXPECT_EQ(store.GetSnapshot().teams[1].score, 0);

    // At 4:23:16.999pm (1ms before due), still queued
    EXPECT_EQ(delayer.ProcessDueEvents(start_wall_ms + 6999), 0u);
    EXPECT_EQ(store.GetSnapshot().teams[1].score, 0);

    // At 4:23:17.000pm (5000 + 2000 ms), event is processed and rendered
    EXPECT_EQ(delayer.ProcessDueEvents(start_wall_ms + 7000), 1u);
    EXPECT_EQ(delayer.GetQueuedCount(), 0u);
    EXPECT_EQ(store.GetSnapshot().teams[1].score, 1500);
}

TEST(StreamEventDelayerTest, DisabledDelayFlushesQueuedAndProcessesImmediately) {
    LiveStateStore store;
    ProtocolParser parser(store);
    StreamEventDelayer delayer(parser);

    int64_t start_wall_ms = 0;
    ASSERT_TRUE(StreamEventDelayer::ParseGameStartWallTimeMs(
        "20261205162310000", start_wall_ms));

    delayer.SetEnabled(true);
    delayer.SetLatencyMs(5000);
    delayer.SubmitLine("2\t0\t20261205162310000\r\n", start_wall_ms);
    delayer.SubmitLine("15\t0\t1\tRed\t#ff0000\t101\r\n", start_wall_ms);
    delayer.SubmitLine("1\t1000\t1\t900\r\n", start_wall_ms + 1000);
    EXPECT_EQ(delayer.GetQueuedCount(), 3u);

    // Disabling delay flushes all queued events on next ProcessDueEvents
    delayer.SetEnabled(false);
    EXPECT_EQ(delayer.ProcessDueEvents(start_wall_ms + 1000), 3u);
    EXPECT_EQ(store.GetSnapshot().teams[1].score, 900);

    // Subsequent lines process immediately
    delayer.SubmitLine("1\t2000\t1\t1200\r\n", start_wall_ms + 2000);
    EXPECT_EQ(delayer.GetQueuedCount(), 0u);
    EXPECT_EQ(store.GetSnapshot().teams[1].score, 1200);
}

TEST(StreamEventDelayerTest, NewGameResetClearsPendingEvents) {
    LiveStateStore store;
    ProtocolParser parser(store);
    StreamEventDelayer delayer(parser);

    int64_t start_wall_ms = 0;
    ASSERT_TRUE(StreamEventDelayer::ParseGameStartWallTimeMs(
        "20261205162310000", start_wall_ms));

    delayer.SetEnabled(true);
    delayer.SetLatencyMs(5000);
    delayer.SubmitLine("2\t0\t20261205162310000\r\n", start_wall_ms);
    delayer.SubmitLine("15\t0\t1\tRed\t#ff0000\t101\r\n", start_wall_ms);
    delayer.SubmitLine("1\t1000\t1\t900\r\n", start_wall_ms + 1000);
    EXPECT_EQ(delayer.GetQueuedCount(), 3u);

    // New game (type 98) clears old queued events and resets session
    delayer.SubmitLine("98\t0\r\n", start_wall_ms + 1500);
    EXPECT_EQ(delayer.GetQueuedCount(), 0u);
    EXPECT_TRUE(store.GetSnapshot().teams.empty());
}

}  // namespace live_renderer
