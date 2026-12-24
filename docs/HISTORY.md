# Git history and publication

This document records how this repository's history is structured and why, so
that the originality claim can be verified rather than taken on trust. It
complements [PROVENANCE.md](PROVENANCE.md), which covers individual files.

## Why the history starts at a single root commit

Earlier community projects for this mouse (`ThachRC/Attack-Shark-R1-Linux`,
mirrored as `iago-fragnan/attack-shark-linux`) contain substantial code that was
never licensed for redistribution. `ThachRC/Attack-Shark-R1-Linux` ships no
license file and no license metadata, which means all rights are reserved.

A Git repository publishes every commit reachable from its branches, not just
the current tree. Deleting a file does not remove its blobs from history.
Publishing a history that descends from an unlicensed project would therefore
redistribute that code even if the working tree no longer contains it.

For that reason this repository was published with an **independent history**: a
single root commit containing the validated tree. It has no ancestry from any
earlier project, and no legacy blob is reachable from it. The earlier history was
kept separately outside this repository; it was not rewritten, and nothing was
force-pushed.

## What this history contains

- the modular `src/` implementation (core, hardware, app, ui, cli);
- the protocol, settings, offscreen UI and hardware tests;
- the original vector artwork and its rendered forms;
- the project documentation, provenance audit and hardware validation notes.

It deliberately contains no file from the earlier projects and none of the
historical bitmaps that were replaced.

## Author attribution

Earlier projects are credited in [PROVENANCE.md](PROVENANCE.md) as factual
references for protocol research and for behaviour comparison. This repository
does not claim those authors wrote this implementation, and it does not
reproduce their code.

## Verifying the claim

Anyone can check that the history is independent and that the tree contains no
inherited filenames:

```sh
# A single root commit, no upstream ancestry.
git rev-list --max-parents=0 HEAD
git log --reverse --format='%H %an %s'

# No legacy source files.
git ls-files | grep -E 'atsx11|uiwidgets|hook\.|dpimap|apply_main' || echo "no legacy files"

# The shared vocabulary with the unlicensed upstream is measured in
# docs/PROVENANCE.md; the highest value is 0.51, in small standard POSIX/Qt
# boilerplate.
```

## Versioning

The project uses pre-release semantic versioning while it is below 1.0.
`v0.1.0-alpha.1` was the first public pre-release and `v0.1.0-alpha.2` is the
second; the full list of changes is in [CHANGELOG.md](../CHANGELOG.md).
