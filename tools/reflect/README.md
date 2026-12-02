# tools/reflect

Reflection code generator. Parses annotated engine headers and generates
registration code for `cyber_reflection`, so types, properties, enums, and
functions are known at run time without C++ RTTI.

Requirements from the `cyber_reflection` contract:

- deterministic output: the same input yields byte-identical files;
- type identity derived from stable names, so it survives across builds;
- runs as a build step before the annotated module compiles;
- generated files go to the build tree, never the source tree.

Arrives in milestone M2.
