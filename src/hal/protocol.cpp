#include "gc/hal/protocol.hpp"

#include <cmath>

namespace gc::protocol {

std::uint8_t crc8(const std::uint8_t* data, std::size_t size) {
    std::uint8_t crc = 0x00;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc & 0x80) ? static_cast<std::uint8_t>((crc << 1) ^ 0x07)
                                                             : static_cast<std::uint8_t>(crc << 1);
    }
    return crc;
}

std::vector<std::uint8_t> encode(const Frame& frame) {
    std::vector<std::uint8_t> body{frame.command, static_cast<std::uint8_t>(frame.payload.size())};
    body.insert(body.end(), frame.payload.begin(), frame.payload.end());
    std::vector<std::uint8_t> out{kStart};
    out.insert(out.end(), body.begin(), body.end());
    out.push_back(crc8(body.data(), body.size()));
    return out;
}

Frame makeSetPower(int zone, int level) {
    return {SetPower, {static_cast<std::uint8_t>(zone), static_cast<std::uint8_t>(level)}};
}
Frame makeGetStatus(int zone) { return {GetStatus, {static_cast<std::uint8_t>(zone)}}; }
Frame makeAck(int zone, int level) { return {Ack, {static_cast<std::uint8_t>(zone), static_cast<std::uint8_t>(level)}}; }

Frame makeStatus(int zone, const ZoneStatus& s) {
    const auto tenths = static_cast<std::int16_t>(std::lround(s.temperatureC * 10.0));
    const auto raw = static_cast<std::uint16_t>(tenths);
    const std::uint8_t flags = static_cast<std::uint8_t>((s.panPresent ? 0x01 : 0) | (s.overTemperature ? 0x02 : 0));
    return {Status, {static_cast<std::uint8_t>(zone), static_cast<std::uint8_t>(raw >> 8),
                     static_cast<std::uint8_t>(raw & 0xFF), flags}};
}

std::optional<ZoneStatus> parseStatus(const Frame& f, int expectedZone) {
    if (f.command != Status || f.payload.size() != 4 || f.payload[0] != expectedZone) return std::nullopt;
    const auto raw = static_cast<std::uint16_t>((f.payload[1] << 8) | f.payload[2]);
    ZoneStatus s;
    s.temperatureC = static_cast<std::int16_t>(raw) / 10.0;
    s.panPresent = (f.payload[3] & 0x01) != 0;
    s.overTemperature = (f.payload[3] & 0x02) != 0;
    return s;
}

std::optional<Frame> FrameDecoder::feed(std::uint8_t byte) {
    switch (state_) {
        case State::Start:
            if (byte == kStart) state_ = State::Command;
            return std::nullopt;
        case State::Command:
            current_ = Frame{byte, {}};
            state_ = State::Length;
            return std::nullopt;
        case State::Length:
            if (byte > kMaxPayload) {  // longueur impossible : on recherche le prochain début de trame
                state_ = State::Start;
                return std::nullopt;
            }
            expected_ = byte;
            state_ = expected_ == 0 ? State::Crc : State::Payload;
            return std::nullopt;
        case State::Payload:
            current_.payload.push_back(byte);
            if (current_.payload.size() == expected_) state_ = State::Crc;
            return std::nullopt;
        case State::Crc: {
            state_ = State::Start;
            std::vector<std::uint8_t> body{current_.command, static_cast<std::uint8_t>(current_.payload.size())};
            body.insert(body.end(), current_.payload.begin(), current_.payload.end());
            if (crc8(body.data(), body.size()) != byte) {
                ++crcErrors_;
                return std::nullopt;
            }
            return current_;
        }
    }
    return std::nullopt;
}

}  // namespace gc::protocol
