#ifndef TRIGGER_PERSISTENCE_H
#define TRIGGER_PERSISTENCE_H

// Standalone, bounded .TGD trigger-persistence codec.
// Wired into Save_Game/Load_Game for normal single player via redalert/trigger.cpp;
// see docs/classic-ports-limitations.md.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace TriggerPersistence {

static const size_t kHashBytes = 32;
static const uint32_t kMaxTriggers = 4096;
static const size_t kMaxDisabled = 4096;
static const size_t kMaxTgdBytes = 12 + 2 * 32 + 4 + 2 * kMaxDisabled; // 8264
static const char kMagic[8] = {'R', 'A', 'T', 'G', 'D', '0', '0', '1'};
static const uint32_t kVersion = 1;

typedef std::array<uint8_t, kHashBytes> Hash;

enum Status {
    Status_Ok = 0,
    Status_TooLarge,
    Status_BadMagic,
    Status_UnsupportedVersion,
    Status_Truncated,
    Status_TrailingData,
    Status_BadCounts,
    Status_BadIndex,
    Status_StaleBinding,
};

struct Binding {
    uint64_t save_length;
    Hash save_hash;
    Binding()
        : save_length(0)
    {
        save_hash.fill(0);
    }
};

struct State {
    Binding binding;
    uint32_t trigger_count;
    std::vector<uint32_t> disabled;
    State()
        : trigger_count(0)
    {
    }
};

// Incremental SHA-256, used only to bind a .TGD sidecar to exact save bytes.
class Sha256
{
public:
    Sha256()
    {
        Reset();
    }

    void Reset()
    {
        static const uint32_t init[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
            0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
        std::memcpy(m_state, init, sizeof(m_state));
        m_total = 0;
        m_used = 0;
    }

    void Update(const uint8_t* data, size_t size)
    {
        if (data == NULL || size == 0)
            return;
        m_total += size;
        while (size > 0) {
            size_t take = 64 - m_used;
            if (take > size)
                take = size;
            std::memcpy(m_block + m_used, data, take);
            m_used += take;
            data += take;
            size -= take;
            if (m_used == 64) {
                Block(m_block);
                m_used = 0;
            }
        }
    }

    Hash Final()
    {
        uint64_t bits = m_total * 8;
        uint8_t pad[72];
        std::memset(pad, 0, sizeof(pad));
        pad[0] = 0x80;
        size_t pad_len = (m_used < 56) ? (56 - m_used) : (120 - m_used);
        for (int i = 0; i < 8; i++)
            pad[pad_len + i] = (uint8_t)(bits >> (56 - 8 * i));
        Update(pad, pad_len + 8);
        Hash out;
        for (int i = 0; i < 8; i++) {
            out[i * 4 + 0] = (uint8_t)(m_state[i] >> 24);
            out[i * 4 + 1] = (uint8_t)(m_state[i] >> 16);
            out[i * 4 + 2] = (uint8_t)(m_state[i] >> 8);
            out[i * 4 + 3] = (uint8_t)(m_state[i]);
        }
        return out;
    }

private:
    static uint32_t Ror(uint32_t v, int n)
    {
        return (v >> n) | (v << (32 - n));
    }

    void Block(const uint8_t* p)
    {
        static const uint32_t k[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
        uint32_t w[64];
        for (int i = 0; i < 16; i++) {
            w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) | ((uint32_t)p[i * 4 + 2] << 8)
                | (uint32_t)p[i * 4 + 3];
        }
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = Ror(w[i - 15], 7) ^ Ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = Ror(w[i - 2], 17) ^ Ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = m_state[0], b = m_state[1], c = m_state[2], d = m_state[3];
        uint32_t e = m_state[4], f = m_state[5], g = m_state[6], h = m_state[7];
        for (int i = 0; i < 64; i++) {
            uint32_t s1 = Ror(e, 6) ^ Ror(e, 11) ^ Ror(e, 25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = h + s1 + ch + k[i] + w[i];
            uint32_t s0 = Ror(a, 2) ^ Ror(a, 13) ^ Ror(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = s0 + maj;
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        m_state[0] += a; m_state[1] += b; m_state[2] += c; m_state[3] += d;
        m_state[4] += e; m_state[5] += f; m_state[6] += g; m_state[7] += h;
    }

    uint32_t m_state[8];
    uint64_t m_total;
    size_t m_used;
    uint8_t m_block[64];
};

inline Hash Compute_Hash(const uint8_t* data, size_t size)
{
    Sha256 sha;
    sha.Update(data, size);
    return sha.Final();
}

inline Binding Make_Binding(const uint8_t* save_data, size_t save_size)
{
    Binding b;
    b.save_length = (uint64_t)save_size;
    b.save_hash = Compute_Hash(save_data, save_size);
    return b;
}

inline bool Binding_Matches(Binding const& a, Binding const& b)
{
    return a.save_length == b.save_length && a.save_hash == b.save_hash;
}

inline void Put16(std::vector<uint8_t>& out, uint16_t v)
{
    out.push_back((uint8_t)(v & 0xff));
    out.push_back((uint8_t)(v >> 8));
}

inline void Put32(std::vector<uint8_t>& out, uint32_t v)
{
    for (int i = 0; i < 4; i++)
        out.push_back((uint8_t)(v >> (8 * i)));
}

inline void Put64(std::vector<uint8_t>& out, uint64_t v)
{
    for (int i = 0; i < 8; i++)
        out.push_back((uint8_t)(v >> (8 * i)));
}

inline uint16_t Get16(const uint8_t* p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

inline uint32_t Get32(const uint8_t* p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

inline uint64_t Get64(const uint8_t* p)
{
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--)
        v = (v << 8) | p[i];
    return v;
}

// Encodes a canonical state: indices are unique, sorted and below trigger_count.
// Returns false without touching `out` when the state is out of bounds.
inline bool Encode(State const& state, std::vector<uint8_t>& out)
{
    if (state.trigger_count > kMaxTriggers || state.disabled.size() > kMaxDisabled
        || state.disabled.size() > state.trigger_count) {
        return false;
    }
    std::vector<uint32_t> sorted = state.disabled;
    std::sort(sorted.begin(), sorted.end());
    for (size_t i = 0; i < sorted.size(); i++) {
        if (sorted[i] >= state.trigger_count || (i > 0 && sorted[i] == sorted[i - 1]))
            return false;
    }
    std::vector<uint8_t> buf;
    buf.reserve(kMaxTgdBytes);
    buf.insert(buf.end(), kMagic, kMagic + 8);
    Put32(buf, kVersion);
    Put32(buf, state.trigger_count);
    Put64(buf, state.binding.save_length);
    buf.insert(buf.end(), state.binding.save_hash.begin(), state.binding.save_hash.end());
    Put32(buf, (uint32_t)sorted.size());
    for (size_t i = 0; i < sorted.size(); i++)
        Put16(buf, (uint16_t)sorted[i]);
    if (buf.size() > kMaxTgdBytes)
        return false;
    out.swap(buf);
    return true;
}

inline Status Decode(const uint8_t* data, size_t size, State& out)
{
    const size_t kHeader = 8 + 4 + 4 + 8 + kHashBytes + 4;
    if (size > kMaxTgdBytes)
        return Status_TooLarge;
    if (data == NULL || size < kHeader)
        return Status_Truncated;
    if (std::memcmp(data, kMagic, 8) != 0)
        return Status_BadMagic;
    size_t at = 8;
    uint32_t version = Get32(data + at);
    at += 4;
    if (version != kVersion)
        return Status_UnsupportedVersion;
    State parsed;
    parsed.trigger_count = Get32(data + at);
    at += 4;
    if (parsed.trigger_count > kMaxTriggers)
        return Status_BadCounts;
    parsed.binding.save_length = Get64(data + at);
    at += 8;
    std::memcpy(parsed.binding.save_hash.data(), data + at, kHashBytes);
    at += kHashBytes;
    uint32_t count = Get32(data + at);
    at += 4;
    if (count > kMaxDisabled || count > parsed.trigger_count)
        return Status_BadCounts;
    if (size != at + (size_t)count * 2)
        return (size < at + (size_t)count * 2) ? Status_Truncated : Status_TrailingData;
    parsed.disabled.reserve(count);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t index = Get16(data + at);
        at += 2;
        if (index >= parsed.trigger_count || (i > 0 && index <= parsed.disabled.back()))
            return Status_BadIndex;
        parsed.disabled.push_back(index);
    }
    out = parsed;
    return Status_Ok;
}

// Safe stale-file invalidation: a sidecar is accepted only when its binding
// matches the exact save bytes. On mismatch the caller gets an empty state.
inline Status Decode_Bound(const uint8_t* data, size_t size, Binding const& actual, State& out)
{
    out = State();
    State parsed;
    Status status = Decode(data, size, parsed);
    if (status != Status_Ok)
        return status;
    if (!Binding_Matches(parsed.binding, actual)) {
        out = State();
        return Status_StaleBinding;
    }
    out = parsed;
    return Status_Ok;
}

// Replaces the extension of a save path with .TGD (case-insensitive).
inline std::string Tgd_Path_For_Save(std::string const& save_path)
{
    // Append, never replace an extension: SAVEGAME.001 and SAVEGAME.002 are
    // separate slots, and a path ending in .TGD must not map to itself.
    return save_path + ".TGD";
}

// P058: sidecar persistence is opt-in and limited to normal single-player games.
inline bool Persistence_Allowed(bool option_enabled, bool normal_single_player)
{
    return option_enabled && normal_single_player;
}

} // namespace TriggerPersistence

#endif
