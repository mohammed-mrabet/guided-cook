#pragma once
// Modèle d'une recette : une suite d'étapes décrites en JSON (voir docs/FORMAT_RECETTE.md).
#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace gc {

using Seconds = std::chrono::seconds;

enum class StepType {
    HeatUntil,  // chauffer à une puissance donnée jusqu'à une température (avec délai maximal)
    Hold,       // garder une puissance pendant une durée
    Regulate,   // maintenir une température pendant une durée (régulation par hystérésis)
    WaitUser    // attendre une action de l'utilisateur (avec délai maximal)
};

const char* toString(StepType type);

struct Step {
    std::string id;
    std::string label;
    StepType type = StepType::Hold;
    int power = 0;                         // niveau de puissance 0..9 (HeatUntil, Hold, WaitUser ; maximum pour Regulate)
    std::optional<double> targetTempC;     // HeatUntil, Regulate
    double hysteresisC = 2.0;              // Regulate
    std::optional<Seconds> duration;       // Hold, Regulate
    std::optional<Seconds> timeout;        // HeatUntil, WaitUser
    std::string prompt;                    // WaitUser : message affiché
};

struct Recipe {
    std::string id;
    std::string name;
    int version = 1;
    int zone = 0;
    std::vector<Step> steps;
};

constexpr int kMaxPower = 9;
constexpr int kZoneCount = 4;

}  // namespace gc
