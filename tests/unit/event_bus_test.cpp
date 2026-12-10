#include <gtest/gtest.h>

#include <atomic>
#include <thread>

#include "gc/core/event_bus.hpp"
#include "gc/core/message_queue.hpp"

using namespace gc;

TEST(EventBus, DiffuseATousLesAbonnes) {
    EventBus bus;
    int a = 0, b = 0;
    bus.subscribe([&](const Event&) { ++a; });
    bus.subscribe([&](const Event& e) { b += static_cast<int>(e.value); });
    bus.publish({EventType::PowerChanged, "x", "", 5});
    EXPECT_EQ(a, 1);
    EXPECT_EQ(b, 5);
}

TEST(EventBus, UnAbonnePeutPublierSansInterblocage) {
    EventBus bus;
    int finished = 0;
    bus.subscribe([&](const Event& e) {
        if (e.type == EventType::StepCompleted) bus.publish({EventType::RecipeFinished, "", "", 0});
        if (e.type == EventType::RecipeFinished) ++finished;
    });
    bus.publish({EventType::StepCompleted, "", "", 0});
    EXPECT_EQ(finished, 1);
}

TEST(MessageQueue, ProducteursMultiplesSansPerte) {
    MessageQueue<int> q;
    constexpr int kThreads = 4, kPerThread = 10000;
    std::vector<std::thread> producers;
    for (int t = 0; t < kThreads; ++t)
        producers.emplace_back([&] {
            for (int i = 0; i < kPerThread; ++i) q.push(1);
        });
    long long sum = 0;
    int received = 0;
    while (received < kThreads * kPerThread) {
        if (auto v = q.tryPop()) {
            sum += *v;
            ++received;
        }
    }
    for (auto& p : producers) p.join();
    EXPECT_EQ(sum, kThreads * kPerThread);
    EXPECT_FALSE(q.tryPop());
}
