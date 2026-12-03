# 0009 — Pick a data source per dataset; show "unavailable" instead of placeholder data

**Status:** Accepted

## Context

ADR 0008 let the no-auth build answer Fincept-backed data panels with
bundled placeholder data, marked `PLACEHOLDER`, until a live provider is
registered for the dataset. NNL-127 replaces that data with public sources.
Research for it found that some datasets have a free source, some need a free
personal key, and some have only paid or closed sources (sovereign CDS,
credit ratings, AIS vessel history). The owner also wants to compare sources
later and switch to better ones without code changes in each panel.

## Decision

- **Every dataset picks one data source per market** (US equities, China
  A-shares) from a single registry. The default is a source that works today.
  The registry lists every known candidate, including unusable ones.
- **Each source has a static status**: available, missing key, or
  unavailable with a reason (paid only, registration closed, endpoint gone).
  The status is written in the registry, not probed at runtime. Activating a
  source later means entering its key or changing its status.
- **An unusable selected source shows "unavailable" and the reason** in the
  panel. The terminal no longer falls back to placeholder data at runtime;
  the bundled samples stay for tests only. A transient request failure is an
  error with retry and does not change the source's status.
- **Settings gets a Data Sources page** listing every dataset, its candidate
  sources and their status. Keys stay in the existing API key settings; the
  page links to them.
- **Datasets outside US / A-share scope without a usable source are hidden**
  through the hidden list (ADR 0008), not shown as unavailable.

## Alternatives considered

- **Fall back to placeholder data when no source works.** Rejected: a panel
  of plausible-looking sample numbers is easily mistaken for real data.
- **One hard-coded provider per dataset, documented in a table.** Simpler, but
  every source comparison or switch becomes a code change in that dataset's
  provider.

## Consequences

Each live provider must return the dataset's existing envelope so panels stay
unchanged, and the registry is the single place to add or swap a source.
`docs/data-sources.md` records each source's terms, limits and key
requirement. The placeholder badge becomes an "unavailable" state.
