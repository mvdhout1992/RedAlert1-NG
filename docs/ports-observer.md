# Observer / spectator ports

Status of the checklist entries in this worktree. These changes only affect spectator
statistics drawing; vanilla gameplay, timings, random calls, saves, network layout and
non-spectator interfaces are unchanged.

## P018 - New statistics panel (implemented)

The spectator sidebar statistics panel (`Draw_Live_Statistics` in `redalert/sidebar.cpp`)
shows the destroyed buildings of every player separately and the owned/killed counts
for each category (Vehicle/Infantry/Building/Aircraft). The building count uses the
`HouseClass::DestroyedBuildings` tracker, which is the field the game increments when a
building is destroyed. The counts expose only information spectators can already see.

With the local display option `[Options] SpectatorTypes=yes` in `redalert.ini` the panel
shows a per-unit-type breakdown instead: for each player a name line and one line per
unit type with alive/killed counts (`Name alive/killed`), paged every five seconds when
the lines do not fit. The option defaults to **no**, only affects the local spectator
drawing in `redalert/sidebar.cpp`, and reuses the existing per-type counters in
`HouseClass` (`UnitTotals`/`DestroyedUnits` and the infantry, building and aircraft
equivalents) that the statistics file already reports. No tracking, serialized state,
save or network data changes, and it is drawn only when `Has_Live_Statistics()` is true,
over the same non-spectator player list the panel already showed, so it reveals only
spectator-visible information.

## P021 - Spectator cards (implemented, opt-in)

Default behaviour is exactly the previous compact owned/killed panel. With the local
display option `[Options] SpectatorCards=yes` in `redalert.ini` each player gets a card
showing the player name in their colour, units alive, units killed and buildings
destroyed. If there are more cards than fit, they page every five seconds. Observers no
longer draw or process the production strips and repair/sell/map buttons.

## P024 - Spectator house (existing explicit synced opt-in)

Spectators use the existing `Multi1` to `Multi16` houses; the range of serialized houses
is not changed and spectators are not assigned to the Neutral house. The explicit opt-in
is `[MultiN] IsSpectator=yes` in the shared `spawn.ini` for a network or co-op game, or
`[Settings] IsSpectator=yes` for a local skirmish. It defaults to **no**, so existing
matches are unchanged. `SpawnerClass::Read_Houses` reads `[MultiN] IsSpectator` in
`Start`, `Start_Playback` and `Start_Lobby`, and `Shareable_Settings` keeps it (it only
redacts `Ip=` values), so every client and replay of that match reads the same value.
A spectator house is marked `IsDefeated` from the start, gets no start waypoint or
starting objects, starts at the center of the map and sees the observer interface. It
still takes part in house assignment and its normal serialized state, so no class
layout changed. No new `spawner.cpp` changes were needed for this entry; the earlier
forced Neutral assignment stays removed.

## Manual verification

1. Start a network game with one `IsSpectator=yes` house in `spawn.ini` and one normal
   player; confirm the spectator sees the original compact statistics panel and no
   production icons or buttons.
2. Set `[Options] SpectatorCards=yes` in `redalert.ini`; confirm the card panel with
   units alive, units killed and destroyed buildings is shown, and that the destroyed
   building count matches buildings killed by that player.
3. Confirm non-spectator players have the original sidebar, production icons and
   controls unchanged.
