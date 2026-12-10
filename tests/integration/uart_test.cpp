// Chaîne UART complète : moteur -> UartPowerStage -> termios -> pseudo-terminal
// -> émulateur de carte -> plaque simulée, et retour.
#include <gtest/gtest.h>

#include "gc/core/recipe_engine.hpp"
#include "gc/hal/board_emulator.hpp"
#include "gc/hal/simulated_power_stage.hpp"
#include "gc/hal/uart_power_stage.hpp"
#include "test_support.hpp"

using namespace gc;
using namespace std::chrono_literals;

class UartTest : public ::testing::Test {
protected:
    UartTest()
        : pty(PtyPair::create()),
          boardPort(PosixSerialPort::adopt(pty.controller)),
          hostPort(PosixSerialPort::adopt(pty.device)),
          emulator(boardPort, sim),
          stage(hostPort, 100ms) {
        emulator.start();
    }

    SimulatedPowerStage sim;
    PtyPair pty;
    PosixSerialPort boardPort;
    PosixSerialPort hostPort;
    UartBoardEmulator emulator;
    UartPowerStage stage;
};

TEST_F(UartTest, ConsigneAcquitteeEtAppliqueeParLaCarte) {
    EXPECT_TRUE(stage.setPower(1, 6));
    EXPECT_EQ(sim.power(1), 6);
    EXPECT_FALSE(stage.setPower(1, 12)) << "consigne refusée par la carte : pas d'acquittement";
}

TEST_F(UartTest, EtatLuAuDixiemeDeDegre) {
    sim.setTemperature(2, 87.46);
    sim.setPanPresent(2, false);
    const auto st = stage.readStatus(2);
    ASSERT_TRUE(st);
    EXPECT_NEAR(st->temperatureC, 87.5, 1e-9);
    EXPECT_FALSE(st->panPresent);
}

TEST_F(UartTest, ReponsesCorrompuesRejetees) {
    emulator.setCorruptReplies(true);
    EXPECT_FALSE(stage.readStatus(0));
    EXPECT_GE(stage.crcErrors(), 2u) << "requête initiale et nouvelle tentative";
    emulator.setCorruptReplies(false);
    EXPECT_TRUE(stage.readStatus(0));
}

TEST_F(UartTest, CarteArreteeDelaiDepasse) {
    emulator.stop();
    const auto t0 = std::chrono::steady_clock::now();
    EXPECT_FALSE(stage.readStatus(0));
    EXPECT_LT(std::chrono::steady_clock::now() - t0, 1s);
}

TEST_F(UartTest, RecetteCompletePilotéeEnUart) {
    ManualClock clock;
    EventBus bus;
    RecipeEngine engine(stage, clock, bus);
    engine.start(test::recipeOf({test::heat("chauffe", 9, 30, 600), test::hold("garde", 3, 5)}));
    for (int i = 0; i < 6000 && engine.state() == EngineState::Running; ++i) {
        engine.tick();
        sim.advance(0.1);
        clock.advance(100ms);
    }
    EXPECT_EQ(engine.state(), EngineState::Finished) << engine.abortReason();
    EXPECT_EQ(sim.power(0), 0);
    EXPECT_GE(sim.temperature(0), 30.0);
}
