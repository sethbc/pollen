// Host unit tests for pollen::PatternFile. Run with `make test`.
#include "../src/pattern_file.h"
#include "check.h"

#include <cmath>
#include <cstring>

using pollen::PatternData;
using pollen::PatternFile;

static PatternData MakePattern()
{
    PatternData p;
    for(int t = 0; t < PatternData::kNumTracks; t++)
    {
        for(int s = 0; s < PatternData::kNumSteps; s++)
            p.steps[t][s] = pollen::Sequencer::Step{
                (s + t) % 3 == 0, s % 5 == 0, static_cast<uint8_t>((s * 7 + t) % 25)};
        for(int k = 0; k < PatternData::kNumParams; k++)
            p.params[t][k] = (t * 4 + k) / 19.f;
    }
    return p;
}

static void TestRoundTrip()
{
    const PatternData in = MakePattern();
    uint8_t           buf[PatternFile::kSize];
    CHECK(PatternFile::Encode(in, buf, sizeof(buf)) == PatternFile::kSize);
    PatternData out;
    CHECK(PatternFile::Decode(buf, sizeof(buf), &out));
    for(int t = 0; t < PatternData::kNumTracks; t++)
    {
        for(int s = 0; s < PatternData::kNumSteps; s++)
        {
            CHECK(out.steps[t][s].on == in.steps[t][s].on);
            CHECK(out.steps[t][s].accent == in.steps[t][s].accent);
            CHECK(out.steps[t][s].note == in.steps[t][s].note);
        }
        for(int k = 0; k < PatternData::kNumParams; k++)
            CHECK(std::fabs(out.params[t][k] - in.params[t][k]) < 1e-4f);
    }
}

static void TestRejectsBadData()
{
    const PatternData in = MakePattern();
    uint8_t           buf[PatternFile::kSize];
    PatternFile::Encode(in, buf, sizeof(buf));
    PatternData out = MakePattern();

    CHECK(!PatternFile::Decode(buf, sizeof(buf) - 1, &out)); // short
    uint8_t bad[PatternFile::kSize];
    std::memcpy(bad, buf, sizeof(buf));
    bad[0] = 'X'; // magic
    CHECK(!PatternFile::Decode(bad, sizeof(bad), &out));
    std::memcpy(bad, buf, sizeof(buf));
    bad[4] = 2; // version
    CHECK(!PatternFile::Decode(bad, sizeof(bad), &out));
    std::memcpy(bad, buf, sizeof(buf));
    bad[6] = 99; // note out of range
    CHECK(!PatternFile::Decode(bad, sizeof(bad), &out));
    CHECK(PatternFile::Encode(in, buf, 10) == 0); // buffer too small
}

static void TestSlotNames()
{
    char name[13];
    PatternFile::SlotFileName(0, name, sizeof(name));
    CHECK(std::strcmp(name, "POLLEN01.PAT") == 0);
    PatternFile::SlotFileName(15, name, sizeof(name));
    CHECK(std::strcmp(name, "POLLEN16.PAT") == 0);
}

int main()
{
    TestRoundTrip();
    TestRejectsBadData();
    TestSlotNames();
    return Report("pattern file");
}
