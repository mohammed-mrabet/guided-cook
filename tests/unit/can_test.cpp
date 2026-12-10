#include <gtest/gtest.h>

#include "gc/hal/can.hpp"
#include "test_support.hpp"

using namespace gc;
using namespace std::chrono_literals;

TEST(CanCodec, ConsigneDePuissance) {
    const auto m = can::encodeSetPower(3, 8);
    EXPECT_EQ(m.id, 0x203u);
    EXPECT_EQ(m.dlc, 1);
    EXPECT_EQ(can::decodeSetPower(m), std::make_pair(3, 8));
    auto bad = m;
    bad.data[0] = 10;
    EXPECT_FALSE(can::decodeSetPower(bad));
    bad = m;
    bad.id = 0x204;  // zone 4 inexistante
    EXPECT_FALSE(can::decodeSetPower(bad));
}

TEST(CanCodec, EtatDeZone) {
    const auto m = can::encodeStatus(1, {187.4, true, false});
    EXPECT_EQ(m.id, 0x281u);
    const auto st = can::decodeStatus(m);
    ASSERT_TRUE(st);
    EXPECT_EQ(st->first, 1);
    EXPECT_DOUBLE_EQ(st->second.temperatureC, 187.4);
    EXPECT_TRUE(st->second.panPresent);
}

TEST(CanPowerStage, GardeLeDernierEtatEtLeDeclarePerimeApres500ms) {
    test::InMemoryCanLink link;
    ManualClock clock;
    CanPowerStage stage(link.controller, clock);

    EXPECT_FALSE(stage.readStatus(0)) << "aucun état reçu";
    link.board.send(can::encodeStatus(0, {40.0, true, false}));
    link.board.send(can::encodeStatus(0, {41.0, true, false}));
    link.board.send(can::encodeStatus(1, {80.0, true, false}));
    ASSERT_TRUE(stage.readStatus(0));
    EXPECT_DOUBLE_EQ(stage.readStatus(0)->temperatureC, 41.0);
    EXPECT_DOUBLE_EQ(stage.readStatus(1)->temperatureC, 80.0);
    clock.advance(501ms);
    EXPECT_FALSE(stage.readStatus(0));
}

TEST(CanPowerStage, EnvoieLaConsigne) {
    test::InMemoryCanLink link;
    ManualClock clock;
    CanPowerStage stage(link.controller, clock);
    EXPECT_TRUE(stage.setPower(2, 6));
    const auto m = link.board.receive(0ms);
    ASSERT_TRUE(m);
    EXPECT_EQ(can::decodeSetPower(*m), std::make_pair(2, 6));
}
