#include "MatchingEngine.hpp"
#include <algorithm>
#include <cstdio>

MatchingEngine::MatchingEngine(MemoryPool& pool)
    : book_(), pool_(pool), next_trade_id_(1)
{}


std::vector<Trade> MatchingEngine::process_order(Order* incoming) {
    if (LOB_UNLIKELY(incoming == nullptr)) return {};

    if (incoming->type == OrderType::MARKET) {
        return match_market(incoming);
    } else {
        return match_limit(incoming);
    }
}


std::vector<Trade> MatchingEngine::match_limit(Order* incoming) {
    std::vector<Trade> trades;
    trades.reserve(8);

    if (incoming->side == OrderSide::BID) {
        auto& asks = book_.asks();

        while (incoming->remaining_qty > 0 && !asks.empty()) {
            auto best_ask_it = asks.begin();
            PriceLevel& level = best_ask_it->second;

            if (level.empty()) {
                asks.erase(best_ask_it);
                continue;
            }

            double ask_price = best_ask_it->first;
            if (LOB_UNLIKELY(incoming->price < ask_price)) break;

            while (incoming->remaining_qty > 0) {
                Order* resting = level.skip_cancelled_front();
                if (!resting) break;

                uint32_t fill_qty = std::min(incoming->remaining_qty,
                                             resting->remaining_qty);

                trades.push_back(make_trade(
                    resting->order_id, incoming->order_id,
                    ask_price, fill_qty, incoming->timestamp));

                incoming->remaining_qty -= fill_qty;
                resting->remaining_qty -= fill_qty;

                if (incoming->remaining_qty == 0) {
                    incoming->status = OrderStatus::FILLED;
                } else {
                    incoming->status = OrderStatus::PARTIAL;
                }

                if (resting->is_filled()) {
                    resting->status = OrderStatus::FILLED;
                    level.pop_front();
                    book_.orders().erase(resting->order_id);
                    pool_.pool_free(resting);
                } else {
                    resting->status = OrderStatus::PARTIAL;
                    level.update_quantity(-static_cast<int32_t>(fill_qty));
                }
            }

            if (level.list_empty()) {
                asks.erase(best_ask_it);
            }
        }
    } else {
        auto& bids = book_.bids();

        while (incoming->remaining_qty > 0 && !bids.empty()) {
            auto best_bid_it = bids.begin();
            PriceLevel& level = best_bid_it->second;

            if (level.empty()) {
                bids.erase(best_bid_it);
                continue;
            }

            double bid_price = best_bid_it->first;
            if (LOB_UNLIKELY(incoming->price > bid_price)) break;

            while (incoming->remaining_qty > 0) {
                Order* resting = level.skip_cancelled_front();
                if (!resting) break;

                uint32_t fill_qty = std::min(incoming->remaining_qty,
                                             resting->remaining_qty);

                trades.push_back(make_trade(
                    resting->order_id, incoming->order_id,
                    bid_price, fill_qty, incoming->timestamp));

                incoming->remaining_qty -= fill_qty;
                resting->remaining_qty -= fill_qty;

                if (incoming->remaining_qty == 0) {
                    incoming->status = OrderStatus::FILLED;
                } else {
                    incoming->status = OrderStatus::PARTIAL;
                }

                if (resting->is_filled()) {
                    resting->status = OrderStatus::FILLED;
                    level.pop_front();
                    book_.orders().erase(resting->order_id);
                    pool_.pool_free(resting);
                } else {
                    resting->status = OrderStatus::PARTIAL;
                    level.update_quantity(-static_cast<int32_t>(fill_qty));
                }
            }

            if (level.list_empty()) {
                bids.erase(best_bid_it);
            }
        }
    }

    if (incoming->remaining_qty > 0 && incoming->is_active()) {
        if (incoming->status == OrderStatus::PARTIAL ||
            incoming->status == OrderStatus::OPEN) {
            book_.add_order(incoming);
        }
    } else if (incoming->is_filled()) {
        pool_.pool_free(incoming);
    }

    return trades;
}

std::vector<Trade> MatchingEngine::match_market(Order* incoming) {
    std::vector<Trade> trades;
    trades.reserve(16);

    if (incoming->side == OrderSide::BID) {
        auto& asks = book_.asks();

        while (incoming->remaining_qty > 0 && !asks.empty()) {
            auto best_ask_it = asks.begin();
            PriceLevel& level = best_ask_it->second;

            if (level.empty()) {
                asks.erase(best_ask_it);
                continue;
            }

            double ask_price = best_ask_it->first;

            while (incoming->remaining_qty > 0) {
                Order* resting = level.skip_cancelled_front();
                if (!resting) break;

                uint32_t fill_qty = std::min(incoming->remaining_qty,
                                             resting->remaining_qty);

                trades.push_back(make_trade(
                    resting->order_id, incoming->order_id,
                    ask_price, fill_qty, incoming->timestamp));

                incoming->remaining_qty -= fill_qty;
                resting->remaining_qty -= fill_qty;

                if (incoming->remaining_qty == 0) {
                    incoming->status = OrderStatus::FILLED;
                } else {
                    incoming->status = OrderStatus::PARTIAL;
                }

                if (resting->is_filled()) {
                    resting->status = OrderStatus::FILLED;
                    level.pop_front();
                    book_.orders().erase(resting->order_id);
                    pool_.pool_free(resting);
                } else {
                    resting->status = OrderStatus::PARTIAL;
                    level.update_quantity(-static_cast<int32_t>(fill_qty));
                }
            }

            if (level.list_empty()) {
                asks.erase(best_ask_it);
            }
        }
    } else {
        auto& bids = book_.bids();

        while (incoming->remaining_qty > 0 && !bids.empty()) {
            auto best_bid_it = bids.begin();
            PriceLevel& level = best_bid_it->second;

            if (level.empty()) {
                bids.erase(best_bid_it);
                continue;
            }

            double bid_price = best_bid_it->first;

            while (incoming->remaining_qty > 0) {
                Order* resting = level.skip_cancelled_front();
                if (!resting) break;

                uint32_t fill_qty = std::min(incoming->remaining_qty,
                                             resting->remaining_qty);

                trades.push_back(make_trade(
                    resting->order_id, incoming->order_id,
                    bid_price, fill_qty, incoming->timestamp));

                incoming->remaining_qty -= fill_qty;
                resting->remaining_qty -= fill_qty;

                if (incoming->remaining_qty == 0) {
                    incoming->status = OrderStatus::FILLED;
                } else {
                    incoming->status = OrderStatus::PARTIAL;
                }

                if (resting->is_filled()) {
                    resting->status = OrderStatus::FILLED;
                    level.pop_front();
                    book_.orders().erase(resting->order_id);
                    pool_.pool_free(resting);
                } else {
                    resting->status = OrderStatus::PARTIAL;
                    level.update_quantity(-static_cast<int32_t>(fill_qty));
                }
            }

            if (level.list_empty()) {
                bids.erase(best_bid_it);
            }
        }
    }

    if (incoming->remaining_qty > 0) {
        incoming->status = OrderStatus::PARTIAL;
        std::fprintf(stderr,
            "[WARN] Market order %lu partially filled: %u/%u remaining\n",
            static_cast<unsigned long>(incoming->order_id),
            incoming->remaining_qty, incoming->quantity);
    } else {
        incoming->status = OrderStatus::FILLED;
    }

    pool_.pool_free(incoming);
    return trades;
}

bool MatchingEngine::cancel_order(uint64_t order_id) {
    return book_.cancel_order(order_id);
}

bool MatchingEngine::modify_order(uint64_t order_id, uint32_t new_qty) {
    return book_.modify_order(order_id, new_qty);
}
