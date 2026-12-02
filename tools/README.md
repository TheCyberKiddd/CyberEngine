# tools/

Build-time tools. Programs that ship or that users run live in
[`programs/`](../programs/README.md).

| Tool | Purpose | Milestone |
|---|---|---|
| [`test/`](test/README.md) | Engine test runner (target `cyber_engine_test`). | M1 (done) |
| [`reflect/`](reflect/README.md) | Reflection code generator for `cyber_reflection`. | M2 |
| [`python/`](python/make_stdlib_zip.py) | Packs the CPython standard library into `python3XX.zip` for embedding (ADR 0022). | Flow Phase 2 |
