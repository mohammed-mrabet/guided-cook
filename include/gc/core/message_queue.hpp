#pragma once
// File de messages thread-safe : le fil qui lit les commandes de l'utilisateur
// y dépose les commandes, la boucle de contrôle les consomme sans jamais bloquer.
#include <deque>
#include <mutex>
#include <optional>

namespace gc {

template <typename T>
class MessageQueue {
public:
    void push(T value) {
        std::lock_guard<std::mutex> lock(mutex_);
        items_.push_back(std::move(value));
    }

    std::optional<T> tryPop() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (items_.empty()) return std::nullopt;
        T value = std::move(items_.front());
        items_.pop_front();
        return value;
    }

private:
    std::mutex mutex_;
    std::deque<T> items_;
};

}  // namespace gc
