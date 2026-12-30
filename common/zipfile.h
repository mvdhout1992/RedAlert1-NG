#ifndef ZIPFILE_H
#define ZIPFILE_H

#include <string>
#include <vector>

class FileClass;

/*
** Reading and writing zip archives. The game can write the last entry piece by piece, without compression. An archive
** stays readable when the game is interrupted while it does that.
*/
struct ZipEntryType
{
    std::string Name;
    int HeaderPosition;
    int DataPosition;
    int PackedSize; // Size in the archive.
    int Size;       // Size of the original data.
    unsigned int CRC;
    bool IsCompressed;
    bool IsFinished; // Was the size and the CRC written? If not, the entry is the last one, up to the end of the file.
};

typedef std::vector<ZipEntryType> ZipEntriesType;

/*
** The CRC-32 that zip archives use. To continue with more data, pass the previous result.
*/
unsigned int Zip_CRC(void const* data, int size, unsigned int crc = 0);

/*
** Adds an entry with the given data to an archive that is opened for writing. It is compressed if that makes it smaller.
*/
bool Zip_Add_Entry(FileClass& file, ZipEntriesType& entries, char const* name, void const* data, int size);

/*
** Starts the last entry. What is written to the file from now on becomes its data. Such an archive can't be finished, so
** only this game can read it. To get a normal archive, add the entries to another one.
*/
bool Zip_Begin_Entry(FileClass& file, ZipEntriesType& entries, char const* name);

/*
** Finishes an archive to which all entries were added.
*/
bool Zip_Finish(FileClass& file, ZipEntriesType const& entries);

/*
** Lists the entries of an archive that is opened for reading. Returns false if it isn't an archive, or
** one that uses other features than the functions above.
*/
bool Zip_Read_Entries(FileClass& file, ZipEntriesType& entries);

/*
** Returns NULL if there is no entry with that name.
*/
ZipEntryType const* Zip_Find_Entry(ZipEntriesType const& entries, char const* name);

/*
** Reads the data of an entry. Returns false if it is damaged.
*/
bool Zip_Read_Entry(FileClass& file, ZipEntryType const& entry, std::string& data);

/*
** Reads only the start of an entry, without checking the CRC. Returns false if there is less data than that.
*/
bool Zip_Read_Entry_Start(FileClass& file, ZipEntryType const& entry, void* data, int size);

#endif
