# MS2 catalogue and offline operation checker (M1)

Gate M1 of [design/map-scripting-milestones.md](../../design/map-scripting-milestones.md).
`catalogue.json` is the single machine-readable source for the proposed base
schema in [design/map-scripting.md](../../design/map-scripting.md) §2.4-2.6
and §2.10: 26 conditions (P0 14, P1 9, P2 3), 33 actions (P0 23, P1 8, P2 2),
18 orders (P0 12, P1 6), the shared enums and the v1 caps.

## Usage

Python 3 standard library only; no network, no build, no map files.

```sh
python tools/ms2/ms2_check.py export
python tools/ms2/ms2_check.py describe --kind condition --name RegionOccupied
python tools/ms2/ms2_check.py check --kind condition --name RegionOccupied \
    --field Region=Beach --field House=Players --field Min=1
python tools/ms2/ms2_check.py check --kind order --name Move \
    --field Waypoint=98 --field Formation=WedgeN
python -m unittest discover -s tools/ms2 -p "test_*.py" -v
```

- `export` prints canonical catalogue JSON: UTF-8, LF, sorted keys, trailing
  newline, byte-identical between runs.
- `describe --kind condition|action|order --name <Name>` prints one entry as
  canonical JSON; exit 0, or exit 1 with a diagnostic on stderr for an unknown
  name.
- `check` prints `ok` and exits 0, or prints one sorted
  `<Kind>.<Name>/<Field>: <reason>` line per problem and exits 1. Problems are
  an unknown operation name, missing required field, unknown field, duplicate
  field, malformed `--field` token, wrong integer/enum/boolean, out-of-bounds
  integer, missing or conflicting mutually exclusive group (`oneOf`).
- Usage errors (unknown kind, missing option) exit 2 through `argparse`.

## Catalogue shape

Each entry has `name`, `priority` (`P0`/`P1`/`P2`), `description`, `fields`
and, for conditions, `kind` (`Edge`/`Level`). Each field has `name`, `type`
(`integer`, `enum`, `reference`, `boolean`), `required`, and as applicable
`min`/`max`, `enum` (a key of the top-level `enums` table), `reference`
(a symbolic name resolved later, never a numeric index) and `group`. Entries
whose group members are alternatives list the group in `oneOf`, meaning
exactly one member must be supplied.

`House` fields use enum `houseFilter` (`Players`, `Allies`, `Enemies`, `Any`)
and also accept a concrete house name; the name is resolved by the M2 map
validator, not here. The relation operations (`Allied`, `AtWar`, `Ally`,
`DeclareWar`) name their second house `Other` so field names stay unique.

## Limitations

- Not a map validator and not the M2 compiler: it never opens maps, resolves
  regions, tags, houses, types, timers, rules, teams, objectives, messages,
  sounds, themes, movies or special weapons, checks `[MS2]` sections, rule
  bodies, order sets or the §2.10 caps across operations, and it simulates
  nothing.
- Values of `reference` fields are only checked to be non-empty symbolic names
  (`[A-Za-z][A-Za-z0-9_]*`); existence is an M2 check.
- `oneOf` checks presence and exclusivity only; semantic target rules (for
  example whether a region can host a waypoint) belong to M2.
- No engine table is generated here; `export_engine_catalogue.py` and the
  runtime are M2 and later gates.
