#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "gc/core/recipe_engine.hpp"
#include "test_support.hpp"

using namespace gc;
using namespace gc::test;
using namespace std::chrono_literals;
using ::testing::_;
using ::testing::AnyNumber;
using ::testing::InSequence;
using ::testing::NiceMock;
using ::testing::Return;

class RecipeEngineTest : public ::testing::Test {
protected:
    void SetUp() override {
        ON_CALL(stage, setPower(_, _)).WillByDefault(Return(true));
        // Toute consigne est permise par défaut ; chaque test ajoute ses attentes précises.
        EXPECT_CALL(stage, setPower(_, _)).Times(AnyNumber());
        ON_CALL(stage, readStatus(_)).WillByDefault([this](int) -> std::optional<ZoneStatus> {
            if (offline) return std::nullopt;
            return status;
        });
        bus.subscribe([this](const Event& e) { events.push_back(e); });
    }

    // Avance le temps par pas de 100 ms, comme la boucle de contrôle.
    void run(Millis duration) {
        for (Millis t{0}; t < duration; t += 100ms) {
            clock.advance(100ms);
            engine.tick();
        }
    }

    std::vector<EventType> types() const {
        std::vector<EventType> t;
        for (const auto& e : events) t.push_back(e.type);
        return t;
    }

    NiceMock<MockPowerStage> stage;
    ManualClock clock;
    EventBus bus;
    std::vector<Event> events;
    ZoneStatus status{20.0, true, false};
    bool offline = false;
    RecipeEngine engine{stage, clock, bus};
};

TEST_F(RecipeEngineTest, DemarreLaPremiereEtapeAvecSaPuissance) {
    EXPECT_CALL(stage, setPower(2, 9));
    engine.start(recipeOf({heat("chauffe", 9, 90, 600)}, /*zone=*/2));
    EXPECT_EQ(engine.state(), EngineState::Running);
    EXPECT_EQ(engine.currentStepIndex(), 0u);
    EXPECT_THAT(types(), ::testing::ElementsAre(EventType::RecipeStarted, EventType::StepStarted, EventType::PowerChanged));
}

TEST_F(RecipeEngineTest, MonteeEnTemperatureTermineeQuandLaCibleEstAtteinte) {
    engine.start(recipeOf({heat("chauffe", 9, 90, 600), hold("garde", 3, 60)}));
    status.temperatureC = 89.9;
    run(1s);
    EXPECT_EQ(engine.currentStepIndex(), 0u);
    EXPECT_CALL(stage, setPower(0, 3));
    status.temperatureC = 90.0;
    run(100ms);
    EXPECT_EQ(engine.currentStepIndex(), 1u);
}

TEST_F(RecipeEngineTest, MonteeEnTemperatureTropLongueArreteLaPlaque) {
    engine.start(recipeOf({heat("chauffe", 9, 90, 60)}));
    run(59900ms);
    EXPECT_EQ(engine.state(), EngineState::Running);
    EXPECT_CALL(stage, setPower(0, 0));
    run(100ms);
    EXPECT_EQ(engine.state(), EngineState::Aborted);
    EXPECT_THAT(engine.abortReason(), ::testing::HasSubstr("non atteinte"));
}

TEST_F(RecipeEngineTest, PaliersDeDureeExacte) {
    engine.start(recipeOf({hold("a", 5, 60), hold("b", 2, 30)}));
    run(59900ms);
    EXPECT_EQ(engine.currentStepIndex(), 0u);
    run(100ms);
    EXPECT_EQ(engine.currentStepIndex(), 1u);
    EXPECT_EQ(engine.commandedPower(), 2);
    run(30s);
    EXPECT_EQ(engine.state(), EngineState::Finished);
}

TEST_F(RecipeEngineTest, RegulationParHysteresis) {
    engine.start(recipeOf({regulate("mijoter", 6, 95, 2, 600)}));
    status.temperatureC = 92.9;  // sous 95 - 2 : pleine puissance de l'étape
    run(100ms);
    EXPECT_EQ(engine.commandedPower(), 6);
    status.temperatureC = 96.0;  // dans la bande : aucun changement
    run(100ms);
    EXPECT_EQ(engine.commandedPower(), 6);
    status.temperatureC = 97.1;  // au-dessus de 95 + 2 : coupure
    run(100ms);
    EXPECT_EQ(engine.commandedPower(), 0);
    status.temperatureC = 94.0;  // dans la bande en refroidissant : reste coupé
    run(100ms);
    EXPECT_EQ(engine.commandedPower(), 0);
    status.temperatureC = 92.0;
    run(100ms);
    EXPECT_EQ(engine.commandedPower(), 6);
}

TEST_F(RecipeEngineTest, AttendLaValidationDeLUtilisateur) {
    engine.start(recipeOf({waitUser("ajout", 9, 120), hold("cuire", 7, 10)}));
    EXPECT_EQ(engine.state(), EngineState::WaitingUser);
    EXPECT_EQ(events.back().type, EventType::PowerChanged);
    EXPECT_THAT(types(), ::testing::Contains(EventType::UserPromptRequested));
    run(60s);
    EXPECT_EQ(engine.state(), EngineState::WaitingUser);
    engine.confirm();
    EXPECT_EQ(engine.state(), EngineState::Running);
    EXPECT_EQ(engine.currentStepIndex(), 1u);
    engine.confirm();  // sans effet hors d'une attente
    EXPECT_EQ(engine.currentStepIndex(), 1u);
}

TEST_F(RecipeEngineTest, SansReponseDeLUtilisateurLaPlaqueSArrete) {
    engine.start(recipeOf({waitUser("ajout", 9, 120)}));
    EXPECT_CALL(stage, setPower(0, 0)).Times(::testing::AtLeast(1));
    run(120s);
    EXPECT_EQ(engine.state(), EngineState::Aborted);
}

TEST_F(RecipeEngineTest, PauseCoupeLaPuissanceEtGeleLeTemps) {
    engine.start(recipeOf({hold("cuire", 7, 60)}));
    run(20s);
    engine.pause();
    EXPECT_EQ(engine.state(), EngineState::Paused);
    EXPECT_EQ(engine.commandedPower(), 0);
    run(5min);
    EXPECT_EQ(engine.stepElapsed(), 20s);
    engine.resume();
    EXPECT_EQ(engine.commandedPower(), 7);
    run(39900ms);
    EXPECT_EQ(engine.state(), EngineState::Running);
    run(100ms);
    EXPECT_EQ(engine.state(), EngineState::Finished);
}

TEST_F(RecipeEngineTest, CasseroleRetireePuisReposee) {
    engine.start(recipeOf({hold("cuire", 7, 60)}));
    run(10s);
    status.panPresent = false;
    run(100ms);
    EXPECT_EQ(engine.state(), EngineState::Paused);
    EXPECT_EQ(engine.commandedPower(), 0);
    engine.resume();  // impossible tant que la casserole est absente
    EXPECT_EQ(engine.state(), EngineState::Paused);
    run(30s);
    status.panPresent = true;
    run(100ms);
    EXPECT_EQ(engine.state(), EngineState::Running);
    EXPECT_EQ(engine.commandedPower(), 7);
    EXPECT_EQ(engine.stepElapsed(), 10s);  // le temps sans casserole n'est pas compté
    EXPECT_THAT(types(), ::testing::IsSupersetOf({EventType::Paused, EventType::Resumed}));
}

TEST_F(RecipeEngineTest, CasseroleAbsenteTropLongtemps) {
    engine.start(recipeOf({hold("cuire", 7, 600)}));
    status.panPresent = false;
    run(59900ms);
    EXPECT_EQ(engine.state(), EngineState::Paused);
    run(200ms);
    EXPECT_EQ(engine.state(), EngineState::Aborted);
    EXPECT_THAT(engine.abortReason(), ::testing::HasSubstr("casserole absente"));
}

TEST_F(RecipeEngineTest, SurchauffeArretImmediat) {
    engine.start(recipeOf({hold("cuire", 9, 600)}));
    run(1s);
    EXPECT_CALL(stage, setPower(0, 0));
    status.overTemperature = true;
    run(100ms);
    EXPECT_EQ(engine.state(), EngineState::Aborted);
    EXPECT_EQ(engine.commandedPower(), 0);
}

TEST_F(RecipeEngineTest, CarteMuetteToleree2SecondesPuisArret) {
    engine.start(recipeOf({hold("cuire", 5, 600)}));
    offline = true;
    run(1900ms);
    EXPECT_EQ(engine.state(), EngineState::Running);
    offline = false;
    run(100ms);  // la communication revient : le compteur repart de zéro
    offline = true;
    run(1900ms);
    EXPECT_EQ(engine.state(), EngineState::Running);
    run(200ms);
    EXPECT_EQ(engine.state(), EngineState::Aborted);
    EXPECT_THAT(engine.abortReason(), ::testing::HasSubstr("ne répond plus"));
}

TEST_F(RecipeEngineTest, CommandeRenvoyeeChaqueSecondePourLeChienDeGarde) {
    engine.start(recipeOf({hold("cuire", 5, 600)}));
    EXPECT_CALL(stage, setPower(0, 5)).Times(10);
    run(10s);
}

TEST_F(RecipeEngineTest, FinDeRecettePuissanceNulleEtPlusAucuneCommande) {
    engine.start(recipeOf({hold("cuire", 5, 1)}));
    {
        InSequence seq;
        EXPECT_CALL(stage, setPower(0, 0)).Times(1);
        EXPECT_CALL(stage, setPower(_, _)).Times(0);
    }
    EXPECT_CALL(stage, readStatus(_)).Times(AnyNumber());
    run(1s);
    EXPECT_EQ(engine.state(), EngineState::Finished);
    run(10s);
    EXPECT_EQ(events.back().type, EventType::RecipeFinished);
}

TEST_F(RecipeEngineTest, AbandonIdempotentEtRedemarrageImpossiblePendantUneCuisson) {
    engine.start(recipeOf({hold("cuire", 5, 60)}));
    EXPECT_THROW(engine.start(recipeOf({hold("autre", 1, 1)})), std::logic_error);
    engine.abort("test");
    engine.abort("encore");
    EXPECT_EQ(engine.abortReason(), "test");
    EXPECT_NO_THROW(engine.start(recipeOf({hold("autre", 1, 1)})));
}

TEST_F(RecipeEngineTest, SuiteDEvenementsDUneRecetteComplete) {
    engine.start(recipeOf({hold("a", 2, 1), waitUser("b", 0, 10)}));
    run(1s);
    engine.confirm();
    EXPECT_THAT(types(), ::testing::ElementsAre(
        EventType::RecipeStarted, EventType::StepStarted, EventType::PowerChanged, EventType::StepCompleted,
        EventType::StepStarted, EventType::UserPromptRequested, EventType::PowerChanged, EventType::StepCompleted,
        EventType::RecipeFinished));
}
