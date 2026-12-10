#pragma once
// Moteur d'exécution des recettes : machine à états appelée périodiquement (tick).
//
// Règles de sûreté (toutes testées) :
//  - fin, abandon ou pause : la puissance est toujours remise à 0 ;
//  - casserole retirée : pause automatique, reprise quand elle revient, abandon au-delà d'un délai ;
//  - surchauffe signalée par la carte : abandon immédiat ;
//  - carte muette au-delà d'un délai : abandon ;
//  - la commande de puissance est renvoyée périodiquement (la carte coupe si elle n'en reçoit plus).
#include <optional>
#include <string>

#include "gc/config/recipe.hpp"
#include "gc/core/clock.hpp"
#include "gc/core/event_bus.hpp"
#include "gc/hal/power_stage.hpp"

namespace gc {

enum class EngineState { Idle, Running, WaitingUser, Paused, Finished, Aborted };
const char* toString(EngineState state);

struct SafetyConfig {
    Millis panAbsentLimit{std::chrono::seconds(60)};
    Millis commLossLimit{std::chrono::seconds(2)};
    Millis keepAlivePeriod{std::chrono::seconds(1)};
    Seconds defaultUserTimeout{std::chrono::minutes(10)};
};

class RecipeEngine {
public:
    RecipeEngine(IPowerStage& stage, const IClock& clock, EventBus& bus, SafetyConfig safety = {});

    void start(const Recipe& recipe);
    void tick();
    void confirm();
    void pause();
    void resume();
    void abort(const std::string& reason);

    EngineState state() const { return state_; }
    std::optional<std::size_t> currentStepIndex() const;
    const std::string& abortReason() const { return abortReason_; }
    int commandedPower() const { return commanded_; }
    std::optional<double> lastTemperature() const { return lastTemp_; }
    Millis stepElapsed() const { return stepElapsed_; }

private:
    enum class PauseCause { None, User, PanRemoved };

    void enterStep(std::size_t index);
    void completeStep();
    void command(int level, bool force = false);
    void runStep(const ZoneStatus& status);
    void stopPower();
    bool active() const;

    IPowerStage& stage_;
    const IClock& clock_;
    EventBus& bus_;
    SafetyConfig safety_;

    Recipe recipe_;
    EngineState state_ = EngineState::Idle;
    EngineState stateBeforePause_ = EngineState::Running;
    PauseCause pauseCause_ = PauseCause::None;
    std::size_t step_ = 0;
    Millis stepElapsed_{0};
    TimePoint lastTick_{};
    TimePoint lastCommandAt_{};
    std::optional<TimePoint> panAbsentSince_;
    std::optional<TimePoint> commLostSince_;
    std::optional<double> lastTemp_;
    int commanded_ = 0;
    std::string abortReason_;
};

}  // namespace gc
