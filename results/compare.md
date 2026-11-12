Market: sigma 0.157 ticks per event, fill rate per side 0.0146 * exp(-2.06 * distance).
The model's spread for small risk aversion is 2/k = 0.97 ticks (half-spread 0.49).

### 1. Fixed spread: how wide to quote

| strategy | mean pnl | std pnl | mean/std | 5% worst | spread pnl | inventory pnl | mean abs inv | fills |
|---|---|---|---|---|---|---|---|---|
| fixed, half-spread 0.5 | -2550 (+-721) | 12489 | -0.20 | -27665 | 12276 | -14826 | 419 | 1981 |
| fixed, half-spread 1.0 | 1556 (+-307) | 5315 | 0.29 | -8765 | 7197 | -5641 | 186 | 715 |
| fixed, half-spread 1.5 | 560 (+-186) | 3223 | 0.17 | -6300 | 3505 | -2945 | 104 | 300 |
| fixed, half-spread 2.0 | 233 (+-97) | 1683 | 0.14 | -2920 | 1236 | -1003 | 54 | 86 |
| fixed, half-spread 2.5 | 214 (+-64) | 1100 | 0.19 | -1810 | 627 | -413 | 35 | 42 |
| fixed, half-spread 3.0 | 99 (+-31) | 541 | 0.18 | -785 | 198 | -100 | 19 | 11 |

### 2. Inventory control at half-spread 1.0

| strategy | mean pnl | std pnl | mean/std | 5% worst | spread pnl | inventory pnl | mean abs inv | fills |
|---|---|---|---|---|---|---|---|---|
| fixed, no inventory control | 1556 (+-307) | 5315 | 0.29 | -8765 | 7197 | -5641 | 186 | 715 |
| fixed, stop at 2 lots | 1972 (+-29) | 507 | 3.89 | 1070 | 5691 | -3718 | 12 | 552 |
| fixed, stop at 5 lots | 1663 (+-46) | 793 | 2.10 | 435 | 6485 | -4822 | 28 | 637 |
| fixed, stop at 10 lots | 1608 (+-85) | 1466 | 1.10 | -960 | 6851 | -5243 | 54 | 676 |
| Avellaneda-Stoikov, skew 0.05 ticks per lot | 1807 (+-32) | 556 | 3.25 | 920 | 5739 | -3932 | 13 | 530 |
| Avellaneda-Stoikov, skew 0.10 ticks per lot | 1862 (+-30) | 527 | 3.53 | 1010 | 5724 | -3862 | 12 | 531 |
| Avellaneda-Stoikov, skew 0.20 ticks per lot | 1999 (+-27) | 474 | 4.22 | 1200 | 5750 | -3751 | 10 | 540 |
| Avellaneda-Stoikov, skew 0.35 ticks per lot | 2149 (+-25) | 441 | 4.87 | 1395 | 5859 | -3710 | 8 | 564 |
| Avellaneda-Stoikov, skew 0.50 ticks per lot | 2534 (+-27) | 469 | 5.40 | 1750 | 7231 | -4697 | 3 | 784 |
| Avellaneda-Stoikov, skew 1.00 ticks per lot | 1928 (+-18) | 319 | 6.04 | 1410 | 7196 | -5269 | 1 | 845 |
