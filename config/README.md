# config/

Base configuration layers read by `cyber_config`. Precedence, lowest to
highest:

1. `config/base/` — engine defaults, shipped with every project.
2. `config/<platform>/` — platform overrides (added per platform).
3. The project's `config/` — game defaults.
4. User configuration under the saved-data directory.
5. The command line.

Every resolved value reports the layer it came from. The file format is
decided in `cyber_config`'s M1 design note.
