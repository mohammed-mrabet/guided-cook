#pragma once
// Lecture et validation des recettes JSON. Toutes les erreurs sont collectées
// et localisées (« steps[2].power : ... ») plutôt que d'arrêter à la première.
#include <stdexcept>
#include <string>
#include <vector>

#include "gc/config/recipe.hpp"

namespace gc {

class RecipeError : public std::runtime_error {
public:
    explicit RecipeError(std::vector<std::string> errors);
    const std::vector<std::string>& errors() const noexcept { return errors_; }

private:
    std::vector<std::string> errors_;
};

class RecipeLoader {
public:
    static Recipe fromString(const std::string& json);
    static Recipe fromFile(const std::string& path);
};

}  // namespace gc
