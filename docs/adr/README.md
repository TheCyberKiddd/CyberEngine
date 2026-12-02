# Architecture decision records

An ADR captures a decision that is expensive to reverse, the context that led
to it, and its consequences. Write one when a future reader would otherwise ask
"why is it done this way?" Use [0000-template.md](0000-template.md).

## Index

| ADR | Title | Status |
|---|---|---|
| [0000](0000-template.md) | Template | — |
| [0001](0001-repository-and-sub-engine-architecture.md) | Repository and sub-engine architecture | accepted |
| [0002](0002-photon-integration-and-ownership.md) | Photon Renderer integration and ownership | accepted |
| [0003](0003-build-domains-and-targets.md) | Build domains, editor builds, and game builds | accepted |
| [0004](0004-third-party-policy.md) | No third-party libraries | accepted |
| [0005](0005-process-wide-service-ownership.md) | Ownership of process-wide services | accepted |
| [0006](0006-ui-kit-architecture.md) | UI kit architecture | accepted |
| [0007](0007-visual-language-and-motion.md) | Visual language and motion | accepted |
| [0008](0008-render-bridge-and-editor-viewport.md) | Render bridge and the path-traced editor viewport | accepted |
| [0009](0009-viewport-render-thread-and-installed-editor.md) | The viewport renders on its own thread; the editor installs per user | accepted |
| [0010](0010-editor-preferences-and-interface-scale.md) | Editor preferences and a user interface scale | accepted |
| [0011](0011-real-time-viewport.md) | A real-time viewport: final frames, a frame-rate target, two frames in flight | accepted |
| [0012](0012-shared-render-view-and-boot-screen.md) | One shared render view for the editor, started behind a boot screen | accepted |
| [0013](0013-auto-viewport-quality.md) | Auto viewport quality | accepted |
| [0014](0014-unreal-viewport-navigation-and-blockout-level.md) | Unreal viewport navigation and a blockout default level | accepted |
| [0015](0015-preferences-format-2-and-window-gpu-share.md) | Preferences format 2 and a GPU share for the window | accepted |
| [0016](0016-direct-viewport-presentation-and-collections.md) | Direct presentation for the 3D viewport, and collections | accepted |
| [0017](0017-sunlit-court-default-level-and-benchmark-views.md) | A sunlit court as the default level, and benchmark views | accepted |
| [0018](0018-selection-outline-and-debug-lines.md) | Selection outline and debug lines in the viewport | proposed |
| [0021](0021-projects-and-the-cyber-format.md) | Projects and the `.cyber` format | accepted |
| [0022](0022-embedded-python-and-the-flow-language.md) | Embedded Python and the Flow language | accepted |
