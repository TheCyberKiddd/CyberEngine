# third_party/

Intentionally empty. Cyber Engine uses **no third-party libraries**
([ADR 0004](../docs/adr/0004-third-party-policy.md)). Allowed dependencies are
the C++ standard library, operating system APIs, and first-party Cyber Labs
code (Photon Renderer, in [`external/`](../external/README.md)).

Anything the engine needs is written in-house as part of a sub-engine.
`scripts/check_structure.py` fails if anything other than this README appears
here.
