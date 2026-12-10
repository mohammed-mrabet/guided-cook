#pragma once
// Horloge injectable : l'application utilise l'horloge monotone du système,
// les tests une horloge manuelle (aucun test ne dépend du temps réel).
#include <chrono>

namespace gc {

using Millis = std::chrono::milliseconds;
using TimePoint = std::chrono::time_point<std::chrono::steady_clock, Millis>;

class IClock {
public:
    virtual ~IClock() = default;
    virtual TimePoint now() const = 0;
};

class SteadyClock final : public IClock {
public:
    TimePoint now() const override {
        return std::chrono::time_point_cast<Millis>(std::chrono::steady_clock::now());
    }
};

class ManualClock final : public IClock {
public:
    TimePoint now() const override { return now_; }
    void advance(Millis d) { now_ += d; }

private:
    TimePoint now_{};
};

}  // namespace gc
