# Design notes

One note per sub-engine milestone, written and reviewed before implementation
starts. Name notes `<module>-<milestone>.md`, for example `cyber_crash-M2.md`. Notes that
cover several modules are named after the feature (`ui-kit-M1.md`).

A design note covers:

1. **Goal** — what the milestone delivers, in testable terms.
2. **Prior art** — how comparable engines solve it, with sources.
3. **Public API sketch** — the headers under `include/cyber/<short>/`.
4. **Data and threading** — ownership, lifetimes, which thread does what.
5. **Failure modes** — what can go wrong and how each is reported.
6. **Tests and budgets** — how the contract's tests and budgets are met.
7. **Open questions** — anything needing an ADR.

A decision that outlives the milestone is promoted to an ADR.
