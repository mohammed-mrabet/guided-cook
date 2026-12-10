#pragma once
// Bus d'événements (publication / abonnement) entre le moteur et les autres
// composants (interface, journal, trace). Thread-safe : les abonnés sont copiés
// avant l'appel, un abonné peut donc publier sans interblocage.
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace gc {

enum class EventType {
    RecipeStarted,
    StepStarted,
    StepCompleted,
    UserPromptRequested,
    Paused,
    Resumed,
    PowerChanged,
    RecipeFinished,
    RecipeAborted
};

const char* toString(EventType type);

struct Event {
    EventType type;
    std::string stepId;
    std::string message;
    double value = 0.0;
};

class EventBus {
public:
    using Handler = std::function<void(const Event&)>;

    void subscribe(Handler handler) {
        std::lock_guard<std::mutex> lock(mutex_);
        handlers_.push_back(std::move(handler));
    }

    void publish(const Event& event) const {
        std::vector<Handler> copy;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            copy = handlers_;
        }
        for (const auto& h : copy) h(event);
    }

private:
    mutable std::mutex mutex_;
    std::vector<Handler> handlers_;
};

}  // namespace gc
