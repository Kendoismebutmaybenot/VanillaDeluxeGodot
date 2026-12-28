// The translation of conditions, without the game: clang++ -std=c++17 european_test.cpp ../european.cpp
#include <stdio.h>
#include "../european.h"

static int bad, all;
static void same(const char *from, const char *to) {
    std::string s = from;
    const bool ok = european_condition(s, nullptr);
    all++;
    if (ok != (to != nullptr) || (to && s != to)) bad++, printf("BAD  %s\n  -> %s\n  wanted %s\n", from, s.c_str(), to ? to : "(left out)");
}

int main() {
    same("0xX09dc18=1_d0xX09dc18=0", "0xX08b37c=1_d0xX08b37c=0");
    same("0xH0098054=0_0xH0098058=0_R:0xH0098050!=0", "0xH085a14=0_0xH085a18=0_R:0xH085a10!=0");
    same("0xH0098054=0S0xH0098058=1.60.SP:0xH0098050=1", "0xH085a14=0S0xH085a18=1.60.SP:0xH085a10=1");
    same("I:0xX09dbf8_0xH000757=2", "I:0xX08b35c_0xH0007ab=2");
    same("I:0xW09dbf8_0xX00005c>450000_0xH0098054=0", "I:0xW08b35c_0xX000060>450000_0xH085a14=0");
    same("I:0xX139474_0xX001534=3_I:0xX139474_d0xX001534!=3", "I:0xX12a680_0xX001738=3_I:0xX12a680_d0xX001738!=3");
    same("I:0xX09dbf8&33554431_0xH000757=2", "I:0xX08b35c&33554431_0xH0007ab=2");
    same("I:0xH0098054_0xHb2b0&h80!=0", nullptr);                    // the whole number, not a list: b2b0 alone is nothing
    same("I:0xH0098054_0xH09b2b0=1", "I:0xH085a14_0xH088c4c=1");       // a list
    same("0xS09b2b0=1_0xT9b2b0=0", "0xS088c4c=1_0xT088c4c=0");         // the letter of a bit, not another group
    same("A:0xH09b2b0*2_B:~0xH09b2b1_M:0=h1f.3.", "A:0xH088c4c*2_B:~0xH088c4d_M:0=h1f.3.");
    same("0x 09dc20>=1000_fF09dc20>f1.5_K:0xH098054*3_{recall}=6", "0x 08b384>=1000_fF08b384>f1.5_K:0xH085a14*3_{recall}=6");
    same("0xH0098054*v-5_v12$0xH0098058", "0xH085a14*v-5_v12$0xH085a18");
    same("STA:0xH098054=0::CAN:0xH098058=1::SUB:0xH098050=1::VAL:M:0xX0dc968", "STA:0xH085a14=0::CAN:0xH085a18=1::SUB:0xH085a10=1::VAL:M:0xX0ca8b4");
    // Left out: an address nobody knows here, another field of the player, a pointer behind a pointer, a value over the end of a part
    same("0xH1bf16d=0", nullptr);
    same("0xH0098054=0_0xH1bf16d=0", nullptr);
    same("I:0xX09dbf8_0xH000800=2", nullptr);
    same("I:0xX09dbf8_I:0xX000028_0xH00000c=2", nullptr);
    same("I:0xX138000_0xH00000c=2", nullptr);
    same("0xX0dc96a=0", nullptr);
    same("@program=1", nullptr);
    same("0xH0098054=", nullptr);

    std::string body = "{\"Success\":true,\"GameId\":11729,\"RichPresencePatch\":\"Lookup:World\\r\\n0x01=Two\\r\\nDisplay:\\r\\n?0xH0098050=1?In @World(0xH0098058), 5 \\\"x\\\"\\r\\nOn the map\",\"Sets\":[{\"Achievements\":[{\"ID\":1,\"Title\":\"MemAddr\",\"MemAddr\":\"0xX09dc18=1\"},"
                       "{\"ID\":2,\"MemAddr\":\"0xH1bf16d=0\"}],\"Leaderboards\":[{\"ID\":3,\"Mem\":\"STA:0xH1bf16d=0::CAN:0=1::SUB:0=1::VAL:0xX09dc20\"}]}]}";
    EuropeanReport r;
    const bool was = european_answer(body, &r);
    const std::string want = "{\"Success\":true,\"GameId\":11729,\"RichPresencePatch\":\"Lookup:World\\r\\n0x01=Two\\r\\nDisplay:\\r\\n?0xH085a10=1?In @World(0xH085a18), 5 \\\"x\\\"\\r\\nOn the map\",\"Sets\":[{\"Achievements\":[{\"ID\":1,\"Title\":\"MemAddr\",\"MemAddr\":\"0xX08b37c=1\"},"
                             "{\"ID\":2,\"MemAddr\":\"0xH0ffffff0=1\"}],\"Leaderboards\":[{\"ID\":3,\"Mem\":\"STA:0xH0ffffff0=1::CAN:0=1::SUB:0=1::VAL:0\"}]}]}";
    all++;
    if (!was || body != want || r.conditions != 3 || r.left_out != 2 || r.missing.size() != 1 || r.missing[0] != "1bf16d") bad++, printf("BAD  answer\n%s\n%s\n", body.c_str(), want.c_str());
    printf("%d of %d right\n", all - bad, all);
    return bad ? 1 : 0;
}
