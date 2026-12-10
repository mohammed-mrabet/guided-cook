// Recettes complètes sur la plaque simulée, avec injection de pannes.
#include <gtest/gtest.h>

#include "gc/config/recipe_loader.hpp"
#include "gc/core/recipe_engine.hpp"
#include "gc/hal/simulated_power_stage.hpp"
#include "test_support.hpp"

using namespace gc;
using namespace std::chrono_literals;

namespace {

struct RunResult {
    EngineState state;
    double minutes;
    double maxTemp;
    std::string reason;
};

// Exécute une recette ; `onTick(t_s)` permet d'injecter des événements à un instant donné.
RunResult simulate(const Recipe& recipe, SimulatedPowerStage& sim, const std::function<void(double)>& onTick = {}) {
    ManualClock clock;
    EventBus bus;
    RecipeEngine engine(sim, clock, bus);
    engine.start(recipe);
    double t = 0, maxTemp = 0;
    Millis waiting{0};
    while ((engine.state() != EngineState::Finished && engine.state() != EngineState::Aborted) && t < 4 * 3600) {
        if (engine.state() == EngineState::WaitingUser && (waiting += 100ms) >= 5s) {
            waiting = 0ms;
            engine.confirm();
        }
        if (onTick) onTick(t);
        engine.tick();
        sim.advance(0.1);
        clock.advance(100ms);
        t += 0.1;
        maxTemp = std::max(maxTemp, sim.temperature(recipe.zone));
    }
    return {engine.state(), t / 60.0, maxTemp, engine.abortReason()};
}

Recipe load(const std::string& name) { return RecipeLoader::fromFile(std::string(GC_RECIPES_DIR) + "/" + name); }

}  // namespace

class RecetteSimulee : public ::testing::TestWithParam<const char*> {};

TEST_P(RecetteSimulee, VaJusquAuBoutEtLaissePlaqueEteinte) {
    SimulatedPowerStage sim;
    const Recipe r = load(GetParam());
    const RunResult run = simulate(r, sim);
    EXPECT_EQ(run.state, EngineState::Finished) << run.reason;
    EXPECT_EQ(sim.power(r.zone), 0);
    EXPECT_LE(run.maxTemp, 100.0);
}

INSTANTIATE_TEST_SUITE_P(Recettes, RecetteSimulee, ::testing::Values("pates.json", "riz.json", "sauce_tomate.json"));

TEST(Simulation, PatesDureeRealiste) {
    SimulatedPowerStage sim;
    const RunResult run = simulate(load("pates.json"), sim);
    ASSERT_EQ(run.state, EngineState::Finished);
    // ~8 min d'ébullition + 9 min de cuisson + validations
    EXPECT_GT(run.minutes, 15.0);
    EXPECT_LT(run.minutes, 20.0);
}

TEST(Simulation, RegulationTientLaTemperaturePendantLaCuisson) {
    SimulatedPowerStage sim;
    const Recipe r = load("sauce_tomate.json");
    ManualClock clock;
    EventBus bus;
    RecipeEngine engine(sim, clock, bus);
    engine.start(r);
    double minT = 1000, maxT = 0;
    for (int i = 0; i < 40 * 60 * 10 && engine.state() == EngineState::Running; ++i) {
        engine.tick();
        sim.advance(0.1);
        clock.advance(100ms);
        // après 2 min de mijotage, la température reste dans la bande 92 ± 2 (+ inertie)
        if (engine.currentStepIndex() == 1u && engine.stepElapsed() > 2min) {
            minT = std::min(minT, sim.temperature(r.zone));
            maxT = std::max(maxT, sim.temperature(r.zone));
        }
    }
    EXPECT_GT(minT, 89.0);
    EXPECT_LT(maxT, 95.0);
}

TEST(Simulation, CasseroleRetireeUneMinutePuisReposee) {
    SimulatedPowerStage ref, sim;
    const Recipe r = load("pates.json");
    const RunResult normal = simulate(r, ref);
    const RunResult perturbe = simulate(r, sim, [&](double t) {
        if (t > 700 && t < 740) sim.setPanPresent(r.zone, false);
        if (t >= 740) sim.setPanPresent(r.zone, true);
    });
    EXPECT_EQ(perturbe.state, EngineState::Finished);
    EXPECT_GT(perturbe.minutes, normal.minutes + 0.5) << "le temps sans casserole n'est pas compté";
}

TEST(Simulation, CarteMuetteArretDuMoteurEtChienDeGardeDeLaCarte) {
    SimulatedPowerStage sim;
    const Recipe r = load("pates.json");
    const RunResult run = simulate(r, sim, [&](double t) {
        if (t > 120) sim.setOffline(true);
    });
    EXPECT_EQ(run.state, EngineState::Aborted);
    sim.setOffline(false);
    EXPECT_EQ(sim.power(r.zone), 0) << "la carte s'est coupée seule faute de consigne";
}

TEST(Simulation, SurchauffeSansEauDetectee) {
    ThermalModel poeleVide;  // faible inertie, pas d'eau
    poeleVide.boilingPointC.reset();
    poeleVide.heatCapacityJPerK = 1500.0;
    poeleVide.lossWPerK = 4.0;
    SimulatedPowerStage sim(poeleVide);
    const RunResult run = simulate(test::recipeOf({test::hold("saisir", 9, 3600)}), sim);
    EXPECT_EQ(run.state, EngineState::Aborted);
    EXPECT_NE(run.reason.find("surchauffe"), std::string::npos);
    EXPECT_EQ(sim.power(0), 0);
}
