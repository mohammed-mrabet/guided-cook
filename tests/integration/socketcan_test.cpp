// Test sur une vraie interface SocketCAN virtuelle (vcan0), créée en CI par :
//   sudo modprobe vcan && sudo ip link add dev vcan0 type vcan && sudo ip link set up vcan0
// Ignoré si l'interface n'existe pas.
#include <gtest/gtest.h>

#include <thread>

#include "gc/hal/can.hpp"

using namespace gc;
using namespace std::chrono_literals;

TEST(SocketCan, ConsigneEtEtatSurVcan0) {
    if (!SocketCanBus::interfaceExists("vcan0")) GTEST_SKIP() << "interface vcan0 absente";
    SocketCanBus controllerBus("vcan0"), boardBus("vcan0");
    SteadyClock clock;
    CanPowerStage stage(controllerBus, clock);

    ASSERT_TRUE(stage.setPower(1, 7));
    const auto received = boardBus.receive(500ms);
    ASSERT_TRUE(received);
    EXPECT_EQ(can::decodeSetPower(*received), std::make_pair(1, 7));

    ASSERT_TRUE(boardBus.send(can::encodeStatus(1, {64.2, true, false})));
    std::optional<ZoneStatus> st;
    for (int i = 0; i < 50 && !st; ++i) {
        st = stage.readStatus(1);
        if (!st) std::this_thread::sleep_for(10ms);
    }
    ASSERT_TRUE(st);
    EXPECT_DOUBLE_EQ(st->temperatureC, 64.2);
}
