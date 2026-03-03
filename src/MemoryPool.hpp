#pragma once

#include "Order.hpp"
#include <cstdlib>
#include <cstdint>
#include <new>
#include <stdexcept>
#include <cassert>

#ifdef _WIN32
#include <malloc.h>
#endif

namespace detail {

inline void* aligned_alloc_impl(size_t alignment, size_t size) noexcept {
#ifdef _WIN32
    return _aligned_malloc(size, alignment);
#else
    size_t aligned_size = (size + alignment - 1) & ~(alignment - 1);
    return std::aligned_alloc(alignment, aligned_size);
#endif
}

inline void aligned_free_impl(void* ptr) noexcept {
#ifdef _WIN32
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
}

}

class MemoryPool {
public:
    static constexpr size_t DEFAULT_CAPACITY = 1'000'000;

    explicit MemoryPool(size_t capacity = DEFAULT_CAPACITY)
        : capacity_(capacity), allocated_(0), free_head_(nullptr), slab_(nullptr)
    {
        size_t total_bytes = capacity_ * sizeof(Order);
        slab_ = static_cast<Order*>(detail::aligned_alloc_impl(alignof(Order), total_bytes));

        if (!slab_) {
            throw std::bad_alloc();
        }

        free_head_ = nullptr;
        for (size_t i = capacity_; i > 0; --i) {
            FreeNode* node = reinterpret_cast<FreeNode*>(&slab_[i - 1]);
            node->next = free_head_;
            free_head_ = node;
        }
    }

    ~MemoryPool() {
        if (slab_) {
            detail::aligned_free_impl(slab_);
            slab_ = nullptr;
        }
    }

    MemoryPool(const MemoryPool&) = delete;
    MemoryPool& operator=(const MemoryPool&) = delete;
    MemoryPool(MemoryPool&&) = delete;
    MemoryPool& operator=(MemoryPool&&) = delete;

    [[nodiscard]] inline Order* pool_alloc() noexcept {
        if (LOB_UNLIKELY(free_head_ == nullptr)) {
            Order* fallback = static_cast<Order*>(
                detail::aligned_alloc_impl(alignof(Order), sizeof(Order)));
            if (fallback) {
                new (fallback) Order();
            }
            return fallback;
        }

        FreeNode* node = free_head_;
        free_head_ = node->next;
        ++allocated_;

        Order* order = reinterpret_cast<Order*>(node);
        new (order) Order();
        return order;
    }

    inline void pool_free(Order* order) noexcept {
        if (LOB_UNLIKELY(order == nullptr)) return;

        if (LOB_LIKELY(owns(order))) {
            FreeNode* node = reinterpret_cast<FreeNode*>(order);
            node->next = free_head_;
            free_head_ = node;
            --allocated_;
        } else {
            detail::aligned_free_impl(order);
        }
    }

    [[nodiscard]] inline size_t capacity() const noexcept { return capacity_; }
    [[nodiscard]] inline size_t allocated() const noexcept { return allocated_; }
    [[nodiscard]] inline size_t available() const noexcept { return capacity_ - allocated_; }

    [[nodiscard]] inline bool owns(const Order* order) const noexcept {
        return order >= slab_ && order < (slab_ + capacity_);
    }

private:
    struct FreeNode {
        FreeNode* next;
    };

    size_t    capacity_;
    size_t    allocated_;
    FreeNode* free_head_;
    Order*    slab_;
};

class ThreadLocalPool {
public:
    static constexpr size_t PER_THREAD_CAPACITY = 250'000;

    static Order* alloc() noexcept {
        return get_pool().pool_alloc();
    }

    static void free(Order* order) noexcept {
        get_pool().pool_free(order);
    }

private:
    static MemoryPool& get_pool() {
        thread_local MemoryPool pool(PER_THREAD_CAPACITY);
        return pool;
    }
};