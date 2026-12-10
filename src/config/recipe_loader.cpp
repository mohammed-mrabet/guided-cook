#include "gc/config/recipe_loader.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

namespace gc {

using nlohmann::json;

const char* toString(StepType type) {
    switch (type) {
        case StepType::HeatUntil: return "heat_until";
        case StepType::Hold: return "hold";
        case StepType::Regulate: return "regulate";
        case StepType::WaitUser: return "wait_user";
    }
    return "?";
}

static std::string joinErrors(const std::vector<std::string>& errors) {
    std::ostringstream out;
    out << "recette invalide (" << errors.size() << " erreur" << (errors.size() > 1 ? "s" : "") << ")";
    for (const auto& e : errors) out << "\n  - " << e;
    return out.str();
}

RecipeError::RecipeError(std::vector<std::string> errors)
    : std::runtime_error(joinErrors(errors)), errors_(std::move(errors)) {}

namespace {

class Reader {
public:
    std::vector<std::string> errors;

    void error(const std::string& where, const std::string& what) { errors.push_back(where + " : " + what); }

    std::string text(const json& obj, const std::string& key, const std::string& where, bool required = true) {
        if (!obj.contains(key)) {
            if (required) error(where + key, "champ obligatoire manquant");
            return {};
        }
        if (!obj[key].is_string() || obj[key].get<std::string>().empty()) {
            error(where + key, "texte non vide attendu");
            return {};
        }
        return obj[key].get<std::string>();
    }

    std::optional<double> number(const json& obj, const std::string& key, const std::string& where, double lo,
                                 double hi) {
        if (!obj.contains(key)) return std::nullopt;
        if (!obj[key].is_number()) {
            error(where + key, "nombre attendu");
            return std::nullopt;
        }
        const double v = obj[key].get<double>();
        if (v < lo || v > hi) {
            std::ostringstream m;
            m << "valeur " << v << " hors de l'intervalle [" << lo << ", " << hi << "]";
            error(where + key, m.str());
            return std::nullopt;
        }
        return v;
    }

    std::optional<int> integer(const json& obj, const std::string& key, const std::string& where, int lo, int hi) {
        if (obj.contains(key) && !obj[key].is_number_integer()) {
            error(where + key, "entier attendu");
            return std::nullopt;
        }
        auto v = number(obj, key, where, lo, hi);
        if (!v) return std::nullopt;
        return static_cast<int>(*v);
    }

    void require(bool present, const std::string& where, const std::string& key, const char* type) {
        if (!present) error(where + key, std::string("champ obligatoire pour une étape ") + type);
    }
};

std::optional<StepType> parseType(const std::string& s) {
    if (s == "heat_until") return StepType::HeatUntil;
    if (s == "hold") return StepType::Hold;
    if (s == "regulate") return StepType::Regulate;
    if (s == "wait_user") return StepType::WaitUser;
    return std::nullopt;
}

}  // namespace

Recipe RecipeLoader::fromString(const std::string& text) {
    json doc;
    try {
        doc = json::parse(text);
    } catch (const json::parse_error& e) {
        throw RecipeError({std::string("JSON illisible : ") + e.what()});
    }
    if (!doc.is_object()) throw RecipeError({"la racine doit être un objet JSON"});

    Reader r;
    Recipe recipe;
    recipe.id = r.text(doc, "id", "");
    recipe.name = r.text(doc, "name", "");
    recipe.version = r.integer(doc, "version", "", 1, 1000).value_or(1);
    recipe.zone = r.integer(doc, "zone", "", 0, kZoneCount - 1).value_or(0);

    if (!doc.contains("steps") || !doc["steps"].is_array() || doc["steps"].empty()) {
        r.error("steps", "liste d'étapes non vide attendue");
        throw RecipeError(r.errors);
    }
    std::set<std::string> ids;
    for (std::size_t i = 0; i < doc["steps"].size(); ++i) {
        const json& js = doc["steps"][i];
        const std::string where = "steps[" + std::to_string(i) + "].";
        if (!js.is_object()) {
            r.error("steps[" + std::to_string(i) + "]", "objet attendu");
            continue;
        }
        Step s;
        s.id = r.text(js, "id", where);
        s.label = r.text(js, "label", where);
        if (!s.id.empty() && !ids.insert(s.id).second) r.error(where + "id", "identifiant « " + s.id + " » en double");

        const std::string typeName = r.text(js, "type", where);
        const auto type = parseType(typeName);
        if (!type) {
            if (!typeName.empty()) r.error(where + "type", "type inconnu « " + typeName + " »");
            continue;
        }
        s.type = *type;
        const auto power = r.integer(js, "power", where, 0, kMaxPower);
        s.targetTempC = r.number(js, "target_temp_c", where, 20, 250);
        if (auto h = r.number(js, "hysteresis_c", where, 0.5, 20)) s.hysteresisC = *h;
        if (auto d = r.integer(js, "duration_s", where, 1, 6 * 3600)) s.duration = Seconds(*d);
        if (auto t = r.integer(js, "timeout_s", where, 1, 6 * 3600)) s.timeout = Seconds(*t);
        if (js.contains("prompt")) s.prompt = r.text(js, "prompt", where);

        const char* tn = toString(s.type);
        r.require(js.contains("power"), where, "power", tn);
        s.power = power.value_or(0);
        switch (s.type) {
            case StepType::HeatUntil:
                r.require(js.contains("target_temp_c"), where, "target_temp_c", tn);
                r.require(js.contains("timeout_s"), where, "timeout_s", tn);
                if (power && *power == 0) r.error(where + "power", "une montée en température exige une puissance > 0");
                break;
            case StepType::Hold:
                r.require(js.contains("duration_s"), where, "duration_s", tn);
                break;
            case StepType::Regulate:
                r.require(js.contains("target_temp_c"), where, "target_temp_c", tn);
                r.require(js.contains("duration_s"), where, "duration_s", tn);
                if (power && *power == 0) r.error(where + "power", "la régulation exige une puissance maximale > 0");
                break;
            case StepType::WaitUser:
                r.require(js.contains("prompt"), where, "prompt", tn);
                break;
        }
        recipe.steps.push_back(std::move(s));
    }
    if (!r.errors.empty()) throw RecipeError(r.errors);
    return recipe;
}

Recipe RecipeLoader::fromFile(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw RecipeError({"fichier introuvable : " + path});
    std::ostringstream buf;
    buf << in.rdbuf();
    return fromString(buf.str());
}

}  // namespace gc
