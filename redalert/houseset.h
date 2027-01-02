// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#ifndef HOUSESET_H
#define HOUSESET_H

/*
**	The most houses that there can be. Network messages have 8 bits for a house.
*/
#define HOUSE_LIMIT 256

/*
**	A set of houses. Like a bit field, it can be a part of objects that are saved as raw memory, so it has no
**	constructor.
*/
struct HouseSetClass
{
    enum
    {
        WORDS = HOUSE_LIMIT / 32
    };

    unsigned int Bits[WORDS];

    bool Has(int house) const
    {
        return ((unsigned)house < HOUSE_LIMIT && (Bits[house / 32] & (1U << (house % 32))) != 0);
    }

    void Set(int house, bool is_set)
    {
        if ((unsigned)house < HOUSE_LIMIT) {
            if (is_set) {
                Bits[house / 32] |= 1U << (house % 32);
            } else {
                Bits[house / 32] &= ~(1U << (house % 32));
            }
        }
    }

    HouseSetClass& operator|=(HouseSetClass const& that)
    {
        for (int index = 0; index < WORDS; index++) {
            Bits[index] |= that.Bits[index];
        }
        return (*this);
    }

    HouseSetClass& operator&=(HouseSetClass const& that)
    {
        for (int index = 0; index < WORDS; index++) {
            Bits[index] &= that.Bits[index];
        }
        return (*this);
    }

    HouseSetClass operator|(HouseSetClass const& that) const
    {
        HouseSetClass result = *this;
        return (result |= that);
    }

    HouseSetClass operator&(HouseSetClass const& that) const
    {
        HouseSetClass result = *this;
        return (result &= that);
    }

    HouseSetClass operator~(void) const
    {
        HouseSetClass result;
        for (int index = 0; index < WORDS; index++) {
            result.Bits[index] = ~Bits[index];
        }
        return (result);
    }

    bool operator==(HouseSetClass const& that) const
    {
        for (int index = 0; index < WORDS; index++) {
            if (Bits[index] != that.Bits[index]) {
                return (false);
            }
        }
        return (true);
    }

    bool operator!=(HouseSetClass const& that) const
    {
        return (!(*this == that));
    }

    bool Is_Empty(void) const
    {
        for (int index = 0; index < WORDS; index++) {
            if (Bits[index] != 0) {
                return (false);
            }
        }
        return (true);
    }

    /*
    **	The first 32 houses, for the interfaces that only have room for those.
    */
    unsigned int First_Houses(void) const
    {
        return (Bits[0]);
    }
};

inline HouseSetClass No_Houses(void)
{
    HouseSetClass result = {};
    return (result);
}

inline HouseSetClass All_Houses(void)
{
    return (~No_Houses());
}

inline HouseSetClass House_Set(int house)
{
    HouseSetClass result = {};
    result.Set(house, true);
    return (result);
}

#endif
