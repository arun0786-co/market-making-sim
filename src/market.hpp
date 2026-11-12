// An artificial market running on the real matching engine.
//
// Three kinds of participant send orders to one lob::Book:
//   noise traders     limit orders at random prices near the touch, market orders, and
//                     cancels of their own resting orders (a zero-intelligence market)
//   informed traders  know the fundamental value, which follows a random walk, and send a
//                     market order whenever the book offers a price that is wrong by more
//                     than a threshold. They are why quoting is risky: the market maker's
//                     stale quotes are the ones they pick off.
//   the market maker  one bid and one ask, re-quoted at a fixed interval by a strategy
//
// The market maker is filled only through the engine, with real queue priority: a quote
// joining a level waits behind the orders already there.
#pragma once

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

#include "as_model.hpp"
#include "lob/book.hpp"

namespace mm {

struct MarketConfig {
    double limit_rate = 0.45;      // share of events that are a noise limit order
    double market_rate = 0.05;     // noise market order
    double cancel_rate = 0.40;     // a cancel attempt (see target_depth)
    double informed_rate = 0.10;   // informed trader looks at the book
    int target_depth = 80;         // a cancel attempt succeeds with probability resting / target_depth,
                                   // which is a constant cancel rate per order and keeps the book stationary
    int placement_window = 12;     // noise limit orders land up to this many ticks behind the opposite best
    double value_vol = 0.05;       // standard deviation of the fundamental value per event, in ticks
    double informed_edge = 1.0;    // informed traders act when the mispricing exceeds this many ticks
    lob::Qty lot = 10;             // size of every order
    int requote_every = 20;        // events between market maker updates
    int warmup = 5'000;            // events before the market maker starts
    int events = 200'000;          // events in one session
    lob::Price start = 10'000;
};

struct MmState {
    double cash = 0;
    long inventory = 0;            // in units, not lots
    int fills = 0;
    long volume = 0;
};

// What the strategy sees when it is asked for quotes.
struct View {
    double mid;
    lob::Price best_bid, best_ask;
    long inventory;
    double time_left;              // fraction of the session remaining, 1 -> 0
};

struct StrategyQuotes {
    bool bid_on, ask_on;
    lob::Price bid, ask;
};

class Strategy {
  public:
    virtual ~Strategy() = default;
    virtual StrategyQuotes quote(const View& v) = 0;
};

struct SessionResult {
    double pnl;                    // cash + inventory at the final mid
    double spread_pnl;             // sum over fills of the distance from the mid at the time of the fill
    long final_inventory;
    double mean_abs_inventory;
    long max_abs_inventory;
    int fills;
    double mid_vol;                // standard deviation of mid changes per event, measured in the session
    std::vector<double> mid_path, inventory_path, pnl_path;   // sampled, only if requested
};

class Market {
    static constexpr lob::OrderId kBidId = 1ULL << 60, kAskId = kBidId + 1, kFirstMmOrder = kBidId + 2;

    MarketConfig cfg_;
    lob::Book book_{1 << 16};
    std::mt19937_64 rng_;
    std::vector<lob::OrderId> noise_;   // resting noise orders (may contain ids that have since traded)
    lob::OrderId next_id_ = 1;
    lob::OrderId mm_bid_ = 0, mm_ask_ = 0, next_mm_ = kFirstMmOrder;
    double value_;
    lob::Trades trades_;
    MmState mm_;
    double spread_pnl_ = 0;

    double uniform() { return std::uniform_real_distribution<double>(0.0, 1.0)(rng_); }
    int pick(int n) { return static_cast<int>(rng_() % static_cast<std::uint64_t>(n)); }

    bool touch(lob::Price& bid, lob::Price& ask) const {
        std::uint64_t q;
        return book_.best(lob::Side::Buy, bid, q) && book_.best(lob::Side::Sell, ask, q);
    }

    void account(double mid_before) {
        for (const lob::Trade& t : trades_) {
            if (t.maker != mm_bid_ && t.maker != mm_ask_) continue;
            bool bought = t.maker == mm_bid_;
            double px = static_cast<double>(t.price);
            mm_.cash += bought ? -px * t.qty : px * t.qty;
            mm_.inventory += bought ? static_cast<long>(t.qty) : -static_cast<long>(t.qty);
            mm_.volume += t.qty;
            ++mm_.fills;
            spread_pnl_ += (bought ? mid_before - px : px - mid_before) * t.qty;
        }
        trades_.clear();
    }

    void noise_limit() {
        lob::Price bid, ask;
        lob::Side s = pick(2) ? lob::Side::Buy : lob::Side::Sell;
        lob::Price px;
        if (touch(bid, ask)) {
            // uniformly in the window behind the opposite best: never crosses, sometimes improves the touch
            px = s == lob::Side::Buy ? ask - 1 - pick(cfg_.placement_window) : bid + 1 + pick(cfg_.placement_window);
        } else {
            auto v = static_cast<lob::Price>(std::llround(value_));
            px = s == lob::Side::Buy ? v - 1 - pick(cfg_.placement_window) : v + 1 + pick(cfg_.placement_window);
        }
        lob::OrderId id = next_id_++;
        book_.add_limit(id, s, px, cfg_.lot, trades_);
        noise_.push_back(id);
    }

    void noise_cancel() {
        if (uniform() * cfg_.target_depth > static_cast<double>(book_.size())) return;
        // a few tries, because the list also holds ids that have already traded
        for (int tries = 0; tries < 4 && !noise_.empty(); ++tries) {
            auto at = static_cast<std::size_t>(pick(static_cast<int>(noise_.size())));
            lob::OrderId id = noise_[at];
            noise_[at] = noise_.back();
            noise_.pop_back();
            if (book_.cancel(id)) return;
        }
    }

    void informed() {
        lob::Price bid, ask;
        if (!touch(bid, ask)) return;
        if (static_cast<double>(ask) < value_ - cfg_.informed_edge) book_.add_market(next_id_++, lob::Side::Buy, cfg_.lot, trades_);
        else if (static_cast<double>(bid) > value_ + cfg_.informed_edge) book_.add_market(next_id_++, lob::Side::Sell, cfg_.lot, trades_);
    }

    void requote(Strategy& strat, double time_left) {
        if (mm_bid_) book_.cancel(mm_bid_);
        if (mm_ask_) book_.cancel(mm_ask_);
        mm_bid_ = mm_ask_ = 0;
        lob::Price bid, ask;
        if (!touch(bid, ask)) return;
        View v{0.5 * static_cast<double>(bid + ask), bid, ask, mm_.inventory, time_left};
        StrategyQuotes q = strat.quote(v);
        // a market maker only provides liquidity here: quotes that would cross are pulled back to the touch
        q.bid = std::min(q.bid, ask - 1);
        q.ask = std::max(q.ask, bid + 1);
        if (q.bid_on) { mm_bid_ = next_mm_++; book_.add_limit(mm_bid_, lob::Side::Buy, q.bid, cfg_.lot, trades_); }
        if (q.ask_on) { mm_ask_ = next_mm_++; book_.add_limit(mm_ask_, lob::Side::Sell, q.ask, cfg_.lot, trades_); }
    }

  public:
    Market(const MarketConfig& cfg, std::uint64_t seed) : cfg_(cfg), rng_(seed), value_(static_cast<double>(cfg.start)) {}

    // strat == nullptr runs the market with no market maker (used to measure the market itself).
    SessionResult run(Strategy* strat, int sample_every = 0) {
        SessionResult r{};
        std::normal_distribution<double> step(0.0, cfg_.value_vol);
        double c1 = cfg_.limit_rate, c2 = c1 + cfg_.market_rate, c3 = c2 + cfg_.cancel_rate;
        double last_mid = static_cast<double>(cfg_.start), sum_d2 = 0, sum_abs_inv = 0;
        long n_mid = 0;
        int total = cfg_.warmup + cfg_.events;
        for (int i = 0; i < total; ++i) {
            value_ += step(rng_);
            lob::Price bid, ask;
            double mid = touch(bid, ask) ? 0.5 * static_cast<double>(bid + ask) : last_mid;
            double u = uniform();
            if (u < c1) noise_limit();
            else if (u < c2) book_.add_market(next_id_++, pick(2) ? lob::Side::Buy : lob::Side::Sell, cfg_.lot, trades_);
            else if (u < c3) noise_cancel();
            else informed();
            account(mid);
            if (i < cfg_.warmup) { last_mid = mid; continue; }
            int k = i - cfg_.warmup;
            if (strat && k % cfg_.requote_every == 0) {
                requote(*strat, 1.0 - static_cast<double>(k) / cfg_.events);
                account(mid);
            }
            sum_d2 += (mid - last_mid) * (mid - last_mid);
            ++n_mid;
            last_mid = mid;
            long a = std::labs(mm_.inventory);
            sum_abs_inv += static_cast<double>(a);
            r.max_abs_inventory = std::max(r.max_abs_inventory, a);
            if (sample_every && k % sample_every == 0) {
                r.mid_path.push_back(mid);
                r.inventory_path.push_back(static_cast<double>(mm_.inventory));
                r.pnl_path.push_back(mm_.cash + static_cast<double>(mm_.inventory) * mid);
            }
        }
        r.pnl = mm_.cash + static_cast<double>(mm_.inventory) * last_mid;
        r.spread_pnl = spread_pnl_;
        r.final_inventory = mm_.inventory;
        r.mean_abs_inventory = sum_abs_inv / static_cast<double>(n_mid);
        r.fills = mm_.fills;
        r.mid_vol = std::sqrt(sum_d2 / static_cast<double>(n_mid));
        return r;
    }

    const lob::Book& book() const { return book_; }
    const MmState& mm() const { return mm_; }
};

}  // namespace mm
