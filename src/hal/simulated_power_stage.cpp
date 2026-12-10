#include "gc/hal/simulated_power_stage.hpp"

#include <algorithm>
#include <cmath>

namespace gc {

SimulatedPowerStage::SimulatedPowerStage(ThermalModel model) : model_(model) {
    temp_.fill(model_.ambientC);
    pan_.fill(true);
}

static bool validZone(int zone) { return zone >= 0 && zone < kZoneCount; }

bool SimulatedPowerStage::setPower(int zone, int level) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (offline_ || !validZone(zone) || level < 0 || level > kMaxPower) return false;
    power_[static_cast<std::size_t>(zone)] = level;
    sinceCommand_[static_cast<std::size_t>(zone)] = 0.0;
    return true;
}

std::optional<ZoneStatus> SimulatedPowerStage::readStatus(int zone) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (offline_ || !validZone(zone)) return std::nullopt;
    const auto z = static_cast<std::size_t>(zone);
    return ZoneStatus{temp_[z], pan_[z], temp_[z] >= model_.overTemperatureC};
}

void SimulatedPowerStage::advance(double seconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    // Pas d'intégration de 100 ms au plus : stable même quand la simulation est accélérée.
    while (seconds > 1e-9) {
        const double dt = std::min(seconds, 0.1);
        for (std::size_t z = 0; z < kZoneCount; ++z) {
            sinceCommand_[z] += dt;
            if (model_.watchdogSeconds && sinceCommand_[z] > *model_.watchdogSeconds) power_[z] = 0;
            // Sans casserole, l'induction ne transmet aucune énergie.
            const double heat = pan_[z] ? model_.efficiency * model_.maxPowerW * power_[z] / kMaxPower : 0.0;
            const double loss = model_.lossWPerK * (temp_[z] - model_.ambientC);
            temp_[z] += (heat - loss) * dt / model_.heatCapacityJPerK;
            if (model_.boilingPointC) temp_[z] = std::min(temp_[z], *model_.boilingPointC);
        }
        seconds -= dt;
    }
}

void SimulatedPowerStage::setPanPresent(int zone, bool present) {
    std::lock_guard<std::mutex> lock(mutex_);
    pan_.at(static_cast<std::size_t>(zone)) = present;
}

void SimulatedPowerStage::setTemperature(int zone, double celsius) {
    std::lock_guard<std::mutex> lock(mutex_);
    temp_.at(static_cast<std::size_t>(zone)) = celsius;
}

void SimulatedPowerStage::setOffline(bool offline) {
    std::lock_guard<std::mutex> lock(mutex_);
    offline_ = offline;
}

int SimulatedPowerStage::power(int zone) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return power_.at(static_cast<std::size_t>(zone));
}

double SimulatedPowerStage::temperature(int zone) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return temp_.at(static_cast<std::size_t>(zone));
}

}  // namespace gc
