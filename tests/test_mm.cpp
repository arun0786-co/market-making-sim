#include "check.hpp"
#include "experiments.hpp"

using namespace mm;

static bool near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }

TEST(formulas_by_hand) {
    AsParams p{0.1, 2.0, 1.5};
    // reservation price: 100 - 3 * 0.1 * 4 * 0.5 = 99.4
    CHECK(near(reservation_price(100, 3, p, 0.5), 99.4, 1e-12));
    // spread: 0.1 * 4 * 1 + 20 * ln(1 + 0.1 / 1.5) = 0.4 + 1.29077...
    CHECK(near(optimal_spread(p, 1.0), 0.4 + 20 * std::log(1 + 0.1 / 1.5), 1e-12));
    CHECK(near(optimal_spread(p, 1.0), 1.6908, 1e-4));
}

TEST(quotes_are_symmetric_when_flat_and_lean_against_inventory) {
    AsParams p{0.1, 2.0, 1.5};
    Quotes flat = as_quotes(100, 0, p, 1.0, true);
    CHECK(near(100 - flat.bid, flat.ask - 100, 1e-12));
    Quotes lng = as_quotes(100, 5, p, 1.0, true), sht = as_quotes(100, -5, p, 1.0, true);
    CHECK(lng.bid < flat.bid && lng.ask < flat.ask);      // long: both quotes lower, selling is more likely
    CHECK(sht.bid > flat.bid && sht.ask > flat.ask);
    CHECK(near(lng.ask - lng.bid, flat.ask - flat.bid, 1e-12));
    Quotes sym = as_quotes(100, 5, p, 1.0, false);
    CHECK(near(sym.bid, flat.bid, 1e-12));                // the benchmark ignores inventory
    CHECK(as_quotes(100, 5, p, 0.0, true).bid > lng.bid); // the lean fades as the horizon runs out
}

TEST(model_reproduces_the_paper_for_gamma_0_1) {
    // Avellaneda and Stoikov (2008), table 1: inventory 65.0 / 6.6 / 2.9, symmetric 68.4 / 12.7 / 8.4
    Summary inv = run_model({0.1, 2.0, 1.5}, 140, true, 40'000, 1), sym = run_model({0.1, 2.0, 1.5}, 140, false, 40'000, 1);
    CHECK(near(inv.mean_pnl, 65.0, 0.5) && near(inv.std_pnl, 6.6, 0.3) && near(inv.std_inventory, 2.9, 0.15));
    CHECK(near(sym.mean_pnl, 68.4, 0.8) && near(sym.std_pnl, 12.7, 1.0) && near(sym.std_inventory, 8.4, 0.3));
    CHECK(near(inv.mean_inventory, 0, 0.1) && near(sym.mean_inventory, 0, 0.2));
}

TEST(market_is_deterministic_for_a_seed) {
    MarketConfig cfg;
    cfg.events = 20'000;
    FixedSpread a(1.0), b(1.0);
    Market m1(cfg, 5), m2(cfg, 5), m3(cfg, 6);
    SessionResult r1 = m1.run(&a), r2 = m2.run(&b);
    CHECK(r1.pnl == r2.pnl && r1.fills == r2.fills && r1.final_inventory == r2.final_inventory);
    FixedSpread c(1.0);
    CHECK(m3.run(&c).pnl != r1.pnl);
}

TEST(market_without_a_market_maker_is_stationary_and_two_sided) {
    MarketConfig cfg;
    Market m(cfg, 9);
    SessionResult r = m.run(nullptr);
    CHECK(r.fills == 0 && r.pnl == 0);
    CHECK(m.book().size() > 50 && m.book().size() < 1000);     // the book neither empties nor grows without bound
    lob::Price bid = 0, ask = 0;
    std::uint64_t q = 0;
    CHECK(m.book().best(lob::Side::Buy, bid, q) && m.book().best(lob::Side::Sell, ask, q) && bid < ask);
    CHECK(r.mid_vol > 0.05 && r.mid_vol < 0.5);
}

TEST(accounting_identity_and_passive_fills_only) {
    MarketConfig cfg;
    cfg.events = 50'000;
    Market m(cfg, 11);
    FixedSpread s(1.0);
    SessionResult r = m.run(&s, 100);
    CHECK(r.fills > 50);
    // every order in this market is one lot, so each fill is a whole lot
    CHECK(m.mm().volume == static_cast<long>(r.fills) * static_cast<long>(cfg.lot));
    CHECK(m.mm().inventory % static_cast<long>(cfg.lot) == 0);
    CHECK(std::labs(m.mm().inventory) <= m.mm().volume);
    CHECK(r.final_inventory == m.mm().inventory);
    // the sampled path ends within one sampling interval of the final mark
    CHECK(near(r.pnl_path.back(), r.pnl, 200.0));
    CHECK(r.spread_pnl > 0);                               // quotes sit outside the mid, so fills earn the half-spread
}

TEST(inventory_limit_is_respected) {
    MarketConfig cfg;
    cfg.events = 50'000;
    Market m(cfg, 12);
    FixedSpreadWithLimit s(1.0, 30);
    SessionResult r = m.run(&s);
    // quotes stop at the limit; one resting lot can still fill after the limit is reached
    CHECK(r.max_abs_inventory <= 30 + static_cast<long>(cfg.lot));
    CHECK(r.fills > 20);
}

TEST(calibration_gives_a_falling_fill_rate) {
    MarketConfig cfg;
    cfg.events = 40'000;
    Calibration c = calibrate(cfg, 6);
    CHECK(c.k > 0.5 && c.k < 5 && c.A > 0 && c.sigma > 0);
    for (std::size_t i = 1; i < c.rate.size(); ++i) CHECK(c.rate[i] < c.rate[i - 1]);
}

TEST(inventory_skew_cuts_risk_on_the_order_book_market) {
    MarketConfig cfg;
    cfg.events = 60'000;
    Calibration c = calibrate(cfg, 6);
    double horizon = 2000, skew = 0.35;
    AsParams p{skew / (c.sigma * c.sigma * horizon), c.sigma, c.k};
    double lot = static_cast<double>(cfg.lot);
    Stats fixed = evaluate("fixed", cfg, [] { return std::make_unique<FixedSpread>(1.0); }, 40);
    Stats as = evaluate("as", cfg, [&] { return std::make_unique<AvellanedaStoikov>(p, 1.0, lot, horizon); }, 40);
    CHECK(as.std_pnl < 0.5 * fixed.std_pnl);
    CHECK(as.mean_abs_inventory < 0.5 * fixed.mean_abs_inventory);
    CHECK(as.sharpe > fixed.sharpe);
}

int main() { return check::run_all(); }
