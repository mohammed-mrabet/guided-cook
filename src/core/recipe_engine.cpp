#include "gc/core/recipe_engine.hpp"

#include <sstream>
#include <stdexcept>

namespace gc {

const char* toString(EngineState state) {
    switch (state) {
        case EngineState::Idle: return "repos";
        case EngineState::Running: return "en cours";
        case EngineState::WaitingUser: return "attente utilisateur";
        case EngineState::Paused: return "pause";
        case EngineState::Finished: return "terminée";
        case EngineState::Aborted: return "abandonnée";
    }
    return "?";
}

const char* toString(EventType type) {
    switch (type) {
        case EventType::RecipeStarted: return "RecipeStarted";
        case EventType::StepStarted: return "StepStarted";
        case EventType::StepCompleted: return "StepCompleted";
        case EventType::UserPromptRequested: return "UserPromptRequested";
        case EventType::Paused: return "Paused";
        case EventType::Resumed: return "Resumed";
        case EventType::PowerChanged: return "PowerChanged";
        case EventType::RecipeFinished: return "RecipeFinished";
        case EventType::RecipeAborted: return "RecipeAborted";
    }
    return "?";
}

namespace {
long long secondsOf(Millis d) { return std::chrono::duration_cast<std::chrono::seconds>(d).count(); }
}  // namespace

RecipeEngine::RecipeEngine(IPowerStage& stage, const IClock& clock, EventBus& bus, SafetyConfig safety)
    : stage_(stage), clock_(clock), bus_(bus), safety_(safety) {}

bool RecipeEngine::active() const {
    return state_ == EngineState::Running || state_ == EngineState::WaitingUser || state_ == EngineState::Paused;
}

std::optional<std::size_t> RecipeEngine::currentStepIndex() const {
    if (!active()) return std::nullopt;
    return step_;
}

void RecipeEngine::start(const Recipe& recipe) {
    if (active()) throw std::logic_error("une recette est déjà en cours");
    if (recipe.steps.empty()) throw std::invalid_argument("recette sans étape");
    recipe_ = recipe;
    abortReason_.clear();
    pauseCause_ = PauseCause::None;
    panAbsentSince_.reset();
    commLostSince_.reset();
    lastTemp_.reset();
    commanded_ = 0;
    lastTick_ = clock_.now();
    bus_.publish({EventType::RecipeStarted, "", recipe_.name, 0});
    enterStep(0);
}

void RecipeEngine::enterStep(std::size_t index) {
    step_ = index;
    stepElapsed_ = Millis{0};
    const Step& s = recipe_.steps[step_];
    bus_.publish({EventType::StepStarted, s.id, s.label, static_cast<double>(step_)});
    if (s.type == StepType::WaitUser) {
        state_ = EngineState::WaitingUser;
        bus_.publish({EventType::UserPromptRequested, s.id, s.prompt, 0});
    } else {
        state_ = EngineState::Running;
    }
    command(s.power);
}

void RecipeEngine::completeStep() {
    bus_.publish({EventType::StepCompleted, recipe_.steps[step_].id, recipe_.steps[step_].label,
                  static_cast<double>(stepElapsed_.count()) / 1000.0});
    if (step_ + 1 >= recipe_.steps.size()) {
        stopPower();
        state_ = EngineState::Finished;
        bus_.publish({EventType::RecipeFinished, "", recipe_.name, 0});
        return;
    }
    enterStep(step_ + 1);
}

void RecipeEngine::command(int level, bool force) {
    if (level == commanded_ && !force) return;
    stage_.setPower(recipe_.zone, level);
    lastCommandAt_ = clock_.now();
    if (level != commanded_) {
        commanded_ = level;
        bus_.publish({EventType::PowerChanged, active() ? recipe_.steps[step_].id : "", "", static_cast<double>(level)});
    }
}

void RecipeEngine::stopPower() { command(0, /*force=*/true); }

void RecipeEngine::tick() {
    if (!active()) return;
    const TimePoint now = clock_.now();
    const Millis dt = now - lastTick_;
    lastTick_ = now;

    const auto status = stage_.readStatus(recipe_.zone);
    if (!status) {
        if (!commLostSince_) commLostSince_ = now;
        if (now - *commLostSince_ >= safety_.commLossLimit) {
            abort("la carte de puissance ne répond plus depuis " + std::to_string(secondsOf(now - *commLostSince_)) + " s");
        }
        return;
    }
    commLostSince_.reset();
    lastTemp_ = status->temperatureC;

    if (status->overTemperature) {
        abort("surchauffe signalée par la carte de puissance");
        return;
    }

    const bool wasPaused = state_ == EngineState::Paused;
    if (!status->panPresent) {
        if (!panAbsentSince_) panAbsentSince_ = now;
        if (now - *panAbsentSince_ >= safety_.panAbsentLimit) {
            abort("casserole absente depuis plus de " + std::to_string(secondsOf(safety_.panAbsentLimit)) + " s");
            return;
        }
        if (state_ != EngineState::Paused) {
            stateBeforePause_ = state_;
            state_ = EngineState::Paused;
            pauseCause_ = PauseCause::PanRemoved;
            stopPower();
            bus_.publish({EventType::Paused, recipe_.steps[step_].id, "casserole retirée", 0});
        }
    } else {
        panAbsentSince_.reset();
        if (state_ == EngineState::Paused && pauseCause_ == PauseCause::PanRemoved) resume();
    }

    if (state_ == EngineState::Paused || wasPaused) {
        // Le temps passé en pause ne compte pas dans la durée de l'étape.
        if (state_ == EngineState::Paused && now - lastCommandAt_ >= safety_.keepAlivePeriod) stopPower();
        if (state_ == EngineState::Paused) return;
    } else {
        stepElapsed_ += dt;
    }

    runStep(*status);
    if (active() && state_ != EngineState::Paused && now - lastCommandAt_ >= safety_.keepAlivePeriod) {
        command(commanded_, /*force=*/true);
    }
}

void RecipeEngine::runStep(const ZoneStatus& status) {
    const Step& s = recipe_.steps[step_];
    const double t = status.temperatureC;
    switch (s.type) {
        case StepType::HeatUntil:
            if (t >= *s.targetTempC) {
                completeStep();
            } else if (stepElapsed_ >= *s.timeout) {
                std::ostringstream m;
                m << "température cible " << *s.targetTempC << " °C non atteinte en " << s.timeout->count()
                  << " s (étape « " << s.id << " »)";
                abort(m.str());
            } else {
                command(s.power);
            }
            break;
        case StepType::Hold:
            if (stepElapsed_ >= *s.duration) completeStep();
            else command(s.power);
            break;
        case StepType::Regulate:
            if (stepElapsed_ >= *s.duration) {
                completeStep();
            } else if (t < *s.targetTempC - s.hysteresisC) {
                command(s.power);
            } else if (t > *s.targetTempC + s.hysteresisC) {
                command(0);
            }
            break;
        case StepType::WaitUser:
            if (stepElapsed_ >= s.timeout.value_or(safety_.defaultUserTimeout)) {
                abort("aucune réponse de l'utilisateur à l'étape « " + s.id + " »");
            } else {
                command(s.power);
            }
            break;
    }
}

void RecipeEngine::confirm() {
    if (state_ == EngineState::WaitingUser) completeStep();
}

void RecipeEngine::pause() {
    if (state_ != EngineState::Running && state_ != EngineState::WaitingUser) return;
    stateBeforePause_ = state_;
    state_ = EngineState::Paused;
    pauseCause_ = PauseCause::User;
    stopPower();
    bus_.publish({EventType::Paused, recipe_.steps[step_].id, "pause demandée", 0});
}

void RecipeEngine::resume() {
    if (state_ != EngineState::Paused) return;
    if (pauseCause_ == PauseCause::PanRemoved && panAbsentSince_) return;  // la casserole doit revenir d'abord
    state_ = stateBeforePause_;
    pauseCause_ = PauseCause::None;
    lastTick_ = clock_.now();
    bus_.publish({EventType::Resumed, recipe_.steps[step_].id, "", 0});
    command(recipe_.steps[step_].power);
}

void RecipeEngine::abort(const std::string& reason) {
    if (!active()) return;
    stopPower();
    state_ = EngineState::Aborted;
    abortReason_ = reason;
    bus_.publish({EventType::RecipeAborted, recipe_.steps[step_].id, reason, 0});
}

}  // namespace gc
