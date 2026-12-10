#include "gc/hal/serial_port.hpp"

#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <stdexcept>

namespace gc {

namespace {

speed_t toSpeed(int baud) {
    switch (baud) {
        case 9600: return B9600;
        case 19200: return B19200;
        case 38400: return B38400;
        case 57600: return B57600;
        case 115200: return B115200;
        default: throw std::invalid_argument("débit non pris en charge : " + std::to_string(baud));
    }
}

void makeRaw(int fd, std::optional<speed_t> speed) {
    termios tio{};
    if (tcgetattr(fd, &tio) != 0) throw std::runtime_error(std::string("tcgetattr : ") + std::strerror(errno));
    cfmakeraw(&tio);
    tio.c_cflag |= (CLOCAL | CREAD);
    tio.c_cc[VMIN] = 0;
    tio.c_cc[VTIME] = 0;
    if (speed) {
        cfsetispeed(&tio, *speed);
        cfsetospeed(&tio, *speed);
    }
    if (tcsetattr(fd, TCSANOW, &tio) != 0) throw std::runtime_error(std::string("tcsetattr : ") + std::strerror(errno));
}

}  // namespace

PosixSerialPort PosixSerialPort::open(const std::string& device, int baud) {
    const int fd = ::open(device.c_str(), O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (fd < 0) throw std::runtime_error("ouverture de " + device + " impossible : " + std::strerror(errno));
    try {
        makeRaw(fd, toSpeed(baud));
    } catch (...) {
        ::close(fd);
        throw;
    }
    return PosixSerialPort(fd);
}

PosixSerialPort PosixSerialPort::adopt(int fd) {
    makeRaw(fd, std::nullopt);
    return PosixSerialPort(fd);
}

PosixSerialPort::PosixSerialPort(PosixSerialPort&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }

PosixSerialPort::~PosixSerialPort() {
    if (fd_ >= 0) ::close(fd_);
}

bool PosixSerialPort::write(const std::vector<std::uint8_t>& bytes) {
    std::size_t sent = 0;
    while (sent < bytes.size()) {
        const ssize_t n = ::write(fd_, bytes.data() + sent, bytes.size() - sent);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

std::optional<std::uint8_t> PosixSerialPort::readByte(Millis timeout) {
    pollfd p{fd_, POLLIN, 0};
    const int r = ::poll(&p, 1, static_cast<int>(timeout.count()));
    if (r <= 0 || !(p.revents & POLLIN)) return std::nullopt;
    std::uint8_t byte = 0;
    if (::read(fd_, &byte, 1) != 1) return std::nullopt;
    return byte;
}

PtyPair PtyPair::create() {
    PtyPair pair;
    if (openpty(&pair.controller, &pair.device, nullptr, nullptr, nullptr) != 0) {
        throw std::runtime_error(std::string("openpty : ") + std::strerror(errno));
    }
    return pair;
}

}  // namespace gc
