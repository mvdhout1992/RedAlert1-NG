/*
** Versioned sidecar codec for opt-in public replay chat. Pure and bounded so it
** can be unit tested without the game; never used when ReplayChat is off.
*/
#ifndef REPLAYCHAT_H
#define REPLAYCHAT_H

#include <stddef.h>
#include <string>
#include <vector>

namespace ReplayChatCodec
{
static unsigned int const Version = 1;
static size_t const MaxDataSize = 4 * 1024 * 1024;
static size_t const MaxRecords = 2000;
static size_t const MaxTextLength = 1024;
static size_t const MaxNameLength = 1024;
/* Add_Message formats "Name:Text" into MAX_MESSAGE_LENGTH + 30 bytes. */
static size_t const MaxMessageBuffer = 149;
static unsigned int const MaxColor = 15; /* PCOLOR_FIRST..PCOLOR_FIRE */

struct Record
{
    unsigned int Frame;
    unsigned char Color;
    std::string Name;
    std::string Text;
};

struct Binding
{
    unsigned int MapCRC;
    unsigned int RulesID;
    unsigned int AftermathRulesID;
    unsigned int IsSpawned;
};

static inline void PutU16(std::string& s, unsigned int v)
{
    s.push_back((char)(v & 0xff));
    s.push_back((char)((v >> 8) & 0xff));
}
static inline void PutU32(std::string& s, unsigned int v)
{
    PutU16(s, v & 0xffff);
    PutU16(s, v >> 16);
}
static inline bool GetU16(std::string const& s, size_t& p, unsigned int& v)
{
    if (p + 2 > s.size()) return false;
    v = (unsigned char)s[p] | ((unsigned char)s[p + 1] << 8);
    p += 2;
    return true;
}
static inline bool GetU32(std::string const& s, size_t& p, unsigned int& v)
{
    unsigned int lo, hi;
    if (!GetU16(s, p, lo) || !GetU16(s, p, hi)) return false;
    v = lo | (hi << 16);
    return true;
}
static inline bool ContainsNul(std::string const& s) { return s.find('\0') != std::string::npos; }
static inline bool ValidPair(std::string const& name, std::string const& text)
{
    return !text.empty() && name.size() <= MaxNameLength && text.size() <= MaxTextLength
        && (name.empty() ? text.size() : name.size() + 1 + text.size()) <= MaxMessageBuffer
        && !ContainsNul(name) && !ContainsNul(text);
}
static inline bool ValidArchiveSize(int size, int packed)
{
    return size >= 28 && (size_t)size <= MaxDataSize && packed >= 0 && (size_t)packed <= MaxDataSize;
}

static inline std::string Encode(std::vector<Record> const& records, Binding const& binding)
{
    if (records.size() > MaxRecords) return std::string();
    std::string data("RAPC", 4);
    PutU32(data, Version);
    PutU32(data, binding.MapCRC);
    PutU32(data, binding.RulesID);
    PutU32(data, binding.AftermathRulesID);
    PutU32(data, binding.IsSpawned);
    PutU32(data, (unsigned int)records.size());
    for (size_t i = 0; i < records.size(); ++i) {
        Record const& r = records[i];
        if (r.Color > MaxColor || !ValidPair(r.Name, r.Text)) return std::string();
        if (i > 0 && r.Frame < records[i - 1].Frame) return std::string();
        PutU32(data, r.Frame);
        data.push_back((char)r.Color);
        PutU16(data, (unsigned int)r.Name.size());
        data.append(r.Name);
        PutU16(data, (unsigned int)r.Text.size());
        data.append(r.Text);
        if (data.size() > MaxDataSize) return std::string();
    }
    return data;
}

static inline bool Decode(std::string const& data, Binding const& binding, std::vector<Record>& records)
{
    records.clear();
    if (data.size() < 28 || data.size() > MaxDataSize || data.compare(0, 4, "RAPC") != 0) return false;
    size_t p = 4;
    unsigned int version, map_crc, rules_id, aftermath_id, spawned, count;
    if (!GetU32(data, p, version) || version != Version || !GetU32(data, p, map_crc)
        || !GetU32(data, p, rules_id) || !GetU32(data, p, aftermath_id) || !GetU32(data, p, spawned)
        || !GetU32(data, p, count)) {
        return false;
    }
    if (map_crc != binding.MapCRC || rules_id != binding.RulesID || aftermath_id != binding.AftermathRulesID
        || spawned != binding.IsSpawned || count > MaxRecords) {
        return false;
    }
    std::vector<Record> parsed;
    for (unsigned int n = 0; n < count; ++n) {
        Record r;
        unsigned int frame, len;
        if (!GetU32(data, p, frame) || p >= data.size()) return false;
        r.Frame = frame;
        r.Color = (unsigned char)data[p++];
        if (!GetU16(data, p, len) || len > MaxNameLength || p + len > data.size()) return false;
        r.Name.assign(data, p, len);
        p += len;
        if (!GetU16(data, p, len) || len == 0 || len > MaxTextLength || p + len > data.size()) return false;
        r.Text.assign(data, p, len);
        p += len;
        if (r.Color > MaxColor || !ValidPair(r.Name, r.Text)) return false;
        if (!parsed.empty() && r.Frame < parsed.back().Frame) return false;
        parsed.push_back(r);
    }
    if (p != data.size()) return false;
    records.swap(parsed);
    return true;
}
}

#endif
