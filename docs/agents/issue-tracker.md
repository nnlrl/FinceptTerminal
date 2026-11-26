# Issue tracker: Linear

Issues and specs for this repo live in Linear: team **NNL**, project **fincept-terminal** (`P-NNL-4`). Use the Linear MCP tools (`mcp__Linear__*`) for all operations.

Never file issues into GitHub: the fork `nnlrl/FinceptTerminal` has Issues turned off, and the upstream `Fincept-Corporation/FinceptTerminal` is not ours. Other projects in team NNL are unrelated; always scope by project.

## Conventions

- **Create an issue**: `save_issue` with `team: "NNL"`, `project: "fincept-terminal"`, `title`, `description` (Markdown with real newlines). Check `list_issues` for duplicates first.
- **Read an issue**: `get_issue` with the identifier (e.g. `NNL-42`), then `list_comments` for the discussion. `get_issue` does not include comments.
- **List issues**: `list_issues` with `project: "fincept-terminal"`, plus `label` / `state` filters. Results are paginated: follow `cursor` while `hasNextPage` is true.
- **Make an issue a sub-issue of a parent**: `save_issue` with `parentId: "NNL-<parent>"`.
- **Blocking**: Linear's native relations. `save_issue` with `blockedBy: ["NNL-<n>", ...]` (append-only; remove with `removeBlockedBy`). A ticket is unblocked when every blocker is in a `completed` or `canceled` state.
- **Count open blockers**: read the issue's blocking relations via `get_issue` and count blockers whose state type is not `completed` / `canceled`.
- **Comment on an issue**: `save_comment` with the issue identifier and `body`.
- **Apply / remove labels**: `save_issue` with `addLabels` / `removeLabels`. Do not pass `labels`: it replaces the whole set.
- **Close**: post the explanation with `save_comment`, then `save_issue` with `state: "Done"`. For `wontfix`, use `state: "Canceled"`; for duplicates, set `duplicateOf`.

Team NNL states: `Backlog`, `Todo`, `In Progress`, `In Review`, `Done`, `Canceled`, `Duplicate`.

## Pull requests as a triage surface

**PRs as a request surface: no.** _(Set to `yes` if this repo treats external PRs as feature requests; `/triage` reads this flag.)_

## When a skill says "publish to the issue tracker"

Create a Linear issue in team NNL, project fincept-terminal.

## When a skill says "fetch the relevant ticket"

Read it as in **Read an issue** above.

## Wayfinding operations

Used by `/wayfinder`. The **map** is a single issue with **child** issues as tickets.

- **Map**: a single issue labelled `wayfinder:map`, holding the Notes / Decisions-so-far / Fog body.
- **Child ticket**: a sub-issue of the map (`parentId`). Labels: `wayfinder:<type>` (`research`/`prototype`/`grilling`/`task`). Once claimed, the ticket is assigned to the driving dev.
- **Blocking**: see **Blocking** under Conventions.
- **Frontier query**: list the map's open sub-issues, drop any with an open blocker or an assignee; first in map order wins.
- **Claim**: `save_issue` with `assignee: "me"`, the session's first write.
- **Resolve**: `save_comment` with the answer, set `state: "Done"`, then append a context pointer (gist + link) to the map's Decisions-so-far.
