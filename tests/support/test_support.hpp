#pragma once
#include <gmock/gmock.h>

#include <deque>
#include <mutex>
#include <vector>

#include "gc/config/recipe.hpp"
#include "gc/hal/can.hpp"
#include "gc/hal/power_stage.hpp"

namespace gc::test {

class MockPowerStage : public IPowerStage {
public:
    MOCK_METHOD(bool, setPower, (int zone, int level), (override));
    MOCK_METHOD(std::optional<ZoneStatus>, readStatus, (int zone), (override));
};

// Bus CAN en mémoire : deux extrémités reliées, sans noyau ni matériel.
class InMemoryCanLink {
public:
    class End : public ICanBus {
    public:
        End(std::deque<CanMessage>& out, std::deque<CanMessage>& in, std::mutex& m) : out_(out), in_(in), m_(m) {}
        bool send(const CanMessage& msg) override {
            std::lock_guard<std::mutex> l(m_);
            out_.push_back(msg);
            return true;
        }
        std::optional<CanMessage> receive(Millis) override {
            std::lock_guard<std::mutex> l(m_);
            if (in_.empty()) return std::nullopt;
            auto msg = in_.front();
            in_.pop_front();
            return msg;
        }

    private:
        std::deque<CanMessage>& out_;
        std::deque<CanMessage>& in_;
        std::mutex& m_;
    };
    End controller{toBoard_, toController_, mutex_};
    End board{toController_, toBoard_, mutex_};

private:
    std::deque<CanMessage> toBoard_, toController_;
    std::mutex mutex_;
};

inline Step heat(const std::string& id, int power, double target, int timeoutS) {
    Step s;
    s.id = id;
    s.label = id;
    s.type = StepType::HeatUntil;
    s.power = power;
    s.targetTempC = target;
    s.timeout = Seconds(timeoutS);
    return s;
}
inline Step hold(const std::string& id, int power, int durationS) {
    Step s;
    s.id = id;
    s.label = id;
    s.type = StepType::Hold;
    s.power = power;
    s.duration = Seconds(durationS);
    return s;
}
inline Step regulate(const std::string& id, int power, double target, double hyst, int durationS) {
    Step s = hold(id, power, durationS);
    s.type = StepType::Regulate;
    s.targetTempC = target;
    s.hysteresisC = hyst;
    return s;
}
inline Step waitUser(const std::string& id, int power, int timeoutS) {
    Step s;
    s.id = id;
    s.label = id;
    s.type = StepType::WaitUser;
    s.power = power;
    s.prompt = "valider";
    s.timeout = Seconds(timeoutS);
    return s;
}
inline Recipe recipeOf(std::vector<Step> steps, int zone = 0) {
    Recipe r;
    r.id = "test";
    r.name = "Recette de test";
    r.zone = zone;
    r.steps = std::move(steps);
    return r;
}

}  // namespace gc::test
