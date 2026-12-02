# 0008 — Support a compile-time no-auth build

**Status:** Accepted

## Context

This fork supports a single local user who can open the terminal without a
Fincept account. The regular sign-in build is still supported, and the fork
continues to merge upstream changes. Startup, account state, feature entry
points, and Fincept-backed data all depend on this boundary, so reversing it
would require coordinated changes across the application.

## Decision

- **Keep the regular auth path and use a build option with narrow seams.**
  `FINCEPT_NO_AUTH` defaults to `OFF`. Small compile-time checks using
  `no_auth::kNoAuth` let the no-auth build reuse the normal terminal entry
  path. Deleting authentication would remove the regular build path and
  create recurring conflicts with upstream changes to sign-in and sessions.
- **Keep the session honestly signed out.** A fabricated session would
  activate checks and services that treat sign-in as proof of an account,
  including session monitoring, account refresh, telemetry uploads, and
  cloud sync. The terminal can open while those gates remain closed. PIN and
  idle locking are outside the no-auth startup path, so a saved PIN stays
  available for a later regular build. The HTTP allowlist is a separate
  backstop for Fincept requests.
- **Use one hidden list.** Screen and action IDs live in
  `src/no_auth/Hidden.cpp` and callers use `no_auth::is_hidden(id)` at
  shared entry points. Filtering registration, navigation, commands, and
  layout restore as well as visible controls keeps an old layout or
  programmatic caller from reopening a hidden entry. Isolated controls use
  the same policy at their owning UI. A local control such as the News article
  analysis button has no registry command. Its visibility and trigger both
  check the action ID. Independent per-screen lists would let these paths drift.
- **Keep fork-specific implementation and resources together.**
  `cmake/NoAuth.cmake` discovers code under `src/no_auth/` and Qt resource
  manifests under `resources/no_auth/` when the option is enabled. Shared
  headers used at the seams remain usable in both builds. Adding a fork
  module or resource pack then requires no new entries in the main
  `CMakeLists.txt`, reducing overlap with upstream changes.
- **Supply placeholder data at the service boundary.** A data service
  branches before sign-in, dataset discovery, or billing and cache logic
  where those apply. The placeholder provider returns the expected data
  envelope and marks sample provenance with `meta.source = "placeholder"`
  so the UI can display `PLACEHOLDER`. A live provider for an individual
  dataset can use the same envelope and supply its own source. Faking a
  successful HTTP response would leave upstream service gates in place and
  mix synthetic responses with network, caching, and billing behavior.

## Consequences

Both option settings must remain buildable. New no-auth entry points must
observe the shared visibility policy, and services that adopt placeholder
data must preserve provenance through to the UI. This service contract
applies to data panels as they are wired up. Calculation services and
on-demand reports are outside the placeholder data contract.

See the [authentication subsystem](../ARCHITECTURE.md#auth) and the
[glossary](../../GLOSSARY.md).
