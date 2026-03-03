#pragma once

#include <cstdint>
#include <cstring>
#include <atomic>

#if defined(__GNUC__) || defined(__clang__)
  #define LOB_LIKELY(x)   __builtin_expect(!!(x), 1)
  #define LOB_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
  #define LOB_LIKELY(x)   (x)
  #define LOB_UNLIKELY(x) (x)
#endif

enum class OrderSide : uint8_t {
    BID = 0,
    ASK = 1
};

enum class OrderType : uint8_t {
    LIMIT  = 0,
    MARKET = 1
};

enum class OrderStatus : uint8_t {
    OPEN      = 0,
    PARTIAL   = 1,
    FILLED    = 2,
    CANCELLED = 3
};

class PriceLevel;

struct alignas(64) Order {
    uint64_t    order_id;
    double      price;
    PriceLevel* level;
    Order*      prev;
    Order*      next;
    uint32_t    quantity;
    uint32_t    remaining_qty;
    uint64_t    timestamp;
    OrderSide   side;
    OrderType   type;
    OrderStatus status;
    char        symbol[5];

    Order() noexcept
        : order_id(0), price(0.0), level(nullptr),
          prev(nullptr), next(nullptr),
          quantity(0), remaining_qty(0), timestamp(0),
          side(OrderSide::BID), type(OrderType::LIMIT),
          status(OrderStatus::OPEN)
    {
        symbol[0] = '\0';
    }

    inline void set_symbol(const char* sym) noexcept {
        std::memset(symbol, 0, sizeof(symbol));
        if (sym) {
            for (size_t i = 0; i < sizeof(symbol) - 1 && sym[i] != '\0'; ++i) {
                symbol[i] = sym[i];
            }
        }
    }

    [[nodiscard]] inline bool is_filled() const noexcept {
        return remaining_qty == 0;
    }

    [[nodiscard]] inline bool is_active() const noexcept {
        return status == OrderStatus::OPEN || status == OrderStatus::PARTIAL;
    }
};

static_assert(sizeof(Order) == 64, "Order must be exactly 64 bytes (1 cache line)");
static_assert(alignof(Order) == 64, "Order must be 64-byte aligned");

struct Trade {
    uint64_t trade_id;
    uint64_t maker_id;
    uint64_t taker_id;
    double   price;
    uint32_t quantity;
    uint32_t _pad;
    uint64_t timestamp;

    Trade() noexcept
        : trade_id(0), maker_id(0), taker_id(0),
          price(0.0), quantity(0), _pad(0), timestamp(0) {}

    Trade(uint64_t tid, uint64_t mid, uint64_t tkid,
          double p, uint32_t q, uint64_t ts) noexcept
        : trade_id(tid), maker_id(mid), taker_id(tkid),
          price(p), quantity(q), _pad(0), timestamp(ts) {}
};

static_assert(sizeof(Trade) == 48, "Trade should be 48 bytes");