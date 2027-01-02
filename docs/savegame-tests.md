# Savegame, replay and network tests for Red Alert

A loaded game has to go on exactly as if it was never saved, and all players of a network game have to
compute the same game. These tests play real missions and compare the state of the game after every frame.

They need Windows, the data files of the game, Python 3 and a build with the test driver:

```sh
cmake --preset vanillara-debug -B build/test-game -DSAVEGAME_TEST=ON
cmake --build build/test-game --config Debug --target VanillaRA
```

Don't release a build with `SAVEGAME_TEST`.

| Script | Checks |
| --- | --- |
| `tests/savegame/run.py` | Loading a save in a new process and during another mission, that saving changes nothing, and that nothing of an earlier match stays behind |
| `tests/savegame/replay.py` | A replay gives the recorded game, and a wrong checksum is reported |
| `tests/savegame/network.py` | 2 or more copies of the game on this computer stay in sync |

```sh
python tests/savegame/run.py --exe build/test-game/Debug/vanillara.exe --data <folder with the .mix files> SCG01EA.INI
```

Each script has `--help`. The test gives orders to random units, so that a mission without a player still has
battles and production.

## Reference hashes

`tests/savegame/reference.py` compares the reference games with the stored hashes in `tests/savegame/golden`.
The state hash is independent of the link layout: pointers to code or data in the executable, such as
vtables, strings, lists and tables, are replaced by a hash of their contents before hashing the state.

When the way the state is hashed changes on purpose, regenerate the stored hashes with `--generate`, after
checking that the simulation checksums (`sync.*`) and the other unaffected sections did not change.

## When you add something to the game state

- **Saved games:** objects are saved as raw memory. Give a new member of a saved class that has a constructor
  to the `NoInitClass` constructor of that class, or it loses its value when a game is loaded. Add a global
  value to `ExtraValues` in `redalert/saveload.cpp`, and raise the version of the file.
- **Checksum:** add everything that can change the game to `redalert/checksum.cpp`. Leave out what differs
  between the players, such as the selection and what they have discovered.
- **Rules:** a type or rule value that a map can change must be saved by `RulesClass::Save_Defaults()`
  and restored by `RulesClass::Reset()` in `redalert/rules.cpp`. That happens by itself for members of the rules
  and type classes.

When a network game goes out of sync, `DESYNCLOG.TXT` lists the checksum of each part of the game for the last
32 frames. Compare the files of two players to find the first part and frame that differ.
