# 0011 — Localize the terminal separately from bilingual news headlines

**Status:** Accepted

## Context

The terminal owns its interface text. News publishers supply headlines in
many languages, and new headlines arrive after the application ships. Readers
want to compare English and Simplified Chinese without waiting for a translation
before they can read the news.

## Decision

Use the existing Qt language catalogs for the entire terminal in both builds.
Default to Simplified Chinese when the user has no saved preference. Preserve
explicit language choices, language switching, market symbols, brand names,
code and established financial abbreviations. Use the [glossary](../../GLOSSARY.md)
to distinguish terms such as 逐笔成交 and 分笔成交.

Keep the publisher's headline intact. Present English above Simplified Chinese
for the same story across news surfaces. Reuse either language when supplied,
and fill in both when the original is in another language. Keep the original
available in the story details. Show the summary and any available article
body in their original language by default. Translate that content only when
the reader explicitly requests it for the selected story.

Automatically translate headlines from built-in public feeds. Custom feeds
require a separate opt-in per feed, off by default. Pass only the headline
for automatic translation. Both builds use the on-device model for headlines
and requested details. Keep the original visible while a request is pending
or unavailable, with no network fallback. Prioritize visible headlines and
cache their translations separately from older online results.

## Consequences

Current and historical search must match both cached title languages and
the original, returning the same story once. A translation must preserve
story identity and source attribution across views. A reader must be able
to browse offline, switch stories during a request and return to the original
text without a network call. The automatic headline request and the explicit
detail request have different consent boundaries.
