#pragma once
// Protocole série entre le contrôleur et la carte de puissance (UART).
//
//   | 0xA5 | commande | longueur | données (0..16 octets) | CRC-8 |
//
// CRC-8 (polynôme 0x07, init 0x00) calculé sur commande, longueur et données.
//   0x01 SET_POWER  [zone, niveau]            -> 0x81 ACK    [zone, niveau]
//   0x02 GET_STATUS [zone]                    -> 0x82 STATUS [zone, temp (int16, 1/10 °C, big-endian), drapeaux]
//   drapeaux : bit 0 casserole présente, bit 1 surchauffe
// Le décodeur lit un flux octet par octet et se resynchronise après une trame corrompue.
#include <cstdint>
#include <optional>
#include <vector>

#include "gc/hal/power_stage.hpp"

namespace gc::protocol {

constexpr std::uint8_t kStart = 0xA5;
constexpr std::size_t kMaxPayload = 16;

enum Command : std::uint8_t {
    SetPower = 0x01,
    GetStatus = 0x02,
    Ack = 0x81,
    Status = 0x82,
};

struct Frame {
    std::uint8_t command = 0;
    std::vector<std::uint8_t> payload;
    bool operator==(const Frame& o) const { return command == o.command && payload == o.payload; }
};

std::uint8_t crc8(const std::uint8_t* data, std::size_t size);
std::vector<std::uint8_t> encode(const Frame& frame);

Frame makeSetPower(int zone, int level);
Frame makeGetStatus(int zone);
Frame makeAck(int zone, int level);
Frame makeStatus(int zone, const ZoneStatus& status);
std::optional<ZoneStatus> parseStatus(const Frame& frame, int expectedZone);

class FrameDecoder {
public:
    // Ajoute un octet ; renvoie une trame quand elle est complète et valide.
    std::optional<Frame> feed(std::uint8_t byte);
    std::size_t crcErrors() const { return crcErrors_; }

private:
    enum class State { Start, Command, Length, Payload, Crc } state_ = State::Start;
    Frame current_;
    std::size_t expected_ = 0;
    std::size_t crcErrors_ = 0;
};

}  // namespace gc::protocol
