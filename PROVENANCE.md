# Provenance — what was taken from other projects

Everything under `upstream/` is unmodified source of other open projects, copied for study and as the starting point of our implementation.  Each folder keeps the licence files it came with.  Our own changes are made outside `upstream/` (or marked in the file).  Sources only: binary files and files over 1 MB were left out.

| folder | origin | commit | licence | files |
|---|---|---|---|---|
| `upstream/ravynos-CoreText` | ravynsoft/ravynos Frameworks/CoreText | `60aa4ff4` | MIT (Cocotron) | 6909 (61508 KB) |

| `upstream/harfbuzz` | harfbuzz/harfbuzz release 15.2.0 (`harfbuzz-15.2.0.tar.xz`, sha256 `e2ec49090744383cdbe7df808c1cedaafba06a97be8dc4211fe546ba585f12cb`): library sources only (`src/*.cc, *.hh, *.h`), `COPYING`, `AUTHORS`; unmodified; compiled into CoreText (`src/harfbuzz.cc`) | | MIT ("Old MIT", `COPYING`) | 498 |
