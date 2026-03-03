#pragma once

#include "Order.hpp"
#include "OrderBook.hpp"
#include "MemoryPool.hpp"

#include <vector>
#include <cstdint>

class MatchingEngine {
public:
    explicit MatchingEngine(MemoryPool& pool);

    [[nodiscard]] std::vector<Trade> process_order(Order* incoming);

    [[nodiscard]] inline OrderBook& book() noexcept { return book_; }
    [[nodiscard]] inline const OrderBook& book() const noexcept { return book_; }
    [[nodiscard]] inline uint64_t trade_count() const noexcept { return next_trade_id_ - 1; }

    bool cancel_order(uint64_t order_id);
    bool modify_order(uint64_t order_id, uint32_t new_qty);

    [[nodiscard]] inline MemoryPool& pool() noexcept { return pool_; }

private:
    [[nodiscard]] std::vector<Trade> match_limit(Order* order);
    [[nodiscard]] std::vector<Trade> match_market(Order* order);

    inline Trade make_trade(uint64_t maker_id, uint64_t taker_id,
                            double price, uint32_t qty, uint64_t timestamp) noexcept {
        return Trade(next_trade_id_++, maker_id, taker_id, price, qty, timestamp);
    }

    OrderBook   book_;
    MemoryPool& pool_;
    uint64_t    next_trade_id_;
};
