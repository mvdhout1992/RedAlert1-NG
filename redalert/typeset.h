// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#ifndef TYPESET_H
#define TYPESET_H

#include <initializer_list>
#include <vector>

class Pipe;
class Straw;

/*
**	A set of type numbers. It grows with the highest number in it. Objects that are saved as raw memory can't
**	contain it.
*/
template <class T> class TypeSetClass
{
public:
    void Clear(void)
    {
        Bits.assign(Bits.size(), 0);
    }

    void Add(T type)
    {
        if ((int)type < 0) {
            return;
        }
        size_t index = (int)type / 32;
        if (index >= Bits.size()) {
            Bits.resize(index + 1, 0);
        }
        Bits[index] |= 1U << ((int)type % 32);
    }

    bool Has(T type) const
    {
        size_t index = (int)type / 32;
        return ((int)type >= 0 && index < Bits.size() && (Bits[index] & (1U << ((int)type % 32))) != 0);
    }

    bool Has_Any(std::initializer_list<T> types) const
    {
        for (T type : types) {
            if (Has(type)) {
                return (true);
            }
        }
        return (false);
    }

    bool Is_Empty(void) const
    {
        for (unsigned int bits : Bits) {
            if (bits != 0) {
                return (false);
            }
        }
        return (true);
    }

    std::vector<unsigned int> Bits;
};

/*
**	The number of objects of each type. Types without an entry have none.
*/
class TypeCountClass
{
public:
    void Clear(void)
    {
        Counts.assign(Counts.size(), 0);
    }

    void Adjust(int type, int amount)
    {
        if (type < 0) {
            return;
        }
        if ((size_t)type >= Counts.size()) {
            Counts.resize(type + 1, 0);
        }
        Counts[type] += amount;
    }

    int operator[](int type) const
    {
        return (type >= 0 && (size_t)type < Counts.size() ? Counts[type] : 0);
    }

    int Total(void) const
    {
        int total = 0;
        for (int count : Counts) {
            total += count;
        }
        return (total);
    }

    std::vector<int> Counts;
};

/*
**	A short list of type numbers, for classes that are copied as raw memory.
*/
template <class T, int N> class TypeListClass
{
public:
    void Clear(void)
    {
        Length = 0;
    }

    /*
    **	Returns false if the list is full.
    */
    bool Add(T type)
    {
        for (int index = 0; index < Length; index++) {
            if (Items[index] == type) {
                return (true);
            }
        }
        if (Length >= N) {
            return (false);
        }
        Items[Length++] = type;
        return (true);
    }

    int Count(void) const
    {
        return (Length);
    }

    T operator[](int index) const
    {
        return (Items[index]);
    }

private:
    int Length;
    T Items[N];
};

typedef TypeListClass<StructType, 32> PrerequisiteListClass;

/*
**	What a house owns of each type. This is not a part of the house object, because its size depends on the
**	number of types.
*/
class HouseTrackingClass
{
public:
    void Clear(void);
    void Save(Pipe& pipe) const;
    bool Load(Straw& straw);

    /*
    **	The types that this house has objects of. The normal set also has objects that are under construction
    **	or in transport, and the active set only those on the map. The old set keeps what the house had before.
    */
    TypeSetClass<StructType> BScan;
    TypeSetClass<StructType> ActiveBScan;
    TypeSetClass<StructType> OldBScan;
    TypeSetClass<UnitType> UScan;
    TypeSetClass<UnitType> ActiveUScan;
    TypeSetClass<UnitType> OldUScan;
    TypeSetClass<InfantryType> IScan;
    TypeSetClass<InfantryType> ActiveIScan;
    TypeSetClass<InfantryType> OldIScan;
    TypeSetClass<AircraftType> AScan;
    TypeSetClass<AircraftType> ActiveAScan;
    TypeSetClass<AircraftType> OldAScan;
    TypeSetClass<VesselType> VScan;
    TypeSetClass<VesselType> ActiveVScan;
    TypeSetClass<VesselType> OldVScan;

    /*
    **	The number of objects of each type, also those that are under construction.
    */
    TypeCountClass BQuantity;
    TypeCountClass UQuantity;
    TypeCountClass IQuantity;
    TypeCountClass AQuantity;
    TypeCountClass VQuantity;

private:
    template <class F> void For_Each(F function);
};

#endif
