#pragma once
// Port série. PosixSerialPort configure un vrai UART Linux (termios, mode brut,
// 115 200 bauds) ; PtyPair crée deux pseudo-terminaux reliés, pour tester
// toute la chaîne UART sans matériel.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "gc/core/clock.hpp"

namespace gc {

class ISerialPort {
public:
    virtual ~ISerialPort() = default;
    virtual bool write(const std::vector<std::uint8_t>& bytes) = 0;
    virtual std::optional<std::uint8_t> readByte(Millis timeout) = 0;
};

class PosixSerialPort final : public ISerialPort {
public:
    static PosixSerialPort open(const std::string& device, int baud = 115200);
    static PosixSerialPort adopt(int fd);  // descripteur déjà ouvert (pseudo-terminal)
    PosixSerialPort(PosixSerialPort&& other) noexcept;
    PosixSerialPort& operator=(PosixSerialPort&&) = delete;
    PosixSerialPort(const PosixSerialPort&) = delete;
    ~PosixSerialPort() override;

    bool write(const std::vector<std::uint8_t>& bytes) override;
    std::optional<std::uint8_t> readByte(Millis timeout) override;

private:
    explicit PosixSerialPort(int fd) : fd_(fd) {}
    int fd_ = -1;
};

struct PtyPair {
    int controller = -1;  // côté carte de puissance (émulateur)
    int device = -1;      // côté contrôleur
    static PtyPair create();
};

}  // namespace gc
