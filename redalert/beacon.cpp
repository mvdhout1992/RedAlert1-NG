// TiberianDawn.DLL and RedAlert.dll and corresponding source code is free
// software: you can redistribute it and/or modify it under the terms of
// the GNU General Public License as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version.

// TiberianDawn.DLL and RedAlert.dll and corresponding source code is distributed
// in the hope that it will be useful, but with permitted additional restrictions
// under Section 7 of the GPL. See the GNU General Public License in LICENSE.TXT
// distributed with this program. You should have received a copy of the
// GNU General Public License along with permitted additional restrictions
// with this program. If not, see https://github.com/electronicarts/CnC_Remastered_Collection

#include "function.h"
#include "beacon.h"
#include "hotkeys.h"
#include "common/pipe.h"
#include "common/straw.h"
#include <stdint.h>

#ifndef REMASTER_BUILD

static int const MAX_BEACONS_PER_HOUSE = 3;
static int const BEACON_ANIMATION_START = 0;
static int const BEACON_LOOP_START = 72;
static int const BEACON_LOOP_END = 91;
static int const BEACON_FRAMES_PER_PICTURE = 2;

/*
** The beacons of every house are the same on all computers. They are static data, so they are
** not saved with the game objects and do not enter the sync checksum.
*/
struct HouseBeaconsType
{
    int Count;
    CELL Cells[MAX_BEACONS_PER_HOUSE];
    uint32_t Frames[MAX_BEACONS_PER_HOUSE];
};

static HouseBeaconsType HouseBeacons[HOUSE_COUNT];
static bool IsPlacing = false;
static bool HasSelection = false;
static HousesType SelectedHouse = HOUSE_NONE;
static CELL SelectedCell = -1;
static bool WasVisible[HOUSE_COUNT];

static bool Is_Valid_House(HousesType house)
{
    return ((int)house >= HOUSE_FIRST && (int)house < HOUSE_COUNT);
}

/*
** Spectators and replay viewers look through PlayerPtr too.
*/
bool Beacon_Is_Visible(HousesType beaconHouse)
{
    if (PlayerPtr == NULL || !Is_Valid_House(beaconHouse)) {
        return false;
    }
    HouseClass* house = HouseClass::As_Pointer(beaconHouse);
    if (house == NULL || !house->IsActive || house->IsDefeated) {
        return false;
    }
    if (house == PlayerPtr) {
        return true;
    }
    return (house->Is_Ally(PlayerPtr) && PlayerPtr->Is_Ally(house));
}

static int Count_Beacons(HousesType house)
{
    if (!Is_Valid_House(house)) {
        return 0;
    }
    return HouseBeacons[house].Count;
}

static int Find_Beacon(HousesType house, CELL cell)
{
    if (!Is_Valid_House(house)) {
        return -1;
    }
    HouseBeaconsType const& entry = HouseBeacons[house];
    for (int index = 0; index < entry.Count; index++) {
        if (entry.Cells[index] == cell) {
            return index;
        }
    }
    return -1;
}

static bool Is_Near_Cell(CELL first, CELL second)
{
    int const dx = Cell_X(first) - Cell_X(second);
    int const dy = Cell_Y(first) - Cell_Y(second);
    return (dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1);
}

static bool Is_Valid_Cell_XY(int x, int y)
{
    return (x >= 0 && x < MAP_CELL_W && y >= 0 && y < MAP_CELL_H);
}

/*
** A beacon smoke shape covers the cell and the cells around it.
*/
static void Flag_Beacon_Cells(CELL cell)
{
    static short const one[] = {0, REFRESH_EOL};
    if (!Map.In_Radar(cell)) {
        return;
    }
    int const cellx = Cell_X(cell);
    int const celly = Cell_Y(cell);
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            int const x = cellx + dx;
            int const y = celly + dy;
            if (!Is_Valid_Cell_XY(x, y)) {
                continue;
            }
            CELL const other = (CELL)(x + y * MAP_CELL_W);
            if (Map.In_Radar(other)) {
                Map.Refresh_Cells(other, one);
            }
        }
    }
}

static void Refresh_Beacon_Radar(CELL cell)
{
    if (!Map.In_Radar(cell)) {
        return;
    }
    int const cellx = Cell_X(cell);
    int const celly = Cell_Y(cell);
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            int const x = cellx + dx;
            int const y = celly + dy;
            if (!Is_Valid_Cell_XY(x, y)) {
                continue;
            }
            CELL const other = (CELL)(x + y * MAP_CELL_W);
            if (Map.In_Radar(other)) {
                Map.Radar_Pixel(other);
            }
        }
    }
}

static void Clear_Selection(void)
{
    HasSelection = false;
    SelectedHouse = HOUSE_NONE;
    SelectedCell = -1;
}

void Beacon_Clear(void)
{
    for (int house = 0; house < HOUSE_COUNT; house++) {
        HouseBeacons[house] = HouseBeaconsType();
        WasVisible[house] = false;
    }
    IsPlacing = false;
    Clear_Selection();
}

bool Beacon_Is_Placing(void)
{
    return IsPlacing;
}

void Beacon_Cancel_Placement(void)
{
    IsPlacing = false;
}

void Beacon_Toggle_Placement(void)
{
    if (IsPlacing) {
        IsPlacing = false;
        Map.Set_Default_Mouse(MOUSE_NORMAL, Map.IsSmall);
        return;
    }
    if (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) {
        Hotkey_Message("Beacons are only for network games");
        return;
    }
    if (PlayerPtr == NULL) {
        return;
    }
    if (Count_Beacons(PlayerPtr->Class->House) >= MAX_BEACONS_PER_HOUSE) {
        Hotkey_Message("You already have three beacons");
        return;
    }
    IsPlacing = true;
    Hotkey_Message("Click where the beacon should go");
}

void Beacon_Place_At(CELL cell)
{
    OutList.Add(EventClass(EventClass::BEACON_PLACE, cell));
    IsPlacing = false;
    Map.Set_Default_Mouse(MOUSE_NORMAL, Map.IsSmall);
}

bool Beacon_Delete_Key(void)
{
    if (!HasSelection) {
        return false;
    }
    if (Find_Beacon(SelectedHouse, SelectedCell) < 0) {
        Clear_Selection();
        return false;
    }
    CELL const cell = SelectedCell;
    OutList.Add(EventClass(EventClass::BEACON_DELETE, cell));
    Clear_Selection();
    return true;
}

bool Beacon_Select(CELL cell)
{
    if (PlayerPtr == NULL) {
        return false;
    }
    HousesType const own = PlayerPtr->Class->House;
    if (!Beacon_Is_Visible(own)) {
        return false;
    }

    HouseBeaconsType const& entry = HouseBeacons[own];
    int found = -1;
    int nearest = -1;
    for (int index = 0; index < entry.Count; index++) {
        if (entry.Cells[index] == cell) {
            found = index;
            break;
        }
        if (nearest < 0 && Is_Near_Cell(entry.Cells[index], cell)) {
            nearest = index;
        }
    }
    if (found < 0) {
        found = nearest;
    }
    if (found < 0) {
        return false;
    }

    CELL const newCell = entry.Cells[found];
    if (!HasSelection || SelectedHouse != own || SelectedCell != newCell) {
        CELL const oldCell = SelectedCell;
        bool const hadSelection = HasSelection;
        HasSelection = true;
        SelectedHouse = own;
        SelectedCell = newCell;
        if (hadSelection) {
            Flag_Beacon_Cells(oldCell);
        }
        Flag_Beacon_Cells(newCell);
    }
    return true;
}

void Beacon_Deselect(void)
{
    if (!HasSelection) {
        return;
    }
    CELL const cell = SelectedCell;
    Clear_Selection();
    Flag_Beacon_Cells(cell);
}

void Beacon_Place_Event(HouseClass* sender, CELL cell)
{
    if (sender == NULL || !sender->IsActive) {
        return;
    }
    HousesType const house = sender->Class->House;
    if (!Is_Valid_House(house) || !Map.In_Radar(cell)) {
        return;
    }
    HouseBeaconsType& entry = HouseBeacons[house];
    if (entry.Count >= MAX_BEACONS_PER_HOUSE || Find_Beacon(house, cell) >= 0) {
        return;
    }
    entry.Cells[entry.Count] = cell;
    entry.Frames[entry.Count] = (uint32_t)Frame;
    entry.Count++;

    if (!Beacon_Is_Visible(house)) {
        return;
    }
    Refresh_Beacon_Radar(cell);
    Hotkey_Add_Radar_Event(cell);
    if (PlayerPtr != NULL && sender != PlayerPtr) {
        char text[128];
        snprintf(text, sizeof(text), "%s placed a beacon", sender->IniName);
        Session.Messages.Add_Message(NULL,
                                     0,
                                     text,
                                     sender->RemapColor,
                                     TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                     TICKS_PER_MINUTE * Rule.MessageDelay);
        Map.Flag_To_Redraw(false);
    }
}

void Beacon_Delete_Event(HouseClass* sender, CELL cell)
{
    if (sender == NULL || !sender->IsActive) {
        return;
    }
    HousesType const house = sender->Class->House;
    if (!Is_Valid_House(house) || !Map.In_Radar(cell)) {
        return;
    }
    int const index = Find_Beacon(house, cell);
    if (index < 0) {
        return;
    }

    bool const wasVisible = Beacon_Is_Visible(house);
    HouseBeaconsType& entry = HouseBeacons[house];
    for (int move = index; move < entry.Count - 1; move++) {
        entry.Cells[move] = entry.Cells[move + 1];
        entry.Frames[move] = entry.Frames[move + 1];
    }
    entry.Count--;
    entry.Cells[entry.Count] = -1;
    entry.Frames[entry.Count] = 0;

    if (HasSelection && SelectedHouse == house && SelectedCell == cell) {
        Clear_Selection();
    }
    if (wasVisible) {
        Refresh_Beacon_Radar(cell);
        Flag_Beacon_Cells(cell);
    }
}

/*
** Two frames of the game per picture. The first 72 pictures play once, then 72 to 91 loop.
*/
static int Beacon_Frame(uint32_t start)
{
    uint32_t const current = (uint32_t)Frame;
    uint32_t const elapsed = (current >= start) ? current - start : 0;
    uint32_t const step = elapsed / BEACON_FRAMES_PER_PICTURE;
    if (step < (uint32_t)BEACON_LOOP_START) {
        return (int)(BEACON_ANIMATION_START + step);
    }
    uint32_t const loop = BEACON_LOOP_END - BEACON_LOOP_START + 1;
    return BEACON_LOOP_START + (int)((step - BEACON_LOOP_START) % loop);
}

void Beacon_Draw(void)
{
    void const* shapefile = MFCD::Retrieve("SMOKLAND.SHP");
    if (shapefile != NULL) {
        for (int h = HOUSE_FIRST; h < HOUSE_COUNT; h++) {
            HousesType const houseType = (HousesType)h;
            if (!Beacon_Is_Visible(houseType)) {
                continue;
            }
            HouseClass* house = HouseClass::As_Pointer(houseType);
            if (house == NULL) {
                continue;
            }
            void const* remap = house->Remap_Table(false, REMAP_NORMAL);
            HouseBeaconsType const& entry = HouseBeacons[h];
            for (int index = 0; index < entry.Count; index++) {
                int x;
                int y;
                if (!Map.Coord_To_Pixel(Cell_Coord(entry.Cells[index]), x, y)) {
                    continue;
                }
                CC_Draw_Shape(shapefile,
                              Beacon_Frame(entry.Frames[index]),
                              x,
                              y,
                              WINDOW_TACTICAL,
                              SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_FADING,
                              remap,
                              NULL,
                              DIR_N);
            }
        }
    }

    if (HasSelection && Beacon_Is_Visible(SelectedHouse)) {
        HouseClass* house = HouseClass::As_Pointer(SelectedHouse);
        if (house != NULL) {
            COORDINATE const coord = Coord_Whole(Cell_Coord(SelectedCell));
            int x;
            int y;
            if (Map.Coord_To_Pixel(coord, x, y)) {
                unsigned char const color = ColorRemaps[house->RemapColor].Bar;
                LogicPage->Draw_Rect(Map.TacPixelX + x,
                                     Map.TacPixelY + y,
                                     Map.TacPixelX + x + CELL_PIXEL_W - 1,
                                     Map.TacPixelY + y + CELL_PIXEL_H - 1,
                                     color);
            }
        }
    }
}

void Beacon_Flag_AI(void)
{
    static short const one[] = {0, REFRESH_EOL};
    for (int h = HOUSE_FIRST; h < HOUSE_COUNT; h++) {
        HousesType const houseType = (HousesType)h;
        HouseBeaconsType const& entry = HouseBeacons[h];
        bool const is_visible = Beacon_Is_Visible(houseType);

        /*
        ** Beacons appear or disappear when an alliance changes or a player is defeated.
        */
        if (is_visible != WasVisible[h]) {
            WasVisible[h] = is_visible;
            for (int index = 0; index < entry.Count; index++) {
                Flag_Beacon_Cells(entry.Cells[index]);
                Refresh_Beacon_Radar(entry.Cells[index]);
            }
        }
        if (!is_visible) {
            continue;
        }
        for (int index = 0; index < entry.Count; index++) {
            CELL const cell = entry.Cells[index];
            if (!Map.In_Radar(cell)) {
                continue;
            }

            /*
            ** Only flag cells when the beacon is in view, so that a beacon out of view costs
            ** nothing.
            */
            int const cellx = Cell_X(cell);
            int const celly = Cell_Y(cell);
            bool in_view = false;
            for (int dy = -1; dy <= 1 && !in_view; dy++) {
                for (int dx = -1; dx <= 1 && !in_view; dx++) {
                    int const x = cellx + dx;
                    int const y = celly + dy;
                    if (!Is_Valid_Cell_XY(x, y)) {
                        continue;
                    }
                    CELL const other = (CELL)(x + y * MAP_CELL_W);
                    if (Map.In_Radar(other) && Map.In_View(other)) {
                        in_view = true;
                    }
                }
            }
            if (!in_view) {
                continue;
            }
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    int const x = cellx + dx;
                    int const y = celly + dy;
                    if (!Is_Valid_Cell_XY(x, y)) {
                        continue;
                    }
                    CELL const other = (CELL)(x + y * MAP_CELL_W);
                    if (Map.In_Radar(other)) {
                        Map.Refresh_Cells(other, one);
                    }
                }
            }
        }
    }
}

bool Beacon_Radar_Color(CELL cell, unsigned char& color)
{
    for (int h = HOUSE_FIRST; h < HOUSE_COUNT; h++) {
        HousesType const houseType = (HousesType)h;
        if (!Beacon_Is_Visible(houseType)) {
            continue;
        }
        HouseBeaconsType const& entry = HouseBeacons[h];
        for (int index = 0; index < entry.Count; index++) {
            if (!Is_Near_Cell(entry.Cells[index], cell)) {
                continue;
            }
            HouseClass* house = HouseClass::As_Pointer(houseType);
            if (house == NULL) {
                continue;
            }
            color = ColorRemaps[house->RemapColor].Bar;
            return true;
        }
    }
    return false;
}

/*
** Saving. The block has a magic number and its size, so that more data can be added to it
** later.
*/
static uint32_t const BEACON_SAVE_MAGIC = 0x31485259u;
static uint32_t const BEACON_SAVE_VERSION = 1;
static uint32_t const BEACON_SAVE_MAX_SIZE = 64 * 1024;

static void Discard_Bytes(Straw& straw, uint32_t size)
{
    char buffer[128];
    while (size > 0) {
        uint32_t const chunk = (size < (uint32_t)sizeof(buffer)) ? size : (uint32_t)sizeof(buffer);
        int const got = straw.Get(buffer, (int)chunk);
        if (got <= 0) {
            break;
        }
        size -= (uint32_t)got;
        if ((uint32_t)got < chunk) {
            break;
        }
    }
}

void Beacon_Save(Pipe& pipe)
{
    uint32_t count = 0;
    for (int house = 0; house < HOUSE_COUNT; house++) {
        count += (uint32_t)HouseBeacons[house].Count;
    }
    uint32_t const size = 8 + count * 12;

    pipe.Put(BEACON_SAVE_MAGIC);
    pipe.Put(size);
    pipe.Put(BEACON_SAVE_VERSION);
    pipe.Put(count);
    for (int house = 0; house < HOUSE_COUNT; house++) {
        HouseBeaconsType const& entry = HouseBeacons[house];
        for (int index = 0; index < entry.Count; index++) {
            pipe.Put((uint32_t)house);
            pipe.Put((uint32_t)(int)entry.Cells[index]);
            pipe.Put(entry.Frames[index]);
        }
    }
}

bool Beacon_Load(Straw& straw, bool snapshot)
{
    /*
    ** A snapshot only replaces the beacons, not what the player is doing with them.
    */
    if (snapshot) {
        for (int house = 0; house < HOUSE_COUNT; house++) {
            HouseBeacons[house] = HouseBeaconsType();
        }
    } else {
        Beacon_Clear();
    }

    uint32_t magic = 0;
    if (!straw.Get(magic) || magic != BEACON_SAVE_MAGIC) {
        return false;
    }
    uint32_t size = 0;
    if (!straw.Get(size) || size < 8 || size > BEACON_SAVE_MAX_SIZE) {
        return false;
    }

    uint32_t version = 0;
    if (!straw.Get(version)) {
        return false;
    }
    if (version != BEACON_SAVE_VERSION) {
        Discard_Bytes(straw, size - 4);
        return true;
    }

    uint32_t count = 0;
    if (!straw.Get(count)) {
        return false;
    }
    uint32_t const max_count = (uint32_t)(HOUSE_COUNT * MAX_BEACONS_PER_HOUSE);
    if (count > max_count || 8 + count * 12 > size) {
        Discard_Bytes(straw, size - 8);
        return true;
    }

    for (uint32_t index = 0; index < count; index++) {
        uint32_t houseValue = 0;
        uint32_t cellValue = 0;
        uint32_t frameValue = 0;
        if (!straw.Get(houseValue) || !straw.Get(cellValue) || !straw.Get(frameValue)) {
            return false;
        }
        if (houseValue >= (uint32_t)HOUSE_COUNT || cellValue > 0x7FFF) {
            continue;
        }
        HousesType const house = (HousesType)houseValue;
        if (!Is_Valid_House(house) || HouseClass::As_Pointer(house) == NULL) {
            continue;
        }
        if (frameValue > (uint32_t)Frame) {
            continue;
        }
        CELL const cell = (CELL)cellValue;
        if (!Map.In_Radar(cell)) {
            continue;
        }
        HouseBeaconsType& entry = HouseBeacons[house];
        if (entry.Count >= MAX_BEACONS_PER_HOUSE || Find_Beacon(house, cell) >= 0) {
            continue;
        }
        entry.Cells[entry.Count] = cell;
        entry.Frames[entry.Count] = frameValue;
        entry.Count++;
    }

    uint32_t const used = 8 + count * 12;
    if (size > used) {
        Discard_Bytes(straw, size - used);
    }
    return true;
}

#endif
