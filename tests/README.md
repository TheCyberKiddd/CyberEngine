# tests/

Tests that span more than one sub-engine. Unit tests live with their module in
`<domain>/<module>/tests/`.

| Folder | Contents |
|---|---|
| `integration/` | Cross-module behaviour: start-up/shutdown ordering, world-to-render extraction, cook-then-load round trips, Photon source and package consumption. |
| `stress/` | Long-running and high-load tests: streaming churn, entity counts, network soak. |
| `benchmarks/` | Measured budgets from module contracts, recorded per release. |
| `fixtures/` | Shared test data. Small, generated where possible, never copyrighted content. |
