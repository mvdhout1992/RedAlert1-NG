#include "common/zipfile.h"
#include "common/rawfile.h"

#include <stdio.h>
#include <string.h>

static const char FILE_NAME[] = "test_zipfile.zip";
static const char MAP[] = "[Basic]\nName=Test\nName=Test\nName=Test\nName=Test\nName=Test\nName=Test\n";

static int Failures = 0;

static void Check(bool ok, const char* what)
{
    if (!ok) {
        fprintf(stderr, "Failed: %s\n", what);
        Failures++;
    }
}

static std::string Events()
{
    std::string events = "RARP and the events";
    unsigned int random = 1;
    for (int index = 0; index < 50000; index++) {
        random = random * 1103515245 + 12345;
        events += (char)(index % 20 < 12 ? index / 1000 : random >> 28);
    }
    return events;
}

static void Write_Archive(bool is_finished, std::string const& events)
{
    RawFileClass file(FILE_NAME);
    ZipEntriesType entries;

    Check(file.Open(WRITE) != 0, "open for writing");
    Check(Zip_Add_Entry(file, entries, "Map.ini", MAP, sizeof(MAP) - 1), "add an entry");
    if (is_finished) {
        Check(Zip_Add_Entry(file, entries, "replay.bin", events.data(), (int)events.size()), "add the last entry");
        Check(Zip_Finish(file, entries), "finish the archive");
    } else {
        Check(Zip_Begin_Entry(file, entries, "replay.bin"), "begin the last entry");
        file.Write(events.data(), 4);
        file.Write(events.data() + 4, (int)events.size() - 4);
    }
}

static void Test_Read(bool is_finished)
{
    std::string const expected = Events();
    Write_Archive(is_finished, expected);

    RawFileClass file(FILE_NAME);
    ZipEntriesType entries;
    std::string data;

    file.Open(READ);
    Check(Zip_Read_Entries(file, entries), "read the entries");
    Check(entries.size() == 2, "number of entries");

    ZipEntryType const* map = Zip_Find_Entry(entries, "map.INI");
    ZipEntryType const* events = Zip_Find_Entry(entries, "replay.bin");
    Check(Zip_Find_Entry(entries, "other") == NULL, "find a missing entry");
    if (map == NULL || events == NULL) {
        Check(false, "find the entries");
        return;
    }

    Check(map->IsFinished && Zip_Read_Entry(file, *map, data) && data == MAP, "contents of the first entry");
    Check(events->IsFinished == is_finished, "state of the last entry");
    Check(events->IsCompressed == is_finished, "compression of the last entry");
    Check(is_finished == (events->PackedSize < events->Size * 3 / 4), "size of the last entry");
    Check(Zip_Read_Entry(file, *events, data) && data == expected, "contents of the last entry");

    char start[400];
    Check(Zip_Read_Entry_Start(file, *events, start, sizeof(start))
              && memcmp(start, expected.data(), sizeof(start)) == 0,
          "start of the last entry");
    Check(!Zip_Read_Entry_Start(file, *map, start, sizeof(start)), "start of a short entry");
}

/*
** Changes or cuts off the archive in many places.
*/
static void Test_Damage()
{
    Write_Archive(true, "RARP and the events, events, events, events, events, events");

    std::string archive;
    {
        RawFileClass file(FILE_NAME);
        file.Open(READ);
        archive.assign(file.Size(), '\0');
        file.Read(&archive[0], (int)archive.size());
    }

    for (size_t index = 0; index < archive.size(); index += 3) {
        for (int kind = 0; kind < 2; kind++) {
            std::string damaged = kind == 0 ? archive : archive.substr(0, index);
            if (kind == 0) {
                damaged[index] ^= 0xFF;
            }
            RawFileClass file(FILE_NAME);
            file.Open(WRITE);
            file.Write(damaged.data(), (int)damaged.size());
            file.Close();

            ZipEntriesType entries;
            std::string data;
            file.Open(READ);
            if (Zip_Read_Entries(file, entries)) {
                ZipEntryType const* map = Zip_Find_Entry(entries, "map.ini");
                if (map != NULL && map->IsFinished && Zip_Read_Entry(file, *map, data)) {
                    Check(data == MAP, "damage is noticed");
                }
            }
        }
    }
}

int main(int argc, char** argv)
{
    Check(Zip_CRC("123456789", 9) == 0xCBF43926, "CRC check value");
    Check(Zip_CRC("6789", 4, Zip_CRC("12345", 5)) == 0xCBF43926, "CRC in parts");

    Test_Read(true);
    Test_Read(false);
    Test_Damage();

    remove(FILE_NAME);
    return Failures != 0;
}
