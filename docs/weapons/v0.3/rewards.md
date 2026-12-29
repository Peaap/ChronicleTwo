# v0.3 repeat reward comparison

All rates are projected gross Gilda per hour of successful play using the shop sell table. The source runs use 60 simulation fields per second. Fast-forward wall time would inflate the rates. FP, medals and item utility are separate from resale value.

| Activity | Reward value | Time used | Previous Gilda/h | Enhanced Gilda/h |
| --- | ---: | ---: | ---: | ---: |
| Fishing, seeded Den | 50.0 | 60.6s | 2,968 | 2,968 |
| Spheda, one-shot lane | 86.1 | 20.1s | 15,422 | 15,422 |
| Spheda, three-stroke proxy | 86.1 | 60.3s | 5,141 | 5,141 |
| Finny Beginner, keep | 200.0 | 200.8s | 3,586 | 3,586 |
| Finny Beginner, exchange | 225.0 | 200.8s | 4,035 | 4,035 |
| Finny Junior, keep | 300.0 | 200.8s | 6,724 | 5,379 |
| Finny Junior, exchange | 300.0 | 200.8s | 6,724 | 5,379 |
| Finny Senior, keep | 525.0 | 200.8s | 13,448 | 9,414 |
| Finny Senior, exchange | 375.0 | 200.8s | 9,414 | 6,724 |
| Finny Master, keep | 800.0 | 200.8s | 28,690 | 14,345 |
| Finny Master, exchange | 450.0 | 200.8s | 12,104 | 8,069 |

## What the timing covers

- Fishing starts at rod readiness and ends at the first catch state. The catch earned 56 FP (3,324 FP/h at that pace). It assumes a kept fish and excludes bait cost and equipping.
- Spheda uses the tee replay through the return of the par indicator. The three-stroke row budgets three such intervals. Average campaign loot covers 122 equally weighted repeat prize tables (29 empty records excluded), with a median of 60 Gilda. The fixed lane tests timing, not actual chest collection. Adding the mean nonzero floor time target (461s) to the three-stroke estimate yields 594 Gilda/h from chests alone. Dungeon loot is excluded.
- Finny uses three copies of a 58.3s heat and 25.9s to accept the prize. Only unlimited repeat first-place prizes are compared. Keep and exchange are alternatives. The model excludes raising the fish, qualifying menus, festival availability and losses.

## Interpretation

At the Den rate, a 75-Gilda crystal represents 91s of successful fishing. A three-crystal Beginner exchange is close to that pace for three heats. Master pays a premium for winning a harder class. A perfect streak still earns more than fishing. These are scenario estimates, not observed hour-long sessions or drop-rate estimates.
