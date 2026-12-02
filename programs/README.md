# programs/

Executables. Programs are thin: `main()`, command-line handling, and wiring.
Reusable logic belongs in a sub-engine. Each program is declared in
`engines/modules.json` and built with `cyber_engine_add_program` once its
status leaves `planned`.

See the Programs table in [engines/MODULES.md](../engines/MODULES.md).
