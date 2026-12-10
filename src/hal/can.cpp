#include "gc/hal/can.hpp"

#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include "gc/config/recipe.hpp"

namespace gc {

namespace can {

CanMessage encodeSetPower(int zone, int level) {
    CanMessage m;
    m.id = kSetPowerBase + static_cast<std::uint32_t>(zone);
    m.dlc = 1;
    m.data[0] = static_cast<std::uint8_t>(level);
    return m;
}

std::optional<std::pair<int, int>> decodeSetPower(const CanMessage& m) {
    if (m.id < kSetPowerBase || m.id >= kSetPowerBase + kZoneCount || m.dlc != 1 || m.data[0] > kMaxPower) {
        return std::nullopt;
    }
    return std::make_pair(static_cast<int>(m.id - kSetPowerBase), static_cast<int>(m.data[0]));
}

CanMessage encodeStatus(int zone, const ZoneStatus& s) {
    CanMessage m;
    m.id = kStatusBase + static_cast<std::uint32_t>(zone);
    m.dlc = 3;
    const auto raw = static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(s.temperatureC * 10.0)));
    m.data[0] = static_cast<std::uint8_t>(raw >> 8);
    m.data[1] = static_cast<std::uint8_t>(raw & 0xFF);
    m.data[2] = static_cast<std::uint8_t>((s.panPresent ? 0x01 : 0) | (s.overTemperature ? 0x02 : 0));
    return m;
}

std::optional<std::pair<int, ZoneStatus>> decodeStatus(const CanMessage& m) {
    if (m.id < kStatusBase || m.id >= kStatusBase + kZoneCount || m.dlc != 3) return std::nullopt;
    ZoneStatus s;
    s.temperatureC = static_cast<std::int16_t>(static_cast<std::uint16_t>((m.data[0] << 8) | m.data[1])) / 10.0;
    s.panPresent = (m.data[2] & 0x01) != 0;
    s.overTemperature = (m.data[2] & 0x02) != 0;
    return std::make_pair(static_cast<int>(m.id - kStatusBase), s);
}

}  // namespace can

SocketCanBus::SocketCanBus(const std::string& interface) {
    fd_ = ::socket(PF_CAN, SOCK_RAW | SOCK_CLOEXEC, CAN_RAW);
    if (fd_ < 0) throw std::runtime_error(std::string("socket CAN : ") + std::strerror(errno));
    ifreq ifr{};
    std::strncpy(ifr.ifr_name, interface.c_str(), IFNAMSIZ - 1);
    if (::ioctl(fd_, SIOCGIFINDEX, &ifr) < 0) {
        ::close(fd_);
        throw std::runtime_error("interface CAN introuvable : " + interface);
    }
    sockaddr_can addr{};
    addr.can_family = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;
    if (::bind(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        ::close(fd_);
        throw std::runtime_error(std::string("bind CAN : ") + std::strerror(errno));
    }
}

SocketCanBus::~SocketCanBus() {
    if (fd_ >= 0) ::close(fd_);
}

bool SocketCanBus::interfaceExists(const std::string& interface) { return if_nametoindex(interface.c_str()) != 0; }

bool SocketCanBus::send(const CanMessage& m) {
    can_frame f{};
    f.can_id = m.id;
    f.can_dlc = m.dlc;
    std::memcpy(f.data, m.data.data(), m.dlc);
    return ::write(fd_, &f, sizeof(f)) == static_cast<ssize_t>(sizeof(f));
}

std::optional<CanMessage> SocketCanBus::receive(Millis timeout) {
    pollfd p{fd_, POLLIN, 0};
    if (::poll(&p, 1, static_cast<int>(timeout.count())) <= 0) return std::nullopt;
    can_frame f{};
    if (::read(fd_, &f, sizeof(f)) != static_cast<ssize_t>(sizeof(f))) return std::nullopt;
    CanMessage m;
    m.id = f.can_id & CAN_SFF_MASK;
    m.dlc = f.can_dlc;
    std::memcpy(m.data.data(), f.data, f.can_dlc);
    return m;
}

CanPowerStage::CanPowerStage(ICanBus& bus, const IClock& clock, Millis staleAfter)
    : bus_(bus), clock_(clock), staleAfter_(staleAfter) {}

bool CanPowerStage::setPower(int zone, int level) { return bus_.send(can::encodeSetPower(zone, level)); }

std::optional<ZoneStatus> CanPowerStage::readStatus(int zone) {
    // Vide la file de réception et garde le dernier état de chaque zone.
    while (auto m = bus_.receive(Millis(0))) {
        if (auto st = can::decodeStatus(*m)) latest_.at(static_cast<std::size_t>(st->first)) = std::make_pair(clock_.now(), st->second);
    }
    const auto& entry = latest_.at(static_cast<std::size_t>(zone));
    if (!entry || clock_.now() - entry->first > staleAfter_) return std::nullopt;
    return entry->second;
}

}  // namespace gc
