# Local Candidate Lag Maintenance Patch

This branch keeps a small personal maintenance patch set for Weasel 0.17.4.

It is intended for day-to-day builds when candidate window latency matters and
upstream changes are not immediately available.

## Included

- Deduplicate repeated candidate position updates before they reach the UI path.
- Prewarm DirectWrite and DC render target resources before first visible use.
- Reuse the candidate UI window instead of destroying it on every composition end.
- Coalesce candidate repaint requests through an asynchronous panel message.
- Keep key-up handling compatible with the asynchronous repaint path.

## Not Included

- Diagnostic probes.
- Runtime logs.
- Build outputs.
- Local machine paths.
- Deployment backups.

## Build

Use the normal project build flow. A local x64 release smoke build can be run
with the Visual Studio developer environment, project environment variables,
and `xmake f -a x64 -m release && xmake`.
