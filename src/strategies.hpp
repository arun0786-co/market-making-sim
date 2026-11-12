// Quoting strategies for the market maker.
#pragma once

#include <cmath>

#include "market.hpp"

namespace mm {

// Quotes a fixed distance either side of the mid and ignores inventory.
class FixedSpread : public Strategy {
    double half_;

  public:
    explicit FixedSpread(double half_spread) : half_(half_spread) {}
    StrategyQuotes quote(const View& v) override {
        return {true, true, static_cast<lob::Price>(std::floor(v.mid - half_)), static_cast<lob::Price>(std::ceil(v.mid + half_))};
    }
};

// The same fixed spread, but stops quoting the side that would take inventory past a limit.
// This is the simplest inventory control used in practice.
class FixedSpreadWithLimit : public Strategy {
    double half_;
    long limit_;

  public:
    FixedSpreadWithLimit(double half_spread, long limit) : half_(half_spread), limit_(limit) {}
    StrategyQuotes quote(const View& v) override {
        return {v.inventory < limit_, v.inventory > -limit_, static_cast<lob::Price>(std::floor(v.mid - half_)),
                static_cast<lob::Price>(std::ceil(v.mid + half_))};
    }
};

// Avellaneda-Stoikov: the same spread centred on the reservation price, which moves against
// the inventory. Inventory is counted in lots so that gamma has the same meaning as in the
// model, where each fill is one unit.
class AvellanedaStoikov : public Strategy {
    AsParams p_;
    double half_;
    double lot_;
    double horizon_;

  public:
    // half_spread is passed in so that this strategy and FixedSpread quote the same width and
    // differ only in where the quotes are centred. horizon is the (T - t) used in the skew,
    // in events; a constant horizon gives a stationary rule for a session that does not
    // have to end flat.
    AvellanedaStoikov(const AsParams& p, double half_spread, double lot, double horizon)
        : p_(p), half_(half_spread), lot_(lot), horizon_(horizon) {}

    StrategyQuotes quote(const View& v) override {
        double r = reservation_price(v.mid, static_cast<double>(v.inventory) / lot_, p_, horizon_);
        return {true, true, static_cast<lob::Price>(std::floor(r - half_)), static_cast<lob::Price>(std::ceil(r + half_))};
    }
};

}  // namespace mm
