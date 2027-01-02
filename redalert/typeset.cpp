// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#include "function.h"
#include "typeset.h"

template <class F> void HouseTrackingClass::For_Each(F function)
{
    function(BScan.Bits);
    function(ActiveBScan.Bits);
    function(OldBScan.Bits);
    function(UScan.Bits);
    function(ActiveUScan.Bits);
    function(OldUScan.Bits);
    function(IScan.Bits);
    function(ActiveIScan.Bits);
    function(OldIScan.Bits);
    function(AScan.Bits);
    function(ActiveAScan.Bits);
    function(OldAScan.Bits);
    function(VScan.Bits);
    function(ActiveVScan.Bits);
    function(OldVScan.Bits);
    function(BQuantity.Counts);
    function(UQuantity.Counts);
    function(IQuantity.Counts);
    function(AQuantity.Counts);
    function(VQuantity.Counts);
}

struct ClearItems
{
    template <class T> void operator()(std::vector<T>& items)
    {
        items.clear();
    }
};

struct SaveItems
{
    Pipe& Output;

    template <class T> void operator()(std::vector<T>& items)
    {
        int count = (int)items.size();
        Output.Put(&count, sizeof(count));
        if (count > 0) {
            Output.Put(items.data(), count * (int)sizeof(T));
        }
    }
};

struct LoadItems
{
    Straw& Input;
    bool& IsLoaded;

    template <class T> void operator()(std::vector<T>& items)
    {
        items.clear();
        int count = 0;
        if (!IsLoaded || Input.Get(&count, sizeof(count)) != sizeof(count) || count < 0 || count > MAX_TYPES) {
            IsLoaded = false;
            return;
        }
        items.resize(count);
        int size = count * (int)sizeof(T);
        if (size > 0 && Input.Get(items.data(), size) != size) {
            IsLoaded = false;
        }
    }
};

void HouseTrackingClass::Clear(void)
{
    For_Each(ClearItems());
}

void HouseTrackingClass::Save(Pipe& pipe) const
{
    SaveItems save = {pipe};
    const_cast<HouseTrackingClass*>(this)->For_Each(save);
}

bool HouseTrackingClass::Load(Straw& straw)
{
    bool is_loaded = true;
    LoadItems load = {straw, is_loaded};
    For_Each(load);
    return (is_loaded);
}
