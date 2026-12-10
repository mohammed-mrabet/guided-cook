"""Test de mutation manuel : introduit une erreur à la fois dans le code, recompile,
et vérifie que la suite de tests échoue. Un mutant « SURVIVANT » révèle un test manquant.

Usage (après une première compilation dans ./build) : python3 tools/mutation_test.py
"""
import shutil
import subprocess
import sys
mutants = [
 ("src/core/recipe_engine.cpp", "        command(commanded_, /*force=*/true);\n    }\n}", "        (void)0;\n    }\n}", "keep-alive supprimé"),
 ("src/core/recipe_engine.cpp", "t < *s.targetTempC - s.hysteresisC", "t < *s.targetTempC", "hystérésis basse ignorée"),
 ("src/core/recipe_engine.cpp", "if (state_ == EngineState::Paused || wasPaused) {", "if (state_ == EngineState::Paused || (wasPaused && false)) {", "temps de pause compté"),
 ("src/core/recipe_engine.cpp", "    if (!active()) return;\n    stopPower();\n    state_ = EngineState::Aborted;", "    if (!active()) return;\n    state_ = EngineState::Aborted;", "abandon sans coupure"),
 ("src/hal/protocol.cpp", "^ 0x07)", "^ 0x31)", "polynôme CRC"),
 ("src/hal/protocol.cpp", "s.temperatureC = static_cast<std::int16_t>(raw) / 10.0;", "s.temperatureC = raw / 10.0;", "signe de la température"),
 ("src/hal/simulated_power_stage.cpp", "> *model_.watchdogSeconds) power_[z] = 0;", "> *model_.watchdogSeconds) {}", "chien de garde de la carte"),
 ("src/config/recipe_loader.cpp", "if (!s.id.empty() && !ids.insert(s.id).second)", "if (false && !ids.insert(s.id).second)", "doublon d'identifiant"),
]
survivants = 0
for f, old, new, name in mutants:
    src = open(f).read()
    assert old in src, name
    original = src
    open(f, "w").write(src.replace(old, new, 1))
    b = subprocess.run("cmake --build build", shell=True, capture_output=True, text=True)
    if b.returncode: res = "compilation échouée"
    else:
        t = subprocess.run("./build/gc_tests --gtest_brief=1", shell=True, capture_output=True, text=True)
        n = t.stdout.count("[  FAILED  ]")
        res = f"tué ({n} échecs)" if t.returncode else "SURVIVANT"
        survivants += 0 if t.returncode else 1
    open(f, "w").write(original)
    print(f"{name:32s} {res}")
subprocess.run("cmake --build build", shell=True, capture_output=True)
sys.exit(1 if survivants else 0)
