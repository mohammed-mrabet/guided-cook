#include <gtest/gtest.h>

#include "gc/hal/simulated_power_stage.hpp"

using namespace gc;

namespace {
ThermalModel sansChienDeGarde() {
    ThermalModel m;
    m.watchdogSeconds.reset();
    return m;
}
}  // namespace

TEST(SimulatedPowerStage, LEauChauffePuisPlafonneAEbullition) {
    SimulatedPowerStage sim(sansChienDeGarde());
    sim.setPower(0, 9);
    sim.advance(60);
    const double after1min = sim.temperature(0);
    EXPECT_GT(after1min, 30.0);
    EXPECT_LT(after1min, 40.0);  // ~0,2 °C/s pour 2 L d'eau à 2 kW
    sim.advance(3600);
    EXPECT_DOUBLE_EQ(sim.temperature(0), 100.0);
    EXPECT_DOUBLE_EQ(sim.temperature(1), 20.0) << "les zones sont indépendantes";
}

TEST(SimulatedPowerStage, SansCasseroleAucuneChauffe) {
    SimulatedPowerStage sim;
    sim.setPanPresent(0, false);
    sim.setPower(0, 9);
    sim.advance(300);
    EXPECT_NEAR(sim.temperature(0), 20.0, 1e-9);
}

TEST(SimulatedPowerStage, RefroidissementVersLAmbiante) {
    SimulatedPowerStage sim;
    sim.setTemperature(0, 90.0);
    sim.advance(600);
    EXPECT_LT(sim.temperature(0), 90.0);
    EXPECT_GT(sim.temperature(0), 20.0);
}

TEST(SimulatedPowerStage, SurchauffeSansEau) {
    ThermalModel oil = sansChienDeGarde();  // poêle vide : faible inertie, pas d'eau
    oil.boilingPointC.reset();
    oil.heatCapacityJPerK = 1500.0;
    oil.lossWPerK = 4.0;
    SimulatedPowerStage sim(oil);
    sim.setPower(0, 9);
    sim.advance(3600);
    ASSERT_TRUE(sim.readStatus(0));
    EXPECT_TRUE(sim.readStatus(0)->overTemperature);
}

TEST(SimulatedPowerStage, ValideLesConsignesEtSimuleUneCarteMuette) {
    SimulatedPowerStage sim;
    EXPECT_FALSE(sim.setPower(0, 10));
    EXPECT_FALSE(sim.setPower(4, 1));
    EXPECT_FALSE(sim.readStatus(-1));
    sim.setOffline(true);
    EXPECT_FALSE(sim.setPower(0, 1));
    EXPECT_FALSE(sim.readStatus(0));
}

TEST(SimulatedPowerStage, ChienDeGardeCoupeSansConsigne) {
    SimulatedPowerStage sim;  // chien de garde à 2 s
    sim.setPower(0, 9);
    sim.advance(1.9);
    EXPECT_EQ(sim.power(0), 9);
    sim.setPower(0, 9);  // consigne renouvelée
    sim.advance(1.9);
    EXPECT_EQ(sim.power(0), 9);
    sim.advance(0.2);
    EXPECT_EQ(sim.power(0), 0);
}
