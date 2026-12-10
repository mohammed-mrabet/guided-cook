#pragma once
// Carte de puissance sur bus CAN (SocketCAN sous Linux).
//   0x200 + zone  contrôleur -> carte : SET_POWER, données [niveau]
//   0x280 + zone  carte -> contrôleur : STATUS émis toutes les 100 ms,
//                 données [temp (int16, 1/10 °C, big-endian), drapeaux]
// La carte diffuse son état ; un état plus vieux que 500 ms est considéré perdu.
#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "gc/core/clock.hpp"
#include "gc/hal/power_stage.hpp"

namespace gc {

struct CanMessage {
    std::uint32_t id = 0;
    std::uint8_t dlc = 0;
    std::array<std::uint8_t, 8> data{};
};

namespace can {
constexpr std::uint32_t kSetPowerBase = 0x200;
constexpr std::uint32_t kStatusBase = 0x280;
CanMessage encodeSetPower(int zone, int level);
std::optional<std::pair<int, int>> decodeSetPower(const CanMessage& m);  // (zone, niveau)
CanMessage encodeStatus(int zone, const ZoneStatus& s);
std::optional<std::pair<int, ZoneStatus>> decodeStatus(const CanMessage& m);
}  // namespace can

class ICanBus {
public:
    virtual ~ICanBus() = default;
    virtual bool send(const CanMessage& message) = 0;
    virtual std::optional<CanMessage> receive(Millis timeout) = 0;
};

class SocketCanBus final : public ICanBus {
public:
    explicit SocketCanBus(const std::string& interface);
    ~SocketCanBus() override;
    SocketCanBus(const SocketCanBus&) = delete;
    SocketCanBus& operator=(const SocketCanBus&) = delete;
    bool send(const CanMessage& message) override;
    std::optional<CanMessage> receive(Millis timeout) override;
    static bool interfaceExists(const std::string& interface);

private:
    int fd_ = -1;
};

class CanPowerStage final : public IPowerStage {
public:
    CanPowerStage(ICanBus& bus, const IClock& clock, Millis staleAfter = Millis(500));
    bool setPower(int zone, int level) override;
    std::optional<ZoneStatus> readStatus(int zone) override;

private:
    ICanBus& bus_;
    const IClock& clock_;
    Millis staleAfter_;
    std::array<std::optional<std::pair<TimePoint, ZoneStatus>>, 4> latest_{};
};

}  // namespace gc
