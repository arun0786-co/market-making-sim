// The experiments behind the results: calibration of the market, and strategy comparison.
#pragma once

#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "strategies.hpp"

namespace mm {

struct Stats {
    std::string name;
    int sessions;
    double mean_pnl, std_pnl, se_pnl, sharpe;      // sharpe = mean / std across sessions
    double spread_pnl, inventory_pnl;              // mean pnl split: earned at the quote, lost or made holding
    double mean_abs_inventory, max_abs_inventory, std_final_inventory;
    double fills;
    double worst_pnl;                              // 5th percentile of session pnl
};

using Factory = std::function<std::unique_ptr<Strategy>()>;

inline Stats evaluate(const std::string& name, const MarketConfig& cfg, const Factory& make, int sessions, std::uint64_t seed0 = 1000) {
    std::vector<double> pnl;
    double sp = 0, inv = 0, mx = 0, f = 0, fq = 0, fq2 = 0;
    for (int i = 0; i < sessions; ++i) {
        Market m(cfg, seed0 + static_cast<std::uint64_t>(i));     // the same seeds for every strategy
        auto strat = make();
        SessionResult r = m.run(strat.get());
        pnl.push_back(r.pnl);
        sp += r.spread_pnl;
        inv += r.mean_abs_inventory;
        mx += static_cast<double>(r.max_abs_inventory);
        f += r.fills;
        fq += static_cast<double>(r.final_inventory);
        fq2 += static_cast<double>(r.final_inventory) * static_cast<double>(r.final_inventory);
    }
    auto n = static_cast<double>(sessions);
    double mean = 0;
    for (double x : pnl) mean += x;
    mean /= n;
    double var = 0;
    for (double x : pnl) var += (x - mean) * (x - mean);
    double sd = std::sqrt(var / (n - 1));
    std::sort(pnl.begin(), pnl.end());
    return {name, sessions, mean, sd, sd / std::sqrt(n), sd > 0 ? mean / sd : 0, sp / n, mean - sp / n, inv / n, mx / n,
            std::sqrt(std::max(0.0, fq2 / n - (fq / n) * (fq / n))), f / n, pnl[static_cast<std::size_t>(0.05 * (n - 1))]};
}

struct Calibration {
    double sigma;                       // standard deviation of the mid per event, no market maker present
    double A, k;                        // fills per event on one side = A * exp(-k * distance from mid)
    std::vector<double> distance, rate; // the points the line was fitted to
};

// Measures the market the way the model describes it: volatility of the mid, and how the
// rate of fills falls with the distance of a quote from the mid. The fill rates come from
// a fixed-spread market maker run at several distances.
inline Calibration calibrate(const MarketConfig& cfg, int sessions = 30) {
    Calibration c{};
    for (int i = 0; i < sessions; ++i) {
        Market m(cfg, 500 + static_cast<std::uint64_t>(i));
        c.sigma += m.run(nullptr).mid_vol;
    }
    c.sigma /= sessions;
    for (double d : {0.5, 1.0, 1.5, 2.0, 2.5, 3.0}) {
        double fills = 0;
        for (int i = 0; i < sessions; ++i) {
            Market m(cfg, 500 + static_cast<std::uint64_t>(i));
            FixedSpread s(d);
            fills += m.run(&s).fills;
        }
        double rate = fills / sessions / cfg.events / 2;      // per event, per side
        if (rate > 0) {
            c.distance.push_back(d);
            c.rate.push_back(rate);
        }
    }
    // least squares on ln(rate) = ln(A) - k * distance
    auto n = static_cast<double>(c.distance.size());
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (std::size_t i = 0; i < c.distance.size(); ++i) {
        double x = c.distance[i], y = std::log(c.rate[i]);
        sx += x; sy += y; sxx += x * x; sxy += x * y;
    }
    double slope = (n * sxy - sx * sy) / (n * sxx - sx * sx);
    c.k = -slope;
    c.A = std::exp((sy - slope * sx) / n);
    return c;
}

}  // namespace mm
