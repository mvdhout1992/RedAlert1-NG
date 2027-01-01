# Mission selection, command line and error title ports

This work ports the mission-selection and command-line items of the classic
Red Alert checklist (P008, P009, P010, P014, P042, P051). The original menus
stay the default. The new mission menu is opt-in per computer:

```ini
[Options]
ExtendedMissionMenu=yes
```

The setting is local (`Settings.Options.ExtendedMissionMenu`, default `no`),
because it only changes menus. It does not change gameplay, timing, random
calls, save games, replays or network data, and no rules or map keys are
needed.

## Status by ID

- **P008 Custom missions menu — done (opt-in).** The `Custom` tab of the
  extended mission menu lists `CMU01EA.INI` through `CMU99EA.INI` and
  `CMU100EA.INI` through `CMU999EA.INI`. The mission name comes from the
  `[Basic] Name=` key of the file; the file name is the fallback. With
  `ExtendedMissionMenu=no` the original main menu and expansion dialogs are
  unchanged.
- **P009 Mission names — done (extended menu).** Entries in the extended
  mission menu show the mission name without an `Allies:` or `Soviet:` prefix.
  The original default menus keep the prefix, so their look does not change.
- **P010 Command line — done.** `-SKIRMISH` opens the skirmish menu, `-LAN`
  opens the network menu (when networking is built in) and `-ANTMISSIONS`
  starts the ant campaign (when Counterstrike is installed). Each switch
  applies once; the next return to the main menu is normal. The switches are
  listed in the `-?` help text.
- **P014 Error titles — done.** The two message boxes in
  `redalert/startup.cpp` that used `Command & Conquer` as their title now say
  `Red Alert`.
- **P042 Single mission menu with tabs — done (opt-in).** With
  `ExtendedMissionMenu=yes` the main menu has one `Missions` button. It opens
  one dialog with `Counterstrike`, `Aftermath`, `Custom` and `Bonus` tabs.
  The Counterstrike and Aftermath campaigns share the dialog instead of two
  separate buttons. `Bonus` lists the ant missions `SCA01EA.INI` to
  `SCA04EA.INI`. The old two-button menu is kept when the option is off.
- **P051 Start a mission directly — done.** A mission can be opened without
  the menus with any of these forms:

  ```sh
  vanillara -MISSION CMU01EA.INI -EASY
  vanillara -MISSION=CMU01EA.INI -HARD
  vanillara SCG01EA.INI -NORMAL
  ```

  `-EASY`, `-MEDIUM`, `-NORMAL` and `-HARD` select the same difficulty cases
  as the difficulty dialog. Without a difficulty switch the mission uses the
  normal defaults. A bare scenario file name is accepted when the file is
  available. Custom missions (`CMU*.INI`) load without a CD and skip the
  message digest check, like the expansion campaigns.

## Files changed

- `common/settings.h`, `common/settings.cpp`: `ExtendedMissionMenu` option.
- `redalert/expand.cpp`: extended tabbed mission dialog, custom mission
  scanning, mission-name display.
- `redalert/menus.cpp`: `Missions` main-menu button when the option is on;
  original layout and navigation otherwise.
- `redalert/init.cpp`: command line parsing for `-SKIRMISH`, `-LAN`,
  `-ANTMISSIONS`, `-MISSION`, difficulty switches and direct mission start.
- `redalert/scenario.cpp`, `redalert/function.h`, `redalert/saveload.cpp`:
  custom mission recognition, numbering, CD and digest handling, and return
  to the menu after a custom mission is won.
- `redalert/startup.cpp`: error box titles.
- `redalert/language.h`: help text for the new switches.

## Tests and manual verification

Automated checks run in this worktree (no build or game launch, which the
central build does):

- `git diff --check` (no whitespace errors).
- Source checks: `ExtendedMissionMenu` is initialized and read in
  `SettingsClass`, the two `Command & Conquer` box titles are gone, and the
  new command-line switches and dialog functions are referenced.

Manual verification for the central build:

1. Default (`ExtendedMissionMenu` absent or `no`): main menu still shows
   `Counterstrike Missions` and `Aftermath Missions` separately; expansion
   dialogs still show the side prefix; launching, starting and saving work as
   before.
2. Set `ExtendedMissionMenu=yes` in `REDALERT.INI` under `[Options]`. Main
   menu shows one `Missions` button; dialog has four tabs; `Counterstrike`
   and `Aftermath` list their missions without the side prefix; adding
   `CMU01EA.INI` (with `[Basic] Name=Test`) shows it on `Custom`; `Bonus`
   lists available ant missions; Up/Down wrap over the shorter main menu.
3. Run `vanillara -SKIRMISH -MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST` and check
   the skirmish menu opens; repeat with `-LAN` and `-ANTMISSIONS` (with
   Counterstrike installed). Check `-?` lists the switches.
4. Run `vanillara -MISSION CMU01EA.INI -EASY ...` and check the mission starts
   directly at Easy; repeat with `-NORMAL` and `-HARD`; check `-MISSION
   SCG01EA.INI` and a bare `SCG01EA.INI` argument. Win a custom mission and
   check the game returns to the main menu rather than entering campaign map
   selection.
5. Trigger the two startup error boxes (path too long / more than 20 command
   line arguments) and check their title is `Red Alert`.

## Limitations and partials

- Nothing could be compiled or run in this worker; only source checks were
  done. Target is MSVC x64 Debug vanilla RA.
- Grouped campaign progression (`NextMissionInCampaign` / `MapSelectA-C`) for
  custom missions is not implemented. A won custom mission returns to the
  main menu; the campaign map selection only knows the original campaigns.
- Tab captions (`Missions`, `Counterstrike`, `Aftermath`, `Custom`, `Bonus`)
  are English literals and are not translated in the German/French string
  tables. The original menus keep their existing translated strings.
- The custom tab checks 999 file names each time it is filled; this is simple
  and bounded, but opening the tab touches the file layer many times.
- Custom mission scenario numbers start at `CUSTOM_MISSION_BASE + n` (19 + n),
  as in the prior reference diff. They overlap expansion numbers, so custom
  missions are special-cased for CD, digest, save loading and win handling.
