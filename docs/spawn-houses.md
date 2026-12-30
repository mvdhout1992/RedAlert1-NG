# Red Alert Spawn houses

On a multiplayer map, `Spawn1` to `Spawn16` stand for whoever starts at waypoint 0 to 15. A
map can use them to give each start position its own objects, teams and triggers, even when
players choose their position or start on a random one. `Multi1` to `Multi16` are the players
themselves, wherever they start.

This is based on the Spawn houses of the CnCNet patches for Tiberian Sun. The code is in
`redalert/spawnhouse.cpp`. The Remastered DLL does not have it.

## Objects

Use the name as the owner in the `[UNITS]`, `[INFANTRY]`, `[STRUCTURES]`, `[SHIPS]` and
`[AIRCRAFT]` sections:

```ini
[UNITS]
0=Spawn1,2TNK,256,1810,64,Guard,None

[STRUCTURES]
0=Spawn1,POWR,256,1806,0,None,1,0
1=Spawn2,POWR,256,1838,0,None,1,0
```

Case does not matter. The objects are created after all other objects of the map, and before
the MCV and the starting units, which go around them.

## Triggers and teams

`[Trigs]` and `[TeamTypes]` use house numbers. `Spawn1` to `Spawn16` are 50 to 65:

| House | Number |
| --- | --- |
| `Spawn1` | 50 |
| `Spawn2` | 51 |
| ... | ... |
| `Spawn16` | 65 |

The numbers work for the house of a trigger or team, and for the house in an event or action
that needs one, such as "Entered by" or "All to Hunt". Tiberian Sun uses the same numbers for
its eight Spawn houses.

This trigger brings two heavy tanks to waypoint 30 for the player that starts at waypoint 0,
after 12 seconds:

```ini
[TeamTypes]
tnk1=50,0,7,0,1,30,-1,1,3TNK:2,0

[Trigs]
rnf1=0,50,0,0,13,-1,2,0,-1,0,7,0,-1,-1,0,-1,-1,0
```

## Start positions that nobody holds

- Objects are not created.
- Triggers do nothing, and teams are never created.
- In a trigger of another house, an event or action that names the position has no house. The
  events that check whether a house has something left, such as "Destroyed, All", are then true.
  "Entered by" never happens. Actions do nothing.

This is the same as for a `Multi` house without a player. In the Tiberian Sun patches, some of
these cases use the Neutral house instead.

Spectators never hold a position. Neither do players on a random location, which happens if the
map has fewer start waypoints than there are players. Nobody holds a position in single player
missions and in [co-op mode](coop-mode.md).

All players need a version of the game that has this. Older versions skip the objects, so the
game goes out of sync.
