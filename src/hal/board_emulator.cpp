#include "gc/hal/board_emulator.hpp"

#include "gc/hal/protocol.hpp"

namespace gc {

UartBoardEmulator::UartBoardEmulator(ISerialPort& port, IPowerStage& model) : port_(port), model_(model) {}

UartBoardEmulator::~UartBoardEmulator() { stop(); }

void UartBoardEmulator::start() {
    if (running_.exchange(true)) return;
    thread_ = std::thread([this] { run(); });
}

void UartBoardEmulator::stop() {
    running_ = false;
    if (thread_.joinable()) thread_.join();
}

void UartBoardEmulator::run() {
    protocol::FrameDecoder decoder;
    while (running_) {
        const auto byte = port_.readByte(Millis(20));
        if (!byte) continue;
        const auto frame = decoder.feed(*byte);
        if (!frame || frame->payload.empty()) continue;
        const int zone = frame->payload[0];
        std::optional<protocol::Frame> reply;
        if (frame->command == protocol::SetPower && frame->payload.size() == 2) {
            if (model_.setPower(zone, frame->payload[1])) reply = protocol::makeAck(zone, frame->payload[1]);
        } else if (frame->command == protocol::GetStatus) {
            if (auto st = model_.readStatus(zone)) reply = protocol::makeStatus(zone, *st);
        }
        if (!reply) continue;
        auto bytes = protocol::encode(*reply);
        if (corrupt_) bytes.back() ^= 0xFF;
        port_.write(bytes);
    }
}

}  // namespace gc
