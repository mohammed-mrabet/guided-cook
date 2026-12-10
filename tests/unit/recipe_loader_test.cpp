#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "gc/config/recipe_loader.hpp"

using namespace gc;
using ::testing::AllOf;
using ::testing::Contains;
using ::testing::HasSubstr;
using ::testing::SizeIs;

namespace {

const char* kValid = R"({
  "id": "pates", "name": "Pâtes", "version": 2, "zone": 1,
  "steps": [
    {"id": "a", "label": "Bouillir", "type": "heat_until", "power": 9, "target_temp_c": 99, "timeout_s": 900},
    {"id": "b", "label": "Ajouter", "type": "wait_user", "power": 9, "prompt": "Ajoutez", "timeout_s": 60},
    {"id": "c", "label": "Cuire", "type": "regulate", "power": 7, "target_temp_c": 97, "hysteresis_c": 1.5, "duration_s": 540},
    {"id": "d", "label": "Repos", "type": "hold", "power": 0, "duration_s": 60}
  ]})";

std::vector<std::string> errorsOf(const std::string& json) {
    try {
        RecipeLoader::fromString(json);
    } catch (const RecipeError& e) {
        return e.errors();
    }
    ADD_FAILURE() << "RecipeError attendue";
    return {};
}

}  // namespace

TEST(RecipeLoader, LitUneRecetteComplete) {
    const Recipe r = RecipeLoader::fromString(kValid);
    EXPECT_EQ(r.id, "pates");
    EXPECT_EQ(r.version, 2);
    EXPECT_EQ(r.zone, 1);
    ASSERT_THAT(r.steps, SizeIs(4));
    EXPECT_EQ(r.steps[0].type, StepType::HeatUntil);
    EXPECT_DOUBLE_EQ(*r.steps[0].targetTempC, 99.0);
    EXPECT_EQ(*r.steps[0].timeout, Seconds(900));
    EXPECT_EQ(r.steps[1].prompt, "Ajoutez");
    EXPECT_DOUBLE_EQ(r.steps[2].hysteresisC, 1.5);
    EXPECT_EQ(*r.steps[3].duration, Seconds(60));
}

TEST(RecipeLoader, RefuseUnJsonIllisible) {
    EXPECT_THAT(errorsOf("{ pas du json"), Contains(HasSubstr("JSON illisible")));
}

TEST(RecipeLoader, ExigeDesEtapes) {
    EXPECT_THAT(errorsOf(R"({"id":"x","name":"X","steps":[]})"), Contains(HasSubstr("steps")));
}

TEST(RecipeLoader, CollecteToutesLesErreursAvecLeurEmplacement) {
    const auto errors = errorsOf(R"({"name": "X", "zone": 7, "steps": [
        {"id": "a", "label": "A", "type": "hold", "power": 12, "duration_s": 10},
        {"id": "a", "label": "B", "type": "fry", "power": 3},
        {"id": "c", "label": "C", "type": "heat_until", "power": 0, "target_temp_c": 90}
    ]})");
    EXPECT_THAT(errors, Contains(HasSubstr("id : champ obligatoire manquant")));
    EXPECT_THAT(errors, Contains(AllOf(HasSubstr("zone"), HasSubstr("hors de l'intervalle"))));
    EXPECT_THAT(errors, Contains(AllOf(HasSubstr("steps[0].power"), HasSubstr("12"))));
    EXPECT_THAT(errors, Contains(AllOf(HasSubstr("steps[1].id"), HasSubstr("en double"))));
    EXPECT_THAT(errors, Contains(HasSubstr("type inconnu « fry »")));
    EXPECT_THAT(errors, Contains(HasSubstr("steps[2].timeout_s : champ obligatoire")));
    EXPECT_THAT(errors, Contains(HasSubstr("steps[2].power : une montée en température exige une puissance > 0")));
}

TEST(RecipeLoader, ChampsObligatoiresSelonLeType) {
    EXPECT_THAT(errorsOf(R"({"id":"x","name":"X","steps":[{"id":"a","label":"A","type":"regulate","power":5}]})"),
                AllOf(Contains(HasSubstr("target_temp_c")), Contains(HasSubstr("duration_s"))));
    EXPECT_THAT(errorsOf(R"({"id":"x","name":"X","steps":[{"id":"a","label":"A","type":"wait_user","power":0}]})"),
                Contains(HasSubstr("prompt")));
}

TEST(RecipeLoader, RefuseLesTypesIncorrects) {
    EXPECT_THAT(errorsOf(R"({"id":"x","name":"X","steps":[{"id":"a","label":"A","type":"hold","power":"fort","duration_s":1.5}]})"),
                AllOf(Contains(HasSubstr("power : entier attendu")), Contains(HasSubstr("duration_s : entier attendu"))));
}

TEST(RecipeLoader, FichierIntrouvable) {
    EXPECT_THROW(RecipeLoader::fromFile("/nexiste/pas.json"), RecipeError);
}

class RecettesLivrees : public ::testing::TestWithParam<const char*> {};

TEST_P(RecettesLivrees, SontValides) {
    const Recipe r = RecipeLoader::fromFile(std::string(GC_RECIPES_DIR) + "/" + GetParam());
    EXPECT_FALSE(r.steps.empty());
}

INSTANTIATE_TEST_SUITE_P(Recettes, RecettesLivrees, ::testing::Values("pates.json", "riz.json", "sauce_tomate.json"));
