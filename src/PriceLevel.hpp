#pragma once

#include "Order.hpp"
#include <cstdint>

struct PriceLevelSnapshot {
    double   price;
    uint32_t total_quantity;
    uint32_t order_count;
};

class PriceLevel {
public:
    PriceLevel() noexcept
        : price_(0.0), total_quantity_(0), order_count_(0),
          head_(nullptr), tail_(nullptr) {}

    explicit PriceLevel(double price) noexcept
        : price_(price), total_quantity_(0), order_count_(0),
          head_(nullptr), tail_(nullptr) {}

    inline void push_back(Order* order) noexcept {
        order->prev = tail_;
        order->next = nullptr;
        order->level = this;

        if (LOB_LIKELY(tail_ != nullptr)) {
            tail_->next = order;
        } else {
            head_ = order;
        }
        tail_ = order;

        total_quantity_ += order->remaining_qty;
        ++order_count_;
    }

    [[nodiscard]] inline Order* pop_front() noexcept {
        if (LOB_UNLIKELY(head_ == nullptr)) return nullptr;

        Order* order = head_;
        head_ = order->next;

        if (LOB_LIKELY(head_ != nullptr)) {
            head_->prev = nullptr;
        } else {
            tail_ = nullptr;
        }

        order->prev = nullptr;
        order->next = nullptr;
        order->level = nullptr;

        total_quantity_ -= order->remaining_qty;
        --order_count_;

        return order;
    }

    inline void remove(Order* order) noexcept {
        if (LOB_UNLIKELY(order == nullptr)) return;

        if (order->prev) {
            order->prev->next = order->next;
        } else {
            head_ = order->next;
        }

        if (order->next) {
            order->next->prev = order->prev;
        } else {
            tail_ = order->prev;
        }

        total_quantity_ -= order->remaining_qty;
        --order_count_;

        order->prev = nullptr;
        order->next = nullptr;
        order->level = nullptr;
    }

    inline void lazy_remove(Order* order) noexcept {
        if (LOB_UNLIKELY(order == nullptr)) return;
        total_quantity_ -= order->remaining_qty;
        --order_count_;
    }

    inline void update_quantity(int32_t delta) noexcept {
        total_quantity_ = static_cast<uint32_t>(
            static_cast<int64_t>(total_quantity_) + delta);
    }

    [[nodiscard]] inline Order* front() const noexcept { return head_; }
    [[nodiscard]] inline Order* back() const noexcept { return tail_; }
    [[nodiscard]] inline double price() const noexcept { return price_; }
    [[nodiscard]] inline uint32_t total_quantity() const noexcept { return total_quantity_; }
    [[nodiscard]] inline uint32_t order_count() const noexcept { return order_count_; }
    [[nodiscard]] inline bool empty() const noexcept { return order_count_ == 0; }
    [[nodiscard]] inline bool list_empty() const noexcept { return head_ == nullptr; }

    inline Order* skip_cancelled_front() noexcept {
        while (head_ != nullptr && head_->status == OrderStatus::CANCELLED) {
            Order* dead = head_;
            head_ = dead->next;
            if (head_) head_->prev = nullptr;
            else tail_ = nullptr;
            dead->prev = nullptr;
            dead->next = nullptr;
            dead->level = nullptr;
        }
        return head_;
    }

    [[nodiscard]] inline PriceLevelSnapshot snapshot() const noexcept {
        return { price_, total_quantity_, order_count_ };
    }

private:
    double   price_;
    uint32_t total_quantity_;
    uint32_t order_count_;
    Order*   head_;
    Order*   tail_;
};

static_assert(sizeof(PriceLevel) == 32, "PriceLevel should be 32 bytes");