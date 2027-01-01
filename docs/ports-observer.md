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

## P021 - Spectator cards (implemented, opt-in)

Default behaviour is exactly the previous compact owned/killed panel. With the local
display option `[Options] SpectatorCards=yes` in `redalert.ini` each player gets a card
showing the player name in their colour, units alive, units killed and buildings
destroyed. If there are more cards than fit, they page every five seconds. Observers no
longer draw or process the production strips and repair/sell/map buttons.

## P024 - Spectator house (not ported)

The previous attempt forced the neutral side on spectators. It was reverted because it
changed legacy matches without an explicit synced spawn setting. No `spawner.cpp`
changes remain from this group. P024 needs an explicit, synced opt-in before it can be
implemented safely.

## Manual verification

1. Start a network game with one `IsSpectator=yes` house in `spawn.ini` and one normal
   player; confirm the spectator sees the original compact statistics panel and no
   production icons or buttons.
2. Set `[Options] SpectatorCards=yes` in `redalert.ini`; confirm the card panel with
   units alive, units killed and destroyed buildings is shown, and that the destroyed
   building count matches buildings killed by that player.
3. Confirm non-spectator players have the original sidebar, production icons and
   controls unchanged.
