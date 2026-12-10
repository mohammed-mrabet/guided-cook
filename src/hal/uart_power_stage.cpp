#include "gc/hal/uart_power_stage.hpp"

#include <chrono>

namespace gc {

UartPowerStage::UartPowerStage(ISerialPort& port, Millis timeout, int retries)
    : port_(port), timeout_(timeout), retries_(retries) {}

std::optional<protocol::Frame> UartPowerStage::transact(const protocol::Frame& request, std::uint8_t expected) {
    for (int attempt = 0; attempt <= retries_; ++attempt) {
        if (!port_.write(protocol::encode(request))) continue;
        const auto deadline = std::chrono::steady_clock::now() + timeout_;
        while (std::chrono::steady_clock::now() < deadline) {
            const auto left = std::chrono::duration_cast<Millis>(deadline - std::chrono::steady_clock::now());
            const auto byte = port_.readByte(left > Millis(0) ? left : Millis(0));
            if (!byte) break;
            if (auto frame = decoder_.feed(*byte); frame && frame->command == expected) return frame;
        }
    }
    return std::nullopt;
}

bool UartPowerStage::setPower(int zone, int level) {
    const auto reply = transact(protocol::makeSetPower(zone, level), protocol::Ack);
    return reply && reply->payload.size() == 2 && reply->payload[0] == zone && reply->payload[1] == level;
}

std::optional<ZoneStatus> UartPowerStage::readStatus(int zone) {
    const auto reply = transact(protocol::makeGetStatus(zone), protocol::Status);
    if (!reply) return std::nullopt;
    return protocol::parseStatus(*reply, zone);
}

}  // namespace gc
