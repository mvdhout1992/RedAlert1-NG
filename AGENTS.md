# Agent instructions

These instructions apply to every AI agent working in this repository.

## Starting work

The local `vanilla` branch can be behind GitHub. Before you read the code or change anything for a new task, run `git fetch origin` and start a new branch from the latest `origin/vanilla`, preferably in its own worktree:

```sh
git fetch origin
git worktree add -b <branch> --no-track ../RedAlert1-NG-<branch> origin/vanilla
```

Then read `AGENTS.md` again in the new worktree, because it can be newer than the one you started with. To continue work on an existing branch, fetch and merge `origin/vanilla` into it first. Leave uncommitted changes and worktrees that are not yours alone.

## Finishing work on a branch

The main branch is `vanilla`. When the work on a local branch is done, bring the branch up to date with `vanilla` and push the branch to GitHub. Do not leave finished work only on this computer.

1. Commit the work on its own branch.
2. Run `git fetch origin`, then merge `origin/vanilla` into the branch. Resolve every conflict as carefully as if the branch were going into `vanilla` now, keeping the intent of both sides.
3. Build and test the merged result again, even if Git reported no conflicts. For documentation-only changes, validate the changed instructions, examples and links instead of compiling the game.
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

- Leave out `-MINIMIZED` to take screenshots, to test the mouse, fullscreen or focus handling, or when the user wants to watch or play. A minimized window shows no picture, and the game treats the mouse as being in the middle of the screen. A test script can still use the mouse in a minimized game with the test hook from [docs/cursor-and-input.md](docs/cursor-and-input.md).
- Leave out `-NOAUDIO` to test sound, or when the user wants to hear the game.
- Leave out `-NOINTRO` to test the startup movie or the first run.
- Leave out `-LOCALHOST` to test with another computer, a CnCNet tunnel or the network game menu.

`vanillatd` does not have these switches.

## Mouse, cursor and keyboard

Read [docs/cursor-and-input.md](docs/cursor-and-input.md) before you change code for the mouse, the cursor or hotkeys, and before you click or type in a running game. It describes how input reaches the game, and has a tested way to control the game from a script. Never move the real mouse of the user with `SetCursorPos`, `SendInput` or `mouse_event`, and do not post normal mouse messages to the window: SDL mixes them with the real mouse, so they end up in the wrong place.

## Red Alert co-op mode and CnCNet patches

[docs/coop-mode.md](docs/coop-mode.md) describes Red Alert's co-op mode. It maps every
hook of CnCNet's `coop.asm` patch from its `ra95.dat` address to the original function
and the matching source file. Read it before you change co-op code or port another
patch from CnCNet/ra-patches.

# Multi-model development workflow

## Choose the role before doing any work

Check the **first line of the assigned task** before following the branch instructions, not quoted examples. These role exceptions take precedence over the branch workflow above.

- `[WORKER]`: work directly in the assigned directory. Skip Starting work and Finishing work. Never delegate, spawn agents, change branches, create worktrees, merge, commit or push. Follow the project build, launch and input rules. Follow the worker contract below, then stop.
- `[CONSULTANT]`: read-only analysis of the supplied question, at most 500 words. No file changes, delegation or agent launches. Skip the branch and orchestration workflow.
- Otherwise you are the **orchestrator**. Use the current session (Astra preferred). Do not invoke Astra through OpenRouter. Never start another premium model, including Opus, unless the user explicitly requests it.

## Orchestrator: coordinate, do not duplicate the worker

1. Establish scope, compatibility constraints and concrete success checks. Handle user questions, architectural decisions, branch/worktree setup, integration and authorized Git operations. Answer straightforward questions from existing evidence without launching a worker. You may edit orchestration instructions directly when the user requests it.
2. Delegate **all programming** to DeepSeek Flash through OpenRouter, including repository exploration, implementation, tests, documentation, initial review, builds, debugging and corrections. Do not first explore the same code yourself. Give the worker the full relevant objective, not the whole conversation.
3. Default to **one worker at a time, one task branch and one worktree**. Group related changes in one assignment. For a large backlog, agree on batches and a budget before starting a queue. Finish, test and review one batch before starting another. Never launch one worker per checklist item. Parallel workers require explicit user approval, independent scopes and separate worktrees. Never duplicate a task.
4. Review the report and independently verify only the acceptance evidence and critical changes. For an integration conflict, decide the intended behavior; delegate code resolution to the worker in the integration directory, then review and complete the merge yourself. Delegate the required post-merge build and tests too. Do not repeat a successful build just to read its output.
5. Report what actually changed, what passed, what remains incomplete and where the result is. Distinguish implemented, already present, partial, deferred and untested. Do not claim compatibility from compilation alone.

## Launch the worker

Run this from the assigned worktree. Fill in the template. Include the instruction to read `AGENTS.md` because noninteractive Freehand sessions may not load it automatically.

```bash
freehand \
  --provider openai-chat \
  --api-base https://openrouter.ai/api/v1 \
  --api-key-env OPENROUTER_API_KEY \
  --model deepseek/deepseek-v4.1-flash-1214 \
  -p - <<'TASK'
[WORKER]
Read AGENTS.md in this directory first. Use worker mode. Never spawn another agent.
Objective and scope: <one bounded outcome; relevant files or reference if known>
Constraints: <defaults to preserve, excluded changes, ownership boundaries>
Acceptance: <specific build, regression checks and expected results>
Budget: <remaining user-approved limits; otherwise use the defaults below>
Implement, review, build, test and correct failures. Return the worker report only.
TASK
```

## Worker contract

- Inspect only relevant files and targeted excerpts. Search the project, not the whole machine. Use small diffs and focused tests. Do not spend the assignment surveying unrelated branches or rebuilding an inventory that already exists.
- Own the full verification loop. Run the required project build and tests, diagnose failures, fix them and rerun affected checks. Check the final diff for unrelated edits, changed defaults, save/replay compatibility and multiplayer determinism where relevant. Run `git diff --check`.
- Keep large output in local, untracked logs. Read filtered errors and short tails, not whole logs. Never include credentials, private settings, reasoning traces or raw transcripts in reports.
- Default checkpoint: after **20 tool calls or 40,000 context tokens**, whichever comes first, finish the current command, save a short handoff and return progress instead of continuing open-ended exploration. A smaller assigned limit wins. Never bypass a limit by launching another session.
- Return **at most 150 words**: status, files changed (group if needed), tests with results, outstanding failures or unverified behavior, and the next step if blocked. Include a log location only if needed. No code dumps.

## Token and spending limits

- Respect the user's budget across the **whole task**, including retries and all workers. The provider's daily ceiling is not a spending target. Do not increase limits, change providers, fall back to paid OpenAI API billing or silently take over implementation. If cost data is unavailable, say so rather than inventing a balance.
- Stop on quota, billing or authentication errors. Do not retry automatically or continue the queue. Report the blocker and preserve a short handoff. Resume only after the user authorizes it. Never print keys, authorization headers or account-specific error URLs.
- For routine failures, send the same worker a focused correction with the failing check and the smallest useful excerpt. Allow **up to 40 attempts per objective only for DeepSeek Flash** through OpenRouter. For any other model or a mix of models, the limit remains **two attempts total**. Count the initial assignment and all corrections together. These caps do not authorize switching models or overriding worker checkpoints, spending limits or immediate stop rules. Then stop and report the blocker. Do not reset the count by renaming or splitting the task.
- Wait for completion rather than polling every few seconds. For long jobs, use a completion marker or bounded wait. Check a short status only at meaningful milestones, timeouts or failures. Capture worker stdout and stderr in a local untracked log and retain the exit status. Do not stream worker output into the premium session. Retain the final summary and test evidence, not the worker's command history.
- In the orchestrator session, prefer `git status --short`, `git diff --stat`, `git diff --check`, exit codes and targeted assertions. Limit routine tool output to **30 lines or 2 KB**, whichever comes first. Inspect only the relevant hunk for a critical concern. Never reread whole files, logs or transcripts to produce a progress update.
- At each batch boundary, refresh a **single handoff of at most 250 words** outside tracked files: goal, constraints, branch/worktree, commit, completed work, test results, open issues, remaining budget and next action. Do not append a running diary. Reuse this handoff instead of forwarding full context.
- At **16,000 active context tokens** in the orchestrator, checkpoint and use supported context compaction before more substantial work. If compaction is unavailable, stop at the next safe boundary and give the user the handoff for a fresh session. Do not continue accumulating context across batches or edit away instructions. These are operating rules, not automatic API caps.

## Restrictions

- Never expose credentials.
- Never commit or push without authorization. "Finishing work on a branch"
  authorizes the orchestrator to commit and push its own task branch.
  Merging into `vanilla` or pushing to it always needs a request from the user.
- Preserve unrelated changes.
- Never recursively spawn workers.
