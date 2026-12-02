# Security policy

Cyber Engine is a private, proprietary project. Security reports must not be
filed as public issues.

## Reporting

Send a private report to **thecyberkiddd@gmail.com** with:

- the affected commit or version;
- the platform and compiler;
- a minimal reproduction or a description of the malformed input;
- the impact you believe is possible;
- whether you want to be credited.

Do not include credentials, personal data, or third-party confidential material
in a report. If a file is needed, describe how to generate it instead.

## Scope

In scope:

- memory-safety and undefined-behaviour bugs in any sub-engine;
- crafted packages, cooked assets, save games, or configuration files that
  crash the engine or execute unintended code;
- network packets that crash a client or server, bypass server authority, or
  leak data between players;
- script sandbox escapes;
- crash reports that capture data beyond what the user consented to;
- dependency or build-pipeline compromise.

Renderer issues are handled under Photon Renderer's security policy.

Out of scope:

- gameplay bugs and performance regressions without a safety impact;
- issues in operating systems, drivers, or third-party tools.

## Supported versions

Only the current `main` branch is supported during development. Security fixes
are applied to `main` and recorded in `CHANGELOG.md` without disclosing the
exploit before a fix is available.

## Handling

1. Acknowledge the report privately.
2. Reproduce under a sanitizer.
3. Fix on a private branch, add a regression test, and run the full suite.
4. Publish the fix and credit the reporter if requested.
