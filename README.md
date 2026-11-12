# Market making simulator

Market making strategies tested two ways: in the Avellaneda-Stoikov model, where the
published results can be reproduced, and in an artificial market that runs on a real
matching engine, where the model's assumptions do not hold.

C++20, no dependencies. The matching engine is my
[limit-order-book](../limit-order-book) project, vendored in `third_party/lob`.

## 1. The model reproduces the paper

Avellaneda and Stoikov (2008), section 3.3: mid price 100, volatility 2, fill intensity
140 exp(-1.5 x distance), 200 steps. 100,000 paths here against 1,000 in the paper.

| gamma | Strategy | Profit | Std(profit) | Std(final q) | Paper: profit | Std(profit) | Std(final q) |
|---|---|---|---|---|---|---|---|
| 0.10 | inventory | 64.9 | 6.6 | 2.9 | 65.0 | 6.6 | 2.9 |
| 0.10 | symmetric | 68.0 | 13.3 | 8.4 | 68.4 | 12.7 | 8.4 |
| 0.01 | inventory | 68.4 | 9.0 | 5.2 | 68.6 | 8.7 | 5.1 |
| 0.01 | symmetric | 68.7 | 13.7 | 8.7 | 68.8 | 12.8 | 8.7 |
| 1.00 | inventory | 31.5 | 4.8 | 1.6 | 31.4 | 5.0 | 1.7 |
| 1.00 | symmetric | 44.1 | 9.6 | 5.8 | 44.0 | 11.0 | 5.1 |

Profits match within 0.4. The inventory rows match on every column. The symmetric rows
are off by up to 1.4 on the standard deviation of profit, in both directions; the paper's
figures come from 1,000 paths, so I cannot tell sampling noise from a difference in detail.

## 2. On an order book the model's spread loses money

The artificial market has three kinds of trader sending orders to one book:

- noise traders: random limit orders near the touch, market orders, cancels
- informed traders: know a fundamental value that follows a random walk, and hit any
  quote that is wrong by more than a tick
- the market maker: one bid and one ask of one lot, re-quoted every 20 events

The market maker is filled by the engine with real queue priority. Measured the way the
model describes a market, this one has volatility 0.157 ticks per event and a fill rate
per side of 0.0146 exp(-2.06 x distance). The model's spread for a nearly risk-neutral
trader is 2/k = 0.97 ticks.

300 sessions of 200,000 events, the same seeds for every strategy. Profit is in ticks
times units (one lot is 10 units).

| Half-spread | Mean profit | Earned at the quote | Lost holding inventory | Fills |
|---|---|---|---|---|
| 0.5 (the model's choice) | -2,550 | 12,276 | -14,826 | 1,981 |
| 1.0 | 1,556 | 7,197 | -5,641 | 715 |
| 1.5 | 560 | 3,505 | -2,945 | 300 |
| 2.0 | 233 | 1,236 | -1,003 | 86 |

Quoting at the model's spread earns the most at the quote and loses more than that on
inventory, because the fills it gets are the ones informed traders choose to give it. The
model has no informed traders: in it, fills do not predict the next price move. Here they
do. The best fixed half-spread is twice the model's.

## 3. Inventory control is worth more than the spread choice

All at half-spread 1.0:

| Strategy | Mean profit | Std | Mean / std | Worst 5% | Mean abs. inventory |
|---|---|---|---|---|---|
| Fixed spread, no control | 1,556 | 5,315 | 0.29 | -8,765 | 186 |
| Fixed spread, stop quoting a side at 2 lots | 1,972 | 507 | 3.89 | 1,070 | 12 |
| Fixed spread, stop at 10 lots | 1,608 | 1,466 | 1.10 | -960 | 54 |
| Avellaneda-Stoikov skew, 0.20 ticks per lot | 1,999 | 474 | 4.22 | 1,200 | 10 |
| Avellaneda-Stoikov skew, 0.35 ticks per lot | 2,149 | 441 | 4.87 | 1,395 | 8 |
| Avellaneda-Stoikov skew, 0.50 ticks per lot | 2,534 | 469 | 5.40 | 1,750 | 3 |
| Avellaneda-Stoikov skew, 1.00 ticks per lot | 1,928 | 319 | 6.04 | 1,410 | 1 |

- Any inventory control cuts the standard deviation of profit by about ten times without
  lowering the mean. The uncontrolled strategy loses money in more than one session in
  twenty; the controlled ones do not have a losing 5th percentile.
- Skewing the quotes beats a hard limit. At 0.5 ticks per lot the mean profit is 2,534
  against 1,972 for the best hard limit, at similar risk. The skew keeps both quotes in
  the market and moves them; the limit removes one.
- The standard error of the mean profit is 18 to 32 for the controlled strategies, so the
  ranking among them is real. For the uncontrolled strategy it is 307.

![compare](results/compare.png)

One session, the same market for both strategies:

![path](results/path.png)

## Layout

```
src/as_model.hpp      the model: reservation price, spread, the paper's simulation
src/market.hpp        the artificial market on the matching engine
src/strategies.hpp    fixed spread, fixed spread with a limit, Avellaneda-Stoikov skew
src/experiments.hpp   calibration and strategy evaluation
src/main.cpp          mmsim model | calibrate | compare | path
tests/test_mm.cpp     9 tests
scripts/plots.py      figures
third_party/lob       matching engine (limit-order-book at commit 3972e9e)
```

## Run it

```
make test
make results          # writes results/*.md and *.csv, about a minute
uv run --with matplotlib --with pandas scripts/plots.py
```

## Tests

- the formulas against hand calculations
- quotes are symmetric when flat and move against inventory
- the model reproduces table 1 of the paper within sampling tolerance
- a session is reproducible from its seed
- the market with no market maker is stationary and two-sided
- fills are whole lots, inventory and volume agree, the inventory limit holds
- the fill rate falls with distance in the calibration
- the skew cuts profit variance and inventory by more than half on the order book market

## Limits

- The market is artificial. The share of informed traders is a number I chose (10% of
  events), and the result in section 2 depends on it. With no informed traders the model's
  spread would be fine.
- Prices are whole ticks, so skews below about 0.2 ticks per lot only act once several
  lots have built up.
- The strategies use one fixed quote size and re-quote on a timer. No queue-position
  logic, no reaction to order flow, no latency.
- In the order book runs the skew is set directly in ticks per lot. The mapping to the
  model's gamma depends on a horizon I fixed at 2,000 events.
- No fees or rebates.

## Reference

Avellaneda, M. and Stoikov, S. (2008). High-frequency trading in a limit order book.
Quantitative Finance 8(3), 217-224. https://math.nyu.edu/~avellane/HighFrequencyTrading.pdf
