// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#include "function.h"
#include "cellpack.h"
#include "lcwpipe.h"
#include "lcwstraw.h"
#include "xpipe.h"
#include "xstraw.h"

static unsigned char const NARROW_NONE = 255;
static unsigned short const WIDE_NONE = MAX_TYPES;

CellPackClass::CellPackClass(void)
    : Types(MAP_CELL_TOTAL, -1)
    , Data(MAP_CELL_TOTAL, 0)
{
}

bool CellPackClass::Read(CCINIClass const& ini, char const* section, bool is_wide, bool has_data)
{
    int len = ini.Get_UUBlock(section, _staging_buffer, sizeof(_staging_buffer));
    if (len <= 0) {
        return (false);
    }

    BufferStraw straw(_staging_buffer, len);
    LCWStraw uncomp(LCWStraw::DECOMPRESS);
    uncomp.Get_From(&straw);

    for (int cell = 0; cell < MAP_CELL_TOTAL; cell++) {
        if (is_wide) {
            unsigned short number = htole16(WIDE_NONE);
            uncomp.Get(&number, sizeof(number));
            number = le16toh(number);
            Types[cell] = (number == WIDE_NONE) ? -1 : number;
        } else {
            unsigned char number = NARROW_NONE;
            uncomp.Get(&number, sizeof(number));
            Types[cell] = (number == NARROW_NONE) ? -1 : number;
        }
    }
    if (has_data) {
        uncomp.Get(Data.data(), (int)Data.size());
    }
    return (true);
}

void CellPackClass::Write(CCINIClass& ini, char const* section, bool is_wide, bool has_data) const
{
    BufferPipe pipe(_staging_buffer, sizeof(_staging_buffer));
    LCWPipe comp(LCWPipe::COMPRESS);
    comp.Put_To(&pipe);

    int total = 0;
    for (int cell = 0; cell < MAP_CELL_TOTAL; cell++) {
        int type = Types[cell];
        if (is_wide) {
            unsigned short number = htole16((type < 0 || type >= WIDE_NONE) ? WIDE_NONE : (unsigned short)type);
            total += comp.Put(&number, sizeof(number));
        } else {
            unsigned char number = (type < 0 || type >= NARROW_NONE) ? NARROW_NONE : (unsigned char)type;
            total += comp.Put(&number, sizeof(number));
        }
    }
    if (has_data) {
        total += comp.Put(Data.data(), (int)Data.size());
    }
    if (total) {
        ini.Put_UUBlock(section, _staging_buffer, total);
    }
}

static bool Is_New_Global(TEventClass const& event)
{
    return ((event.Event == TEVENT_GLOBAL_SET || event.Event == TEVENT_GLOBAL_CLEAR)
            && event.Data.Value >= OLD_GLOBAL_COUNT);
}

static bool Is_New_Global(TActionClass const& action)
{
    return ((action.Action == TACTION_SET_GLOBAL || action.Action == TACTION_CLEAR_GLOBAL)
            && action.Data.Value >= OLD_GLOBAL_COUNT);
}

/*
**	A map keeps the format that it has, since the globals work differently in the newer one. It also gets the newer
**	format if an overlay number needs it, and if a new map uses globals that the older one does not have.
*/
int Map_Format_To_Write(void)
{
    if (NewINIFormat >= CELL_PACK_FORMAT) {
        return (CELL_PACK_FORMAT);
    }
    for (CELL cell = 0; cell < MAP_CELL_TOTAL; cell++) {
        if (Map[cell].Overlay >= NARROW_NONE) {
            return (CELL_PACK_FORMAT);
        }
    }
    if (NewINIFormat == 0) {
        for (int index = 0; index < TriggerTypes.Count(); index++) {
            TriggerTypeClass const* trigger = TriggerTypes.Ptr(index);
            if (Is_New_Global(trigger->Event1) || Is_New_Global(trigger->Event2) || Is_New_Global(trigger->Action1)
                || Is_New_Global(trigger->Action2)) {
                return (CELL_PACK_FORMAT);
            }
        }
    }
    return (3);
}

/*
**	The format of a map file that is being written.
*/
int Written_Map_Format(CCINIClass const& ini)
{
    return (ini.Get_Int("Basic", "NewINIFormat", 3));
}
