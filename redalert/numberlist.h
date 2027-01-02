// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#ifndef NUMBERLIST_H
#define NUMBERLIST_H

#include "common/pipe.h"
#include "common/straw.h"
#include <vector>

/*
**	A list of values that maps and triggers use by number. It grows with the highest number that is set, up to
**	MAX_TYPES values. The numbers that were never set have the same value.
*/
template <class T> class NumberListClass
{
public:
    explicit NumberListClass(T unset)
        : Unset(unset)
    {
    }

    void Clear(void)
    {
        Items.clear();
    }

    /*
    **	One more than the highest number that was set.
    */
    int Count(void) const
    {
        return ((int)Items.size());
    }

    T operator[](int number) const
    {
        return ((unsigned)number < Items.size() ? Items[number] : Unset);
    }

    void Set(int number, T value)
    {
        if ((unsigned)number >= MAX_TYPES) {
            return;
        }
        if ((unsigned)number >= Items.size()) {
            if (value == Unset) {
                return;
            }
            Items.resize(number + 1, Unset);
        }
        Items[number] = value;
    }

    void Save(Pipe& pipe) const
    {
        int count = Count();
        pipe.Put(&count, sizeof(count));
        if (count > 0) {
            pipe.Put(Items.data(), count * (int)sizeof(T));
        }
    }

    bool Load(Straw& straw)
    {
        Items.clear();
        int count = 0;
        if (straw.Get(&count, sizeof(count)) != sizeof(count) || (unsigned)count > MAX_TYPES) {
            return (false);
        }
        Items.resize(count, Unset);
        int size = count * (int)sizeof(T);
        return (size == 0 || straw.Get(Items.data(), size) == size);
    }

private:
    std::vector<T> Items;
    T Unset;
};

#endif
