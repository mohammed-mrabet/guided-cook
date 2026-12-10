#pragma once
// Carte de puissance pilotée en UART (protocole de gc/hal/protocol.hpp) :
// chaque requête attend sa réponse avec un délai, et est retentée une fois.
#include "gc/hal/power_stage.hpp"
#include "gc/hal/protocol.hpp"
#include "gc/hal/serial_port.hpp"

namespace gc {

class UartPowerStage final : public IPowerStage {
public:
    explicit UartPowerStage(ISerialPort& port, Millis timeout = Millis(100), int retries = 1);
    bool setPower(int zone, int level) override;
    std::optional<ZoneStatus> readStatus(int zone) override;
    std::size_t crcErrors() const { return decoder_.crcErrors(); }

private:
    std::optional<protocol::Frame> transact(const protocol::Frame& request, std::uint8_t expected);
    ISerialPort& port_;
    Millis timeout_;
    int retries_;
    protocol::FrameDecoder decoder_;
};

}  // namespace gc
