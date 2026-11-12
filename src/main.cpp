// mmsim: market making experiments.
//
//   mmsim model               reproduce the tables of Avellaneda and Stoikov (2008)
//   mmsim calibrate           measure volatility and fill intensity of the simulated market
//   mmsim compare [sessions]  compare strategies on the order book market, write results/*.csv
//   mmsim path                one session of two strategies on the same market, as csv
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "experiments.hpp"

using namespace mm;

static void model() {
    // parameters of section 3.3: s = 100, T = 1, sigma = 2, dt = 0.005, k = 1.5, A = 140
    struct Row { double gamma; double paper[2][3]; };   // paper: profit, std(profit), std(final q); inventory then symmetric
    const Row rows[] = {{0.1, {{65.0, 6.6, 2.9}, {68.4, 12.7, 8.4}}}, {0.01, {{68.6, 8.7, 5.1}, {68.8, 12.8, 8.7}}},
                        {1.0, {{31.4, 5.0, 1.7}, {44.0, 11.0, 5.1}}}};
    std::printf("| gamma | strategy | profit | std(profit) | std(final q) | paper: profit | std(profit) | std(final q) |\n|---|---|---|---|---|---|---|---|\n");
    for (const Row& r : rows)
        for (int sym = 0; sym < 2; ++sym) {
            Summary s = run_model({r.gamma, 2.0, 1.5}, 140.0, sym == 0, 100'000, 7);
            std::printf("| %.2f | %s | %.1f | %.1f | %.1f | %.1f | %.1f | %.1f |\n", r.gamma, sym ? "symmetric" : "inventory", s.mean_pnl,
                        s.std_pnl, s.std_inventory, r.paper[sym][0], r.paper[sym][1], r.paper[sym][2]);
        }
}

static void print_header() {
    std::printf("| strategy | mean pnl | std pnl | mean/std | 5%% worst | spread pnl | inventory pnl | mean abs inv | fills |\n|---|---|---|---|---|---|---|---|---|\n");
}

static void print(const Stats& s) {
    std::printf("| %s | %.0f (+-%.0f) | %.0f | %.2f | %.0f | %.0f | %.0f | %.0f | %.0f |\n", s.name.c_str(), s.mean_pnl, s.se_pnl, s.std_pnl,
                s.sharpe, s.worst_pnl, s.spread_pnl, s.inventory_pnl, s.mean_abs_inventory, s.fills);
}

static void csv(std::ofstream& f, const char* group, double x, const Stats& s) {
    f << group << ",\"" << s.name << "\"," << x << ',' << s.mean_pnl << ',' << s.se_pnl << ',' << s.std_pnl << ',' << s.sharpe << ','
      << s.worst_pnl << ',' << s.spread_pnl << ',' << s.inventory_pnl << ',' << s.mean_abs_inventory << ',' << s.fills << '\n';
}

static void compare(int sessions) {
    MarketConfig cfg;
    Calibration c = calibrate(cfg);
    double lot = static_cast<double>(cfg.lot);
    std::ofstream f("results/compare.csv");
    f << "group,strategy,x,mean_pnl,se_pnl,std_pnl,sharpe,worst5,spread_pnl,inventory_pnl,mean_abs_inventory,fills\n";

    std::printf("Market: sigma %.3f ticks per event, fill rate per side %.4f * exp(-%.2f * distance).\n", c.sigma, c.A, c.k);
    double model_half = 0.5 * optimal_spread({0.01, c.sigma, c.k}, 0.0);
    std::printf("The model's spread for small risk aversion is 2/k = %.2f ticks (half-spread %.2f).\n\n", 2 * model_half, model_half);

    std::printf("### 1. Fixed spread: how wide to quote\n\n");
    print_header();
    double best_half = 0, best_pnl = -1e18;
    for (double h : {0.5, 1.0, 1.5, 2.0, 2.5, 3.0}) {
        char name[64];
        std::snprintf(name, sizeof name, "fixed, half-spread %.1f", h);
        Stats s = evaluate(name, cfg, [h] { return std::make_unique<FixedSpread>(h); }, sessions);
        print(s);
        csv(f, "spread", h, s);
        if (s.mean_pnl > best_pnl) { best_pnl = s.mean_pnl; best_half = h; }
    }

    std::printf("\n### 2. Inventory control at half-spread %.1f\n\n", best_half);
    print_header();
    double h = best_half;
    Stats base = evaluate("fixed, no inventory control", cfg, [h] { return std::make_unique<FixedSpread>(h); }, sessions);
    print(base);
    csv(f, "control", 0, base);
    for (long lim : {20L, 50L, 100L}) {
        char name[64];
        std::snprintf(name, sizeof name, "fixed, stop at %ld lots", lim / static_cast<long>(lot));
        Stats s = evaluate(name, cfg, [h, lim] { return std::make_unique<FixedSpreadWithLimit>(h, lim); }, sessions);
        print(s);
        csv(f, "limit", static_cast<double>(lim), s);
    }
    // the skew per lot of inventory is gamma * sigma^2 * horizon; report it in ticks, which is what it means in the book
    double horizon = 2000;
    for (double skew : {0.05, 0.1, 0.2, 0.35, 0.5, 1.0}) {
        double gamma = skew / (c.sigma * c.sigma * horizon);
        char name[80];
        std::snprintf(name, sizeof name, "Avellaneda-Stoikov, skew %.2f ticks per lot", skew);
        AsParams p{gamma, c.sigma, c.k};
        Stats s = evaluate(name, cfg, [p, h, lot, horizon] { return std::make_unique<AvellanedaStoikov>(p, h, lot, horizon); }, sessions);
        print(s);
        csv(f, "skew", skew, s);
    }
}

static void path() {
    MarketConfig cfg;
    Calibration c = calibrate(cfg, 10);
    double horizon = 2000, skew = 0.35, h = 1.0;
    AsParams p{skew / (c.sigma * c.sigma * horizon), c.sigma, c.k};
    FixedSpread fixed(h);
    AvellanedaStoikov as(p, h, static_cast<double>(cfg.lot), horizon);
    Market m1(cfg, 2024), m2(cfg, 2024);
    SessionResult a = m1.run(&fixed, 100), b = m2.run(&as, 100);
    std::ofstream f("results/path.csv");
    f << "event,mid,inv_fixed,pnl_fixed,inv_as,pnl_as\n";
    for (std::size_t i = 0; i < a.mid_path.size(); ++i)
        f << i * 100 << ',' << a.mid_path[i] << ',' << a.inventory_path[i] << ',' << a.pnl_path[i] << ',' << b.inventory_path[i] << ','
          << b.pnl_path[i] << '\n';
    std::printf("wrote results/path.csv (%zu samples)\n", a.mid_path.size());
}

int main(int argc, char** argv) {
    const char* cmd = argc > 1 ? argv[1] : "";
    if (!std::strcmp(cmd, "model")) model();
    else if (!std::strcmp(cmd, "calibrate")) {
        Calibration c = calibrate(MarketConfig{});
        std::printf("sigma %.4f ticks per event\nfill rate per side = %.5f * exp(-%.3f * distance)\n\n| distance | fills per 1000 events, one side |\n|---|---|\n", c.sigma, c.A, c.k);
        for (std::size_t i = 0; i < c.distance.size(); ++i) std::printf("| %.1f | %.3f |\n", c.distance[i], 1000 * c.rate[i]);
    } else if (!std::strcmp(cmd, "compare")) compare(argc > 2 ? std::atoi(argv[2]) : 300);
    else if (!std::strcmp(cmd, "path")) path();
    else {
        std::fprintf(stderr, "usage: mmsim model | calibrate | compare [sessions] | path\n");
        return 2;
    }
    return 0;
}
