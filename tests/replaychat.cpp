#include "../redalert/replaychat.h"
#include <stdio.h>
#include <string.h>
#include <utility>
#include <string>

using namespace ReplayChatCodec;

static int failures = 0;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); ++failures; } } while (0)

int main(void)
{
    Binding b = {0x12345678u, 0x0badf00du, 0x11111111u, 0};
    std::vector<Record> in;
    Record r = {10, 3, "Alice", "Hello all"};
    in.push_back(r);
    r.Frame = 20; r.Name = "Bob"; r.Text = "Hi";
    in.push_back(r);
    std::string data = Encode(in, b);
    CHECK(!data.empty());
    std::vector<Record> out;
    CHECK(Decode(data, b, out));
    CHECK(out.size() == 2 && out[1].Text == "Hi" && out[0].Name == "Alice" && out[0].Frame == 10);

    Binding wrong = b; wrong.MapCRC ^= 1;
    CHECK(!Decode(data, wrong, out) && out.empty());
    wrong = b; wrong.RulesID ^= 1;
    CHECK(!Decode(data, wrong, out));
    wrong = b; wrong.IsSpawned = 1;
    CHECK(!Decode(data, wrong, out));

    CHECK(!Decode("", b, out));
    CHECK(!Decode(data.substr(0, data.size() - 1), b, out));
    CHECK(!Decode(data + "x", b, out));
    std::string bad = data; bad[0] = 'X';
    CHECK(!Decode(bad, b, out));

    std::vector<Record> dup = in;
    { unsigned int tmp = dup[0].Frame; dup[0].Frame = dup[1].Frame; dup[1].Frame = tmp; }
    CHECK(Encode(dup, b).empty());
    dup = in; dup[0].Text = std::string(1025, 'a');
    CHECK(Encode(dup, b).empty());
    dup = in; dup[0].Text = "";
    CHECK(Encode(dup, b).empty());
    dup = in; dup[0].Name = std::string(1025, 'a');
    CHECK(Encode(dup, b).empty());
    std::vector<Record> many(2001, r);
    CHECK(Encode(many, b).empty());

    std::string hdr = data.substr(0, 4);
    std::string forged = data;
    ::memcpy(&forged[24], "\xff\xff\xff\x7f", 4); // count huge (little-endian)
    CHECK(!Decode(forged, b, out));
    // Rejection tests: colors, combined name/text buffer, embedded NUL, archive sizes.
    dup = in; dup[0].Color = 16;
    CHECK(Encode(dup, b).empty());
    dup[0].Color = 255;
    CHECK(Encode(dup, b).empty());
    dup[0].Color = 15;
    CHECK(!Encode(dup, b).empty());
    dup = in; dup[0].Name = std::string(100, 'a'); dup[0].Text = std::string(100, 'b');
    CHECK(Encode(dup, b).empty());
    dup[0].Text = std::string(48, 'b');
    CHECK(!Encode(dup, b).empty());
    dup[0].Name.clear(); dup[0].Text = std::string(149, 'b');
    CHECK(!Encode(dup, b).empty());
    dup[0].Text = std::string(150, 'b');
    CHECK(Encode(dup, b).empty());
    dup = in; dup[0].Text = std::string("hi\0there", 8);
    CHECK(Encode(dup, b).empty());
    dup = in; dup[0].Name = std::string("Al\0ice", 6);
    CHECK(Encode(dup, b).empty());

    size_t npos = data.find("Hello all");
    CHECK(npos != std::string::npos);
    forged = data; forged[npos] = '\0';
    CHECK(!Decode(forged, b, out));
    npos = data.find("Alice");
    CHECK(npos != std::string::npos);
    forged = data; forged[npos] = '\0';
    CHECK(!Decode(forged, b, out));
    forged = data; forged[32] = 16;
    CHECK(!Decode(forged, b, out));
    forged = data; forged[32] = (char)0xff;
    CHECK(!Decode(forged, b, out));
    forged = data; forged[32] = 15;
    CHECK(Decode(forged, b, out));

    std::string wide("RAPC", 4);
    PutU32(wide, Version); PutU32(wide, b.MapCRC); PutU32(wide, b.RulesID);
    PutU32(wide, b.AftermathRulesID); PutU32(wide, b.IsSpawned); PutU32(wide, 1);
    PutU32(wide, 0); wide.push_back(0); PutU16(wide, 100); wide.append(100, 'a');
    PutU16(wide, 60); wide.append(60, 'b');
    CHECK(!Decode(wide, b, out));

    CHECK(ValidArchiveSize(28, 0));
    CHECK(ValidArchiveSize((int)MaxDataSize, (int)MaxDataSize));
    CHECK(!ValidArchiveSize(27, 0));
    CHECK(!ValidArchiveSize(-1, 0));
    CHECK(!ValidArchiveSize((int)MaxDataSize + 1, 0));
    CHECK(!ValidArchiveSize(28, -1));
    CHECK(!ValidArchiveSize(28, (int)MaxDataSize + 1));
    if (failures == 0) printf("replaychat: all tests passed\n");
    return failures == 0 ? 0 : 1;
}
