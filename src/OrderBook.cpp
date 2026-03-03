#include "OrderBook.hpp"
#include <algorithm>


void OrderBook::add_order(Order* order) {
    if (LOB_UNLIKELY(order == nullptr)) return;

    double price = order->price;
    auto side = order->side;

    if (side == OrderSide::BID) {
        auto it = bids_.find(price);
        if (it == bids_.end()) {
            auto [ins_it, _] = bids_.emplace(price, PriceLevel(price));
            it = ins_it;
        }
        it->second.push_back(order);
    } else {
        auto it = asks_.find(price);
        if (it == asks_.end()) {
            auto [ins_it, _] = asks_.emplace(price, PriceLevel(price));
            it = ins_it;
        }
        it->second.push_back(order);
    }

    orders_.insert(order->order_id, order);
}


bool OrderBook::cancel_order(uint64_t order_id) {
    Order* order = orders_.find(order_id);
    if (LOB_UNLIKELY(order == nullptr)) return false;

    if (!order->is_active()) return false;

    PriceLevel* lvl = order->level;
    if (LOB_LIKELY(lvl != nullptr)) {
        lvl->lazy_remove(order);
    }

    order->status = OrderStatus::CANCELLED;
    order->remaining_qty = 0;
    orders_.erase(order_id);
    return true;
}


bool OrderBook::modify_order(uint64_t order_id, uint32_t new_qty) {
    Order* order = orders_.find(order_id);
    if (LOB_UNLIKELY(order == nullptr)) return false;

    if (!order->is_active()) return false;

    if (new_qty >= order->remaining_qty) return false;

    if (new_qty == 0) {
        return cancel_order(order_id);
    }

    int32_t delta = static_cast<int32_t>(new_qty) -
                    static_cast<int32_t>(order->remaining_qty);

    PriceLevel* lvl = order->level;
    if (LOB_LIKELY(lvl != nullptr)) {
        lvl->update_quantity(delta);
    }

    order->remaining_qty = new_qty;
    return true;
}

void OrderBook::remove_order(Order* order) {
    if (LOB_UNLIKELY(order == nullptr)) return;

    orders_.erase(order->order_id);
    cleanup_level(order->side, order->price);
}


void OrderBook::cleanup_level(OrderSide side, double price) {
    if (side == OrderSide::BID) {
        auto it = bids_.find(price);
        if (it != bids_.end() && it->second.empty()) {
            bids_.erase(it);
        }
    } else {
        auto it = asks_.find(price);
        if (it != asks_.end() && it->second.empty()) {
            asks_.erase(it);
        }
    }
}

double OrderBook::best_bid() const {
    for (auto it = bids_.begin(); it != bids_.end(); ++it) {
        if (!it->second.empty()) return it->first;
    }
    return std::numeric_limits<double>::quiet_NaN();
}

double OrderBook::best_ask() const {
    for (auto it = asks_.begin(); it != asks_.end(); ++it) {
        if (!it->second.empty()) return it->first;
    }
    return std::numeric_limits<double>::quiet_NaN();
}

double OrderBook::spread() const {
    double bb = best_bid();
    double ba = best_ask();
    if (LOB_UNLIKELY(bb != bb || ba != ba))
        return std::numeric_limits<double>::quiet_NaN();
    return ba - bb;
}


std::vector<PriceLevelSnapshot> OrderBook::get_depth(int levels) const {
    std::vector<PriceLevelSnapshot> depth;
    depth.reserve(static_cast<size_t>(levels * 2));

    int count = 0;
    for (auto it = bids_.begin(); it != bids_.end() && count < levels; ++it) {
        if (it->second.empty()) continue;
        depth.push_back(it->second.snapshot());
        ++count;
    }

    while (count < levels) {
        depth.push_back({0.0, 0, 0});
        ++count;
    }

    count = 0;
    for (auto it = asks_.begin(); it != asks_.end() && count < levels; ++it) {
        if (it->second.empty()) continue;
        depth.push_back(it->second.snapshot());
        ++count;
    }

    while (count < levels) {
        depth.push_back({0.0, 0, 0});
        ++count;
    }

    return depth;
}

void OrderBook::print_depth(int levels) const {
    std::printf("\n==================================================\n");
    std::printf("               ORDER BOOK DEPTH (L2)              \n");
    std::printf("==================================================\n");
    std::printf("  %-5s  %10s  %10s  %8s\n",
                "SIDE", "PRICE", "QTY", "ORDERS");
    std::printf("--------------------------------------------------\n");

    std::vector<PriceLevelSnapshot> ask_levels;
    int count = 0;
    for (auto it = asks_.begin(); it != asks_.end() && count < levels; ++it) {
        if (it->second.empty()) continue;
        ask_levels.push_back(it->second.snapshot());
        ++count;
    }

    for (int i = static_cast<int>(ask_levels.size()) - 1; i >= 0; --i) {
        const auto& lvl = ask_levels[static_cast<size_t>(i)];
        std::printf("  %-5s  %10.2f  %10u  %8u\n",
                    "ASK", lvl.price, lvl.total_quantity, lvl.order_count);
    }

    std::printf("-------------- SPREAD: %-8.2f -----------------\n",
                spread());

    count = 0;
    for (auto it = bids_.begin(); it != bids_.end() && count < levels; ++it) {
        if (it->second.empty()) continue;
        auto snap = it->second.snapshot();
        std::printf("  %-5s  %10.2f  %10u  %8u\n",
                    "BID", snap.price, snap.total_quantity, snap.order_count);
        ++count;
    }

    std::printf("==================================================\n\n");
}
