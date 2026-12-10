#pragma once
// Plaque à induction simulée : modèle thermique du premier ordre par zone.
//   C · dT/dt = rendement · P(niveau) − h · (T − T_ambiante)
// Avec de l'eau, la température plafonne au point d'ébullition. Permet aussi
// d'injecter des pannes (casserole retirée, surchauffe, carte muette) et reproduit
// le chien de garde d'une vraie carte de puissance.
#include <array>
#include <mutex>
#include <optional>

#include "gc/config/recipe.hpp"
#include "gc/hal/power_stage.hpp"

namespace gc {

struct ThermalModel {
    double maxPowerW = 2300.0;          // puissance au niveau 9
    double efficiency = 0.85;           // part de la puissance transmise au récipient
    double heatCapacityJPerK = 9000.0;  // ~2 L d'eau et une casserole
    double lossWPerK = 8.0;             // pertes vers l'air ambiant
    double ambientC = 20.0;
    std::optional<double> boilingPointC = 100.0;  // nullopt : pas d'eau (huile, poêle)
    double overTemperatureC = 260.0;
    // Chien de garde de la carte : sans nouvelle consigne pendant ce délai, la zone est coupée.
    std::optional<double> watchdogSeconds = 2.0;
};

class SimulatedPowerStage final : public IPowerStage {
public:
    explicit SimulatedPowerStage(ThermalModel model = {});

    bool setPower(int zone, int level) override;
    std::optional<ZoneStatus> readStatus(int zone) override;

    void advance(double seconds);  // fait avancer la physique
    void setPanPresent(int zone, bool present);
    void setTemperature(int zone, double celsius);
    void setOffline(bool offline);  // simule une carte qui ne répond plus
    int power(int zone) const;
    double temperature(int zone) const;

private:
    mutable std::mutex mutex_;
    ThermalModel model_;
    std::array<int, kZoneCount> power_{};
    std::array<double, kZoneCount> temp_{};
    std::array<bool, kZoneCount> pan_{};
    std::array<double, kZoneCount> sinceCommand_{};
    bool offline_ = false;
};

}  // namespace gc
