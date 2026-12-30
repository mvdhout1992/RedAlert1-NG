# Agent instructions

These instructions apply to every AI agent working in this repository.

## Finishing work on a branch

The main branch is `vanilla`. When the work on a local branch is done, bring the branch up to date with `vanilla` and push the branch to GitHub. Do not leave finished work only on this computer.

1. Commit the work on its own branch.
2. Run `git fetch origin`, then merge `origin/vanilla` into the branch. Resolve every conflict as carefully as if the branch were going into `vanilla` now, keeping the intent of both sides.
3. Build and test the merged result again, even if Git reported no conflicts.
4. Push the branch to `origin` under its own name: `git push -u origin <branch>`. Name the branch, because some local branches track `origin/vanilla`.

Do not merge the branch into `vanilla` or push to `vanilla` unless the user asks for it. The branch must be ready to merge without conflicts, but the user decides when it is merged.

## Building

Only build `vanillara` for Windows, as an x64 Debug build with optimizations turned off. The `vanillara-debug` preset does exactly that:

```sh
git submodule update --init
cmake --preset vanillara-debug
cmake --build --preset vanillara-debug
```

The first two commands are only needed once in a new clone or worktree. The game is built as `build/vanillara-debug/Debug/vanillara.exe`.

A Debug build checks the asserts in the code. When one fails, the game writes it to stderr and to `ASSERT.TXT` in its working directory, and exits with code 1. Without `-MINIMIZED` it first shows a message and waits until that is closed.

Do not make any other build unless the user asks for it: no Release or RelWithDebInfo build, no x86 build, no Remastered DLLs, no `vanillatd`, and no Linux, macOS or MinGW build. If a change also affects one of those, for example because it is in `common/`, say in your report that it was not built.

## Running the game

Start `vanillara` with `-MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST` on every launch, so that it does not take the focus, make noise or cause firewall popups while the user is working, and reaches the main menu without waiting for a movie:

```sh
vanillara -MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST
```

- `-MINIMIZED` starts the game in a minimized window without taking the focus. The game keeps running while minimized. It needs an SDL3 build, which is the default.
- `-NOAUDIO` runs the game without sound and without opening an audio device.
- `-NOINTRO` skips the startup movie, and the automatic start of the first mission on a first run. Mission movies still play; the Escape key skips them.
- `-LOCALHOST` binds the network socket to `127.0.0.1`, so that Windows Firewall does not show a popup for each new copy of the game. Network tests between copies on this computer work as usual: give every player `Ip=127.0.0.1` in `spawn.ini`. A build without this switch ignores it and still causes the popup, so merge `origin/vanilla` first if the branch does not have it.

Leave out a switch only when the task needs what it turns off:

- Leave out `-MINIMIZED` to take screenshots, to test the mouse, fullscreen or focus handling, or when the user wants to watch or play. A minimized window shows no picture, and the game treats the mouse as being in the middle of the screen.
- Leave out `-NOAUDIO` to test sound, or when the user wants to hear the game.
- Leave out `-NOINTRO` to test the startup movie or the first run.
- Leave out `-LOCALHOST` to test with another computer, a CnCNet tunnel or the network game menu.

`vanillatd` does not have these switches.

## Red Alert co-op mode and CnCNet patches

[docs/coop-mode.md](docs/coop-mode.md) describes Red Alert's co-op mode. It maps every
hook of CnCNet's `coop.asm` patch from its `ra95.dat` address to the original function
and the matching source file. Read it before you change co-op code or port another
patch from CnCNet/ra-patches.
