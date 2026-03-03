#pragma once

#include <cstdint>
#include <cstring>

#ifdef _WIN32
#include <malloc.h>
#endif

struct Order;

class FlatOrderMap {
public:
    explicit FlatOrderMap(size_t initial_capacity = 1u << 20) noexcept {
        capacity_ = initial_capacity;
        size_ = 0;

        size_t bytes = capacity_ * sizeof(Order*);
#ifdef _WIN32
        entries_ = static_cast<Order**>(_aligned_malloc(bytes, 64));
#else
        entries_ = static_cast<Order**>(std::aligned_alloc(64, bytes));
#endif
        std::memset(entries_, 0, bytes);
    }

    ~FlatOrderMap() {
        if (entries_) {
#ifdef _WIN32
            _aligned_free(entries_);
#else
            std::free(entries_);
#endif
        }
    }

    FlatOrderMap(const FlatOrderMap&) = delete;
    FlatOrderMap& operator=(const FlatOrderMap&) = delete;

    inline void insert(uint64_t key, Order* value) noexcept {
        if (key >= capacity_) {
            grow(key + 1);
        }
        if (entries_[key] == nullptr) ++size_;
        entries_[key] = value;
    }

    [[nodiscard]] inline Order* find(uint64_t key) const noexcept {
        if (key >= capacity_) return nullptr;
        return entries_[key];
    }

    inline bool erase(uint64_t key) noexcept {
        if (key >= capacity_ || entries_[key] == nullptr) return false;
        entries_[key] = nullptr;
        --size_;
        return true;
    }

    [[nodiscard]] inline size_t size() const noexcept { return size_; }
    [[nodiscard]] inline bool empty() const noexcept { return size_ == 0; }

    void reserve(size_t n) {
        if (n > capacity_) grow(n);
    }

private:
    void grow(size_t new_capacity) {
        size_t new_cap = capacity_;
        while (new_cap < new_capacity) new_cap <<= 1;

        size_t bytes = new_cap * sizeof(Order*);
        Order** new_entries;
#ifdef _WIN32
        new_entries = static_cast<Order**>(_aligned_malloc(bytes, 64));
#else
        new_entries = static_cast<Order**>(std::aligned_alloc(64, bytes));
#endif
        std::memset(new_entries, 0, bytes);

        if (entries_) {
            std::memcpy(new_entries, entries_, capacity_ * sizeof(Order*));
#ifdef _WIN32
            _aligned_free(entries_);
#else
            std::free(entries_);
#endif
        }

        entries_ = new_entries;
        capacity_ = new_cap;
    }

    Order** entries_;
    size_t  capacity_;
    size_t  size_;
};