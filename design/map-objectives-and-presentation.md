# Objectives and presentation: markers, HUD, messages, camera and cinematics

**Status:** proposed follow-on (MS2 v2), not implemented. It extends MS2 v1
objectives, messages and presentation actions from
[map-scripting.md](map-scripting.md) (sections 2.5, 2.7 and 2.8). Typed INI
only; `Version=1` maps keep v1 semantics. Presentation never writes simulation
state; control locks and HUD visibility flags are synchronized state.

Siblings: [map-trigger-logic.md](map-trigger-logic.md),
[map-events-and-conditions.md](map-events-and-conditions.md),
[map-actions.md](map-actions.md), [map-team-and-ai.md](map-team-and-ai.md),
[map-variables-and-campaigns.md](map-variables-and-campaigns.md),
[map-mission-examples.md](map-mission-examples.md).

## 1. Scope and conventions

v1 objectives are named Primary, Secondary or Bonus, owned by display houses,
with `Hidden`, `Active`, `Complete` and `Failed`; terminal states are final.
v1 presentation covers messages, sound, speech, music, reveal, movie and the
drop-zone flare. v2 adds objective ordering and marker links, map markers,
HUD timers/clocks/counters beyond the single v1 visible timer, message
substitution, object flash, generic waypoint animation, lighting presets,
camera centring, camera paths, camera and control locks, and cinematics with
safe skip and timeout. "For" in this document is a display-house filter
(`Players`, `Self`, concrete house) and only decides who sees the effect.

## 2. Catalogue

### 2.1 Objectives (v2 fields)

v1 `[MS2.Objective.<Name>]` fields stay (`Kind=Primary|Secondary|Bonus`, `For`,
`Title`, `Text`, `Initial`). v2 adds:

| Field | Values | Meaning |
| --- | --- | --- |
| `Order` | integer `0..999` | Display order among objectives for the same house; ties and absence fall back to `[MS2.Objectives]` declaration order. |
| `Marker` | marker name | Marker (2.2) shown automatically while the objective is `Active` for the objective's houses and hidden otherwise. |

Primary and secondary objectives are already distinguished by `Kind`; `Bonus`
remains optional. Terminal-state rules, `SetObjective` and `ObjectiveState`
are unchanged. Objective state is saved; display order and marker links are
load-time data.

### 2.2 Markers

```ini
[MS2.Markers]
Landing = Marker
Comms2 = Marker

[MS2.Marker.Landing]
At = Waypoint 10
Style = Objective
Label = Landing zone

[MS2.Marker.Comms2]
At = Tag RelayTwo
Style = Target
```

`At` is `Waypoint=<n>`, `Cell=x,y` or `Tag=<name>`; a tag marker follows the
live object and is hidden while the tag is dead. `Style=Objective|Warning|Target`
selects only the icon. `Label` is optional, at most 32 characters. Markers are
presentation-only: they never affect conditions. At most 64 markers.

| Action | Fields | Behaviour |
| --- | --- | --- |
| `ShowMarker` | `Marker`, `For?=Players`, `Seconds?=0`, `Blink?=no` | Shows the marker on the display houses' map/radar. `Seconds=0` shows it until `HideMarker`; a timed marker hides itself locally after the duration. |
| `HideMarker` | `Marker`, `For?=Players` | Hides a manual marker for those houses; objective-linked markers follow objective state. |

Manual marker visibility is presentation-only and not saved; objective-linked
markers are derived from saved objective state after load.

### 2.3 HUD timers and counters

v1 allows one `Visible=yes` timer on the existing mission-timer HUD. v2
replaces that limit with declared HUD items:

```ini
[MS2.HudItems]
SurvivalTimer = HudItem
WaveCounter = HudItem

[MS2.HudItem.SurvivalTimer]
Kind = Timer
Source = WaveClockTimer
Label = Next wave
For = Players
Visible = no

[MS2.HudItem.WaveCounter]
Kind = Counter
Source = WavesSurvived
Label = Waves
```

| Field | Values | Meaning |
| --- | --- | --- |
| `Kind` | `Timer`, `Clock`, `Counter` | `Timer` shows remaining `mm:ss` of a timer, `Clock` shows elapsed `mm:ss`, `Counter` shows the signed variable value. |
| `Source` | name of a timer, clock or variable | Must match `Kind`; validated. |
| `Label` | text, max 24 characters | Optional display label. |
| `For` | display houses, default `Players` | Who sees the item. |
| `Visible` | `yes` / `no` (default `no`) | Initial visibility. |
| `Order` | integer `0..99` | Vertical display order. |

`ShowHud` (`HudItem`, `For?`) and `HideHud` (`HudItem`, `For?`) toggle the
synchronized visibility flag; the rendered value itself is a local projection
of synchronized timer, clock or variable state. `Counter` shows house-scoped
variables of the receiving house in `PerPlayer`/`PerHouse` context. At most 32
HUD items. HUD items never change simulation state.

### 2.4 Variable substitution in messages

Message text in `[MS2.Messages]` may contain these placeholder tokens:

| Token | Replaced with |
| --- | --- |
| `{var:Name}` | Current value of variable `Name` as a signed decimal integer. A house-scoped variable uses the receiving house (the rule's instance house, or each house in the action's `House` target). |
| `{timer:Name}` | Remaining time of timer `Name` as `mm:ss`. |
| `{clock:Name}` | Elapsed time of clock `Name` as `mm:ss`. |

Example: `WaveIn = Wave {var:WavesSurvived}: next attack in {timer:WaveClockTimer}.`

- Names are validated against declared variables, timers and clocks; an
  unknown name or malformed token is a validation error. Message text without
  tokens is unchanged from v1.
- Substitution happens when the message is displayed for each receiving
  house, from synchronized state, so every peer computes identical text.
  House-scoped values are per receiver, not per sender.
- There are no expressions, arithmetic, formatting options, colour codes or
  nested tokens. Braces are reserved: literal `{` or `}` in a message is a
  validation error. The action in
  [map-actions.md](map-actions.md) needs no new field; `Message` selects the
  key and `House` selects receivers.

### 2.5 Flash, animation and lighting

| Action | Fields | Behaviour |
| --- | --- | --- |
| `FlashObject` | selector (`Tag`, `TagGroup` or `Region`+`House?`/`Class?`), `For?=Players`, `Count?=3` (1..10) | Presentation-only: flashes the selected objects' positions on the display houses' radar/minimap for `Count` blinks. Dead tags are skipped; no simulation effect and no radar required. |
| `PlayAnimation` | `Animation=<AnimType IniName>`, `At=Waypoint n` or `Cell x,y` or `Tag name` | Plays one existing RA1 animation (validated name) at the anchor cell; a tag follows the object's current cell. Pure presentation, no damage or condition effect. `DropZoneFlare` (v1) keeps its game-visible smoke. |
| `SetLighting` | `Preset=Default|Normal|Dusk|Night|Storm`, `FadeSeconds?=0` (0..30), `For?=Players` | Local palette/lighting presentation for the display houses. `Default` restores the map's own lighting. Not saved; after load the map default applies until the next action. Requires engine lighting support (section 4). |

### 2.6 Camera and controls

| Action | Fields | Behaviour |
| --- | --- | --- |
| `CentreCamera` | `For?=Players`, `At=Waypoint n` or `Cell x,y` or `Tag name` or `Region name`, `Seconds?=0` (0..30) | Moves the display houses' camera to the anchor (region: lowest-numbered cell). `Seconds=0` jumps instantly, otherwise pans over that time. Pure presentation. |
| `PlayCameraPath` | `Path=<name>`, `For?=Players`, `Skippable?` (inherits path field), `LockCamera?=no` | Plays a declared camera path locally for each display house. Dead-tag steps are skipped; a path with no valid step logs and ends. |
| `LockControls` | `For?=Players`, `Locked=yes|no` | Synchronized control lock: while locked, the display houses cannot issue unit, production or sell commands. Camera remains free unless also locked. The lock flag is simulation state (accepted-command filter), saved, and cleared automatically on mission result. |
| `LockCamera` | `For?=Players`, `Locked=yes|no` | Presentation camera lock for the local display houses at their current camera position; not saved and cleared on mission end or load. |

Camera paths are declared once:

```ini
[MS2.CameraPaths]
Intro = CameraPath

[MS2.CameraPath.Intro]
01 = Waypoint 12 Seconds=3
02 = Tag RadarDome Seconds=2
03 = Cell=30,20 Seconds=2
Loop = no
Skippable = yes
```

At most 32 paths, 32 steps each, `Seconds` 1..30 per step; each step is
`Waypoint=<n>`, `Tag=<name>` or `Cell=x,y` followed by `Seconds=<n>`.

### 2.7 Cinematics and skip safety

| Action | Fields | Behaviour |
| --- | --- | --- |
| `BeginCinematic` | `For?=Players`, `LockControls?=yes`, `LockCamera?=no`, `Skippable?=yes`, `Letterbox?=yes`, `MaxSeconds?=120` (1..300) | Starts a cinematic for the display houses: records which locks it acquires, applies them, optionally shows letterbox bars, and starts the mandatory safety timer `MaxSeconds`. A second `BeginCinematic` for the same house ends the previous one first. |
| `EndCinematic` | `For?=Players` | Ends the active cinematic for those houses: releases only the locks this cinematic acquired, clears letterbox, cancels camera paths and camera locks started by it. Separately acquired `LockControls`/`LockCamera` remain. |

- **Skip safety.** When `Skippable=yes`, the local skip input (Escape or the
  skip key) is converted into a skip request for the next simulation command
  phase. In single player it ends the cinematic and releases its control lock
  on that tick. In multiplayer all peers apply the first accepted skip request
  on the same tick, so control locks never diverge; camera, letterbox and path
  stop locally at once for the skipping peer. With `Skippable=no` skip input is
  ignored, and `MaxSeconds` ends the cinematic automatically as a final
  safety net. So no cinematic can hold controls forever, even if its ending
  rule never fires.
- **Mission end.** A committed `Win` or `Lose` ends every active cinematic for
  the affected side on that tick and clears all control locks for it.
- **Saves.** The synchronized control-lock flag and the cinematic acquisition
  record are saved. Letterbox, camera position, paths and camera locks are
  presentation and are not saved; loading treats running cinematic
  presentation as ended and releases the locks it had acquired, while
  independent control locks stay locked.

### 2.8 Caps and validation

Markers 64, HUD items 32, camera paths 32 (32 steps), labels 32 (markers) and
24 (HUD) characters, message text up to 255 characters after expansion,
`MaxSeconds` 1..300, `Seconds` bounds as listed. Errors: unknown
marker/HUD/path/animation/theme/variable/timer/clock, `HudItem.Source` kind
mismatch, malformed or unknown message token, literal brace, duplicate names.
Warnings: `ShowMarker` for a marker already bound to an objective, `CentreCamera`
without `LockCamera` during gameplay, cinematic with `LockControls=no`,
`SetLighting` when the engine reports no lighting support, unreachable
`EndCinematic`.

### 2.9 Example

```ini
[MS2.Variables]
WavesSurvived = Scope=Global, Initial=0, Min=0, Max=99

[MS2.Timers]
WaveClockTimer = Seconds=90, Start=Manual, Visible=no

[MS2.Tags]
RelayTwo = Cell=30,20

[MS2.Objectives]
HoldComms = Objective
[MS2.Objective.HoldComms]
Kind = Primary
For = Players
Order = 1
Marker = RelayTwo
Title = Hold the relay
Text = Keep the relay active. Wave {var:WavesSurvived}, next in {timer:WaveClockTimer}.
Initial = Active

[MS2.Messages]
WaveIncoming = Wave {var:WavesSurvived} incoming from the north.

[MS2.HudItems]
WaveClockHud = HudItem
[MS2.HudItem.WaveClockHud]
Kind = Timer
Source = WaveClockTimer
Label = Next wave
Order = 1

[MS2.Markers]
RelayTwo = Marker
[MS2.Marker.RelayTwo]
At = Tag RelayTwo
Style = Objective
Label = Relay Two

[MS2.CameraPaths]
RelayView = CameraPath
[MS2.CameraPath.RelayView]
01 = Tag RelayTwo Seconds=3
02 = Waypoint 14 Seconds=3
Loop = no
Skippable = yes

[MS2.Rule.WaveReveal]
For = Players
When = All
Condition.1.Type = TimerExpired
Condition.1.Timer = WaveClockTimer
Fire = Repeat
CooldownSeconds = 10
Priority = 40
Action.1.Type = BeginCinematic
Action.1.LockControls = yes
Action.1.LockCamera = yes
Action.1.Skippable = yes
Action.1.MaxSeconds = 12
Action.2.Type = PlayCameraPath
Action.2.Path = RelayView
Action.3.Type = FlashObject
Action.3.TagGroup = RelayDefence
Action.4.Type = Message
Action.4.Message = WaveIncoming
Action.5.Type = ShowMarker
Action.5.Marker = RelayTwo
Action.5.Seconds = 10
Action.6.Type = EndCinematic
```

The incoming wave pans the camera along the relay path with controls locked,
flashes the defending tags, announces the wave number and marks the relay.
The cinematic ends in the same rule, is skippable, and can never exceed 12
seconds even if `EndCinematic` were omitted.

## 3. References and provenance

Sources are those in [map-scripting.md](map-scripting.md#3-references-and-lessons);
no additional provenance is claimed.

- **Westwood/EA 2D titles (Red Alert 2 / Yuri's Revenge, Tiberian Sun).**
  FinalAlert 2 `FAData.ini` lists text trigger, play movie, reveal and related
  actions; FinalSun `FSData.ini` lists TS actions and parameter types. Used
  for the typeless text presentation and the separation between gameplay and
  display; RA2/YR-only cinematic features are not claimed for RA1.
- **Generals: Zero Hour.** World Builder and script sources show objectives,
  named waypoints/zones, camera actions and scripted cinematics with typed
  parameters. Used for objective markers, camera paths and the cinematic
  begin/end shape; no Generals format or API is copied.
- **Command & Conquer 3: Kane's Wrath.** Its World Builder and in-editor help
  document objectives and named waypoint/zone scripting in a 3D title. Used
  only as a design example of objective-centric map presentation; nothing
  engine-specific is claimed for RA1.
- **OpenRA.** Conditions and Mapping pages separate named map entities from
  the map rules. Used for linking objectives to named markers instead of
  coordinates; OpenRA Lua is not adopted.
- **Ares.** Documentation of spotlight/EMP events and trigger actions shows
  presentation effects mixed with gameplay state. Used for the rule that
  presentation actions are queued and never feed simulation state.
- **Phobos.** AI Scripting and Mapping documentation adds mission-timer
  properties and other actions and warns about vanilla compatibility. Used
  for the HUD timer/counter extension and the opt-in version gate; Phobos IDs
  are not reused.
- **Vinifera.** Mapping documentation describes enhanced text triggers with
  variable templates. Used for `{var:...}` substitution, restricted to typed
  tokens without expressions or arbitrary string evaluation.
- **RedAlert1-NG legacy engine.** The mission timer actions, text triggers,
  movie, reveal and waypoint flare in
  [map-scripting.md](map-scripting.md#14-action-catalogue) are the v1
  behaviours being extended; the legacy `PlayerPtr` assumptions in reveal and
  shroud actions are replaced by explicit display-house fields.

## 4. Engine dependencies

- Objective list rendering with `Order` and marker links; HUD item renderer
  for timers, clocks and counters; replacement of the single-visible-timer
  restriction; saved HUD visibility flags.
- Marker overlay on map and radar; flash highlight; generic animation spawn
  at a cell; message token expansion at display time per receiving house.
- Camera pan, path playback, camera lock and letterbox hook; lighting presets
  need palette/ambient hooks that dfd6a58 does not currently expose, so
  `SetLighting` is catalogue-gated on engine capability and otherwise
  rejected at validation.
- Synchronized control-lock flag in command acceptance, saved in the MS2
  chunk; local skip request routed through the simulation command phase;
  automatic release on mission result.
- Objective and HUD text are display projections only; no presentation call
  occurs during condition evaluation.

## 5. Acceptance checks

1. Objective `Order` controls the display order, and an objective with
   `Marker` shows the marker while `Active` and hides it on `Complete` or
   `Failed`, including after save/load.
2. `ShowMarker Seconds=10` hides after ten seconds locally; `HideMarker`
   hides a manual marker; a tag marker follows the object and disappears when
   the tag dies.
3. A `Timer`, `Clock` and `Counter` HUD item each render from their source;
   `ShowHud`/`HideHud` toggle synchronized visibility saved across reload;
   `Counter` shows each receiver's own house-scoped variable in co-op.
4. `{var:WavesSurvived}` expands per receiving house; `{timer:X}` and
   `{clock:Y}` render `mm:ss`; unknown names, malformed tokens and literal
   braces fail validation; text without tokens is unchanged.
5. `FlashObject` and `PlayAnimation` have no simulation effect and do not
   change any condition result; invalid animation names fail validation.
6. `CentreCamera Seconds=0` jumps and `Seconds=5` pans; `PlayCameraPath`
   skips dead-tag steps and stops when `EndCinematic` runs; camera-only
   effects never block commands.
7. `LockControls Locked=yes` rejects unit and production commands from the
   display houses, is saved, and is cleared on `Win`/`Lose`; `LockCamera`
   does not affect other peers or simulation.
8. `BeginCinematic` with skip ends on the tick a skip request is accepted and
   releases only its own locks; `Skippable=no` ignores skip and ends at
   `MaxSeconds`; `Win` during a cinematic ends it and clears locks; on load a
   pending cinematic is ended and its acquired locks are released.
9. In two-player co-op a cinematic started by the host and skipped by the
   guest releases control locks for both peers on the same tick and never
   changes variable, timer or rule state.
