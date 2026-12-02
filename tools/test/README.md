# tools/test

The engine test runner: target `cyber_engine_test`, which supplies `main()`,
test registration, assertions, filtering, and machine-readable output. Every
`cyber_engine_add_test` executable links it.

It follows the interface of Photon's `cyber_test` runner so tests read the same
in both repositories, but it is a separate target: Photon's runner is built
only when Photon's own tests are enabled.

```cpp
#include <cyber/engine_test/test.h>

CE_TEST(NumberFieldDragChangesValue)
{
    CE_REQUIRE(field != nullptr);       // ends the test on failure
    CE_EXPECT_NEAR(value, 0.5, 1e-5);   // records a failure and continues
}
```

Register a test executable with `cyber_engine_add_test`. Each executable
accepts `--list` and `--filter=<substring>`. Only files under a module's
`tests/` may include `<cyber/engine_test/...>`; the layer checker enforces it.
