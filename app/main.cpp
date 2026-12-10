// guided_cook : assistant de cuisson guidée en ligne de commande.
//
//   guided_cook --recipe recipes/pates.json                      simulation en temps réel
//   guided_cook --recipe recipes/pates.json --speed 60 --auto    simulation accélérée, validations automatiques
//   guided_cook --recipe recipes/pates.json --backend uart-sim   chaîne UART complète sur pseudo-terminal
//   guided_cook --recipe recipes/pates.json --backend uart:/dev/ttyAMA0
//   guided_cook --recipe recipes/pates.json --backend can:can0
//   guided_cook --check recipes/*.json                           validation des recettes
//
// Commandes au clavier pendant la cuisson : ok, pause, reprise, stop.
#include <atomic>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "gc/config/recipe_loader.hpp"
#include "gc/core/message_queue.hpp"
#include "gc/core/recipe_engine.hpp"
#include "gc/hal/board_emulator.hpp"
#include "gc/hal/can.hpp"
#include "gc/hal/simulated_power_stage.hpp"
#include "gc/hal/uart_power_stage.hpp"

using namespace gc;
using namespace std::chrono_literals;

namespace {

struct Options {
    std::string recipe;
    std::string backend = "sim";
    double speed = 1.0;
    bool autoConfirm = false;
    std::string trace;
    std::vector<std::string> check;
};

[[noreturn]] void usage(const std::string& error = "") {
    if (!error.empty()) std::cerr << "erreur : " << error << "\n\n";
    std::cerr << "usage : guided_cook --recipe FICHIER [--backend sim|uart-sim|uart:PORT|can:INTERFACE]\n"
                 "                    [--speed N] [--auto] [--trace FICHIER.csv]\n"
                 "        guided_cook --check FICHIER...\n";
    std::exit(error.empty() ? 0 : 2);
}

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> std::string {
            if (i + 1 >= argc) usage("valeur manquante après " + a);
            return argv[++i];
        };
        if (a == "--recipe") o.recipe = value();
        else if (a == "--backend") o.backend = value();
        else if (a == "--speed") o.speed = std::stod(value());
        else if (a == "--auto") o.autoConfirm = true;
        else if (a == "--trace") o.trace = value();
        else if (a == "--check") { while (i + 1 < argc && argv[i + 1][0] != '-') o.check.emplace_back(argv[++i]); }
        else if (a == "--help" || a == "-h") usage();
        else usage("option inconnue : " + a);
    }
    if (o.check.empty() && o.recipe.empty()) usage("--recipe est obligatoire");
    if (o.speed < 1.0 || o.speed > 1000.0) usage("--speed doit être entre 1 et 1000");
    const bool simulated = o.backend == "sim" || o.backend == "uart-sim";
    if (!simulated && o.speed != 1.0) usage("--speed n'est possible qu'en simulation");
    return o;
}

int checkRecipes(const std::vector<std::string>& files) {
    int failures = 0;
    for (const auto& f : files) {
        try {
            const Recipe r = RecipeLoader::fromFile(f);
            std::cout << "OK      " << f << " : « " << r.name << " », " << r.steps.size() << " étapes\n";
        } catch (const RecipeError& e) {
            ++failures;
            std::cout << "ERREUR  " << f << " : " << e.what() << "\n";
        }
    }
    return failures == 0 ? 0 : 1;
}

std::string clockText(double seconds) {
    const int s = static_cast<int>(seconds);
    std::ostringstream out;
    out << std::setfill('0') << std::setw(2) << s / 60 << ":" << std::setw(2) << s % 60;
    return out.str();
}

}  // namespace

int main(int argc, char** argv) {
    const Options opt = parse(argc, argv);
    if (!opt.check.empty()) return checkRecipes(opt.check);

    Recipe recipe;
    try {
        recipe = RecipeLoader::fromFile(opt.recipe);
    } catch (const RecipeError& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }

    // Horloge : manuelle en simulation (pour accélérer le temps), monotone sur le matériel.
    const bool simulated = opt.backend == "sim" || opt.backend == "uart-sim";
    ManualClock simClock;
    SteadyClock realClock;
    const IClock& clock = simulated ? static_cast<const IClock&>(simClock) : realClock;

    SimulatedPowerStage simulator;
    std::unique_ptr<PosixSerialPort> boardPort, hostPort;
    std::unique_ptr<UartBoardEmulator> emulator;
    std::unique_ptr<ICanBus> canBus;
    std::unique_ptr<IPowerStage> hardware;
    IPowerStage* stage = &simulator;
    try {
        if (opt.backend == "uart-sim") {
            const PtyPair pty = PtyPair::create();
            boardPort = std::make_unique<PosixSerialPort>(PosixSerialPort::adopt(pty.controller));
            hostPort = std::make_unique<PosixSerialPort>(PosixSerialPort::adopt(pty.device));
            emulator = std::make_unique<UartBoardEmulator>(*boardPort, simulator);
            emulator->start();
            hardware = std::make_unique<UartPowerStage>(*hostPort);
            stage = hardware.get();
        } else if (opt.backend.rfind("uart:", 0) == 0) {
            hostPort = std::make_unique<PosixSerialPort>(PosixSerialPort::open(opt.backend.substr(5)));
            hardware = std::make_unique<UartPowerStage>(*hostPort);
            stage = hardware.get();
        } else if (opt.backend.rfind("can:", 0) == 0) {
            canBus = std::make_unique<SocketCanBus>(opt.backend.substr(4));
            hardware = std::make_unique<CanPowerStage>(*canBus, clock);
            stage = hardware.get();
        } else if (opt.backend != "sim") {
            usage("backend inconnu : " + opt.backend);
        }
    } catch (const std::exception& e) {
        std::cerr << "matériel indisponible : " << e.what() << "\n";
        return 1;
    }

    EventBus bus;
    RecipeEngine engine(*stage, clock, bus);
    std::atomic<bool> promptPending{false};
    bus.subscribe([&](const Event& e) {
        switch (e.type) {
            case EventType::StepStarted: std::cout << "\n▶ " << e.message << "\n"; break;
            case EventType::UserPromptRequested:
                promptPending = true;
                std::cout << "  ❯ " << e.message << (opt.autoConfirm ? "" : "  [tapez ok]") << "\n";
                break;
            case EventType::PowerChanged: std::cout << "  puissance " << static_cast<int>(e.value) << "\n"; break;
            case EventType::Paused: std::cout << "  ⏸ pause : " << e.message << "\n"; break;
            case EventType::Resumed: std::cout << "  ▶ reprise\n"; break;
            case EventType::RecipeFinished: std::cout << "\n✔ « " << e.message << " » est prête.\n"; break;
            case EventType::RecipeAborted: std::cout << "\n✖ arrêt de sécurité : " << e.message << "\n"; break;
            default: break;
        }
    });

    // Fil de lecture du clavier -> file de commandes (la boucle de contrôle ne bloque jamais).
    MessageQueue<std::string> commands;
    std::thread input([&commands] {
        std::string line;
        while (std::getline(std::cin, line)) commands.push(line);
    });
    input.detach();

    std::ofstream trace;
    if (!opt.trace.empty()) {
        trace.open(opt.trace);
        trace << "t_s,etape,etat,puissance,temperature_c\n";
    }

    // Boucle de contrôle à 10 Hz. En simulation accélérée, plusieurs pas de 100 ms
    // simulés sont exécutés par pas réel : le moteur voit toujours un tick de 100 ms.
    const auto period = 100ms;
    const int ticksPerFrame = simulated ? static_cast<int>(opt.speed) : 1;
    const TimePoint t0 = clock.now();
    Millis waitingFor{0};
    Millis nextReport{0};
    auto running = [&] { return engine.state() != EngineState::Finished && engine.state() != EngineState::Aborted; };
    engine.start(recipe);
    while (running()) {
        while (auto cmd = commands.tryPop()) {
            if (*cmd == "ok") engine.confirm();
            else if (*cmd == "pause") engine.pause();
            else if (*cmd == "reprise") engine.resume();
            else if (*cmd == "stop") engine.abort("arrêt demandé par l'utilisateur");
        }
        for (int k = 0; k < ticksPerFrame && running(); ++k) {
            if (opt.autoConfirm && engine.state() == EngineState::WaitingUser) {
                waitingFor += period;
                if (waitingFor >= 5s) {  // l'utilisateur simulé met 5 s à répondre
                    waitingFor = Millis{0};
                    std::cout << "  (validation automatique)\n";
                    engine.confirm();
                }
            }
            engine.tick();
            const Millis elapsed = clock.now() - t0;
            const double t = std::chrono::duration<double>(elapsed).count();
            if (trace.is_open()) {
                const auto idx = engine.currentStepIndex();
                trace << std::fixed << std::setprecision(1) << t << ',' << (idx ? recipe.steps[*idx].id : "") << ','
                      << toString(engine.state()) << ',' << engine.commandedPower() << ','
                      << engine.lastTemperature().value_or(0.0) << '\n';
            }
            if (elapsed >= nextReport && engine.lastTemperature()) {
                nextReport += 60s;
                std::cout << "  " << clockText(t) << "  " << std::fixed << std::setprecision(1)
                          << *engine.lastTemperature() << " °C  puissance " << engine.commandedPower() << "\n";
            }
            if (simulated) {
                simulator.advance(0.1);
                simClock.advance(period);
            }
        }
        std::this_thread::sleep_for(period);
    }
    if (emulator) emulator->stop();
    std::cout << "Durée : " << clockText(std::chrono::duration<double>(clock.now() - t0).count()) << "\n";
    return engine.state() == EngineState::Finished ? 0 : 3;
}
