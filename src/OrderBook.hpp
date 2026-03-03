#pragma once

#include "Order.hpp"
#include "PriceLevel.hpp"
#include "FlatOrderMap.hpp"

#include <map>
#include <vector>
#include <cstdint>
#include <limits>
#include <iostream>
#include <iomanip>
#include <cstdio>

class OrderBook {
public:
    using BidMap = std::map<double, PriceLevel, std::greater<double>>;
    using AskMap = std::map<double, PriceLevel, std::less<double>>;

    OrderBook() = default;

    void add_order(Order* order);
    bool cancel_order(uint64_t order_id);
    bool modify_order(uint64_t order_id, uint32_t new_qty);

    [[nodiscard]] double best_bid() const;
    [[nodiscard]] double best_ask() const;
    [[nodiscard]] double spread() const;

    [[nodiscard]] std::vector<PriceLevelSnapshot> get_depth(int levels) const;
    void print_depth(int levels) const;

    [[nodiscard]] inline BidMap& bids() noexcept { return bids_; }
    [[nodiscard]] inline AskMap& asks() noexcept { return asks_; }
    [[nodiscard]] inline const BidMap& bids() const noexcept { return bids_; }
    [[nodiscard]] inline const AskMap& asks() const noexcept { return asks_; }
    [[nodiscard]] inline FlatOrderMap& orders() noexcept { return orders_; }
    [[nodiscard]] inline const FlatOrderMap& orders() const noexcept { return orders_; }

    [[nodiscard]] inline size_t order_count() const noexcept { return orders_.size(); }
    [[nodiscard]] inline bool empty() const noexcept { return orders_.empty(); }

    void remove_order(Order* order);

private:
    void cleanup_level(OrderSide side, double price);

    BidMap        bids_;
    AskMap        asks_;
    FlatOrderMap  orders_;
};
