// The Avellaneda-Stoikov market making model (Quantitative Finance, 2008).
//
// The mid price is a Brownian motion with volatility sigma. A quote placed a distance
// delta from the mid is hit by market orders at rate A * exp(-k * delta). A market maker
// with risk aversion gamma, inventory q and time T - t left should centre the quotes on
// the reservation price
//
//     r = s - q * gamma * sigma^2 * (T - t)
//
// and quote a total spread of
//
//     gamma * sigma^2 * (T - t) + (2 / gamma) * ln(1 + gamma / k)
//
// so the quotes lean against the inventory: long inventory lowers both quotes, which makes
// a sale more likely than another purchase.
#pragma once

#include <cmath>
#include <random>
#include <vector>

namespace mm {

struct AsParams {
    double gamma;   // risk aversion
    double sigma;   // volatility of the mid, price units per sqrt(time)
    double k;       // decay of the fill rate with distance from the mid
};

inline double reservation_price(double mid, double inventory, const AsParams& p, double time_left) {
    return mid - inventory * p.gamma * p.sigma * p.sigma * time_left;
}

inline double optimal_spread(const AsParams& p, double time_left) {
    return p.gamma * p.sigma * p.sigma * time_left + 2.0 / p.gamma * std::log1p(p.gamma / p.k);
}

struct Quotes {
    double bid, ask;
};

// inventory_aware = false gives the paper's benchmark: the same spread centred on the mid.
inline Quotes as_quotes(double mid, double inventory, const AsParams& p, double time_left, bool inventory_aware) {
    double centre = inventory_aware ? reservation_price(mid, inventory, p, time_left) : mid;
    double half = optimal_spread(p, time_left) / 2;
    return {centre - half, centre + half};
}

struct PathResult {
    double pnl;         // cash + inventory marked at the final mid
    double inventory;   // final inventory
    int fills;
};

// One path of the model exactly as simulated in section 3.3 of the paper: at each step the
// mid moves by +-sigma*sqrt(dt), and each quote is filled with probability
// A * exp(-k * distance) * dt.
inline PathResult simulate_path(const AsParams& p, double A, double s0, double T, double dt, bool inventory_aware, std::mt19937_64& rng) {
    std::uniform_real_distribution<double> u(0.0, 1.0);
    double s = s0, cash = 0, q = 0;
    int fills = 0;
    int steps = static_cast<int>(std::lround(T / dt));
    for (int i = 0; i < steps; ++i) {
        double left = T - i * dt;
        Quotes qt = as_quotes(s, q, p, left, inventory_aware);
        if (u(rng) < A * std::exp(-p.k * (s - qt.bid)) * dt) { q += 1; cash -= qt.bid; ++fills; }
        if (u(rng) < A * std::exp(-p.k * (qt.ask - s)) * dt) { q -= 1; cash += qt.ask; ++fills; }
        s += (u(rng) < 0.5 ? 1 : -1) * p.sigma * std::sqrt(dt);
    }
    return {cash + q * s, q, fills};
}

struct Summary {
    double mean_pnl, std_pnl, mean_inventory, std_inventory, mean_fills;
};

inline Summary summarise(const std::vector<PathResult>& r) {
    auto n = static_cast<double>(r.size());
    double mp = 0, mq = 0, mf = 0;
    for (const auto& x : r) { mp += x.pnl; mq += x.inventory; mf += x.fills; }
    mp /= n; mq /= n; mf /= n;
    double vp = 0, vq = 0;
    for (const auto& x : r) { vp += (x.pnl - mp) * (x.pnl - mp); vq += (x.inventory - mq) * (x.inventory - mq); }
    return {mp, std::sqrt(vp / (n - 1)), mq, std::sqrt(vq / (n - 1)), mf};
}

inline Summary run_model(const AsParams& p, double A, bool inventory_aware, int paths, std::uint64_t seed,
                         double s0 = 100, double T = 1, double dt = 0.005) {
    std::mt19937_64 rng(seed);
    std::vector<PathResult> r;
    r.reserve(static_cast<std::size_t>(paths));
    for (int i = 0; i < paths; ++i) r.push_back(simulate_path(p, A, s0, T, dt, inventory_aware, rng));
    return summarise(r);
}

}  // namespace mm
