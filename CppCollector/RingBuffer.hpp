#pragma once
#include <array>
#include <mutex>
#include <optional>
#include <cstddef>

template <typename T, std::size_t Capacity>
class RingBuffer {
private:
    std::array<T, Capacity> buffer{};
    std::size_t head = 0;
    std::size_t tail = 0;
    std::size_t count = 0;
    mutable std::mutex mtx;

public:
    void push(const T& item) {
        std::lock_guard<std::mutex> lock(mtx);
        buffer[head] = item;
        head = (head + 1) % Capacity;
        if (count == Capacity) {
            tail = (tail + 1) % Capacity; // Overwrite oldest sample if network stalls
        }
        else {
            ++count;
        }
    }

    std::optional<T> pop() {
        std::lock_guard<std::mutex> lock(mtx);
        if (count == 0) {
            return std::nullopt;
        }
        T item = buffer[tail];
        tail = (tail + 1) % Capacity;
        --count;
        return item;
    }

    std::size_t size() const {
        std::lock_guard<std::mutex> lock(mtx);
        return count;
    }
};
