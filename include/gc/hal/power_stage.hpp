#pragma once
// Couche d'abstraction des entrées / sorties : le moteur de recettes ne connaît
// que cette interface. Implémentations : simulateur, carte de puissance en UART,
// carte de puissance sur bus CAN.
#include <optional>

namespace gc {

struct ZoneStatus {
    double temperatureC = 20.0;
    bool panPresent = true;
    bool overTemperature = false;
};

class IPowerStage {
public:
    virtual ~IPowerStage() = default;
    // Fixe le niveau de puissance (0..9) d'une zone. false si la commande n'a pas été acquittée.
    virtual bool setPower(int zone, int level) = 0;
    // État de la zone ; std::nullopt si la carte ne répond pas.
    virtual std::optional<ZoneStatus> readStatus(int zone) = 0;
};

}  // namespace gc
