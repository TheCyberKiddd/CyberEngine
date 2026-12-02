# external/

First-party repositories that Cyber Engine consumes but does not own the
history of. Each is a separate product with its own version and release cycle.

| Path | Product | Integration |
|---|---|---|
| `external/PhotonRenderer/` | Photon Renderer | [docs/architecture/photon-boundary.md](../docs/architecture/photon-boundary.md) |

`external/` holds first-party code; vendored third-party code belongs in
[`third_party/`](../third_party/README.md).

Photon is resolved in this order: `CYBER_ENGINE_PHOTON_SOURCE_DIR`, the
`PHOTON_RENDERER_DIR` environment variable, `external/PhotonRenderer`, then a
side-by-side `../PhotonRenderer`. When the repositories move under version
control, `external/PhotonRenderer` becomes a submodule and needs no build
change.
