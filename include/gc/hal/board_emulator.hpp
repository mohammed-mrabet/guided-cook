#pragma once
// Émulateur de carte de puissance UART : répond au protocole en s'appuyant sur
// un modèle (en général SimulatedPowerStage). Sert aux tests d'intégration et à
// la démonstration sans matériel.
#include <atomic>
#include <thread>

#include "gc/hal/power_stage.hpp"
#include "gc/hal/serial_port.hpp"

namespace gc {

class UartBoardEmulator {
public:
    UartBoardEmulator(ISerialPort& port, IPowerStage& model);
    ~UartBoardEmulator();
    UartBoardEmulator(const UartBoardEmulator&) = delete;
    UartBoardEmulator& operator=(const UartBoardEmulator&) = delete;

    void start();
    void stop();
    void setCorruptReplies(bool corrupt) { corrupt_ = corrupt; }  // injection de fautes : CRC faux

private:
    void run();
    ISerialPort& port_;
    IPowerStage& model_;
    std::atomic<bool> running_{false};
    std::atomic<bool> corrupt_{false};
    std::thread thread_;
};

}  // namespace gc
