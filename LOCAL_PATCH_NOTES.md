# Local Candidate Lag Investigation Snapshot

This branch preserves a complete local investigation snapshot for candidate
window lag in Weasel 0.17.4.

It intentionally keeps diagnostic instrumentation and timing probes in the
source tree so the investigation can be revisited later. It is not intended as
a clean maintenance branch or as an upstream pull request candidate.

Use the separate maintenance branch for day-to-day personal builds.

## Included

- Candidate position update deduplication.
- DirectWrite and DC render target warmup/reuse experiments.
- Candidate window reuse experiments.
- Asynchronous candidate paint experiments.
- Key event behavior fixes needed by the async paint experiment.
- Source-level diagnostic instrumentation used during the investigation.

## Not Included

- Build outputs.
- Local dependency caches.
- Local machine paths or deployment backups.
- Runtime logs or monitoring output.
