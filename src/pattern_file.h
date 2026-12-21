#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "sequencer.h"

namespace pollen
{
/** Everything a pattern slot holds: the steps of all tracks and each
 *  track's four sound parameters.
 */
struct PatternData
{
    static constexpr int kNumTracks = Sequencer::kNumTracks;
    static constexpr int kNumSteps  = Sequencer::kNumSteps;
    static constexpr int kNumParams = 4;

    Sequencer::Step steps[kNumTracks][kNumSteps];
    float           params[kNumTracks][kNumParams]; // each 0-1
};

/** Pattern file format, version 1. All values little-endian.
 *
 *  | Bytes | Content |
 *  | --- | --- |
 *  | 4 | Magic "PLN1" |
 *  | 1 | Version (1) |
 *  | 80 x 2 | Steps, track-major: flags (bit 0 on, bit 1 accent), note |
 *  | 20 x 2 | Parameters, track-major, as uint16 (0-65535 = 0-1) |
 */
class PatternFile
{
  public:
    static constexpr uint8_t kVersion = 1;
    static constexpr size_t  kStepsSize
        = PatternData::kNumTracks * PatternData::kNumSteps * 2;
    static constexpr size_t kParamsSize
        = PatternData::kNumTracks * PatternData::kNumParams * 2;
    static constexpr size_t kSize = 5 + kStepsSize + kParamsSize;

    /** Writes a pattern into buf, which must hold kSize bytes.
     *  @return the number of bytes written, or 0 if buf is too small.
     */
    static size_t Encode(const PatternData &p, uint8_t *buf, size_t cap)
    {
        if(cap < kSize)
            return 0;
        size_t n = 0;
        std::memcpy(buf, "PLN1", 4);
        n += 4;
        buf[n++] = kVersion;
        for(int t = 0; t < PatternData::kNumTracks; t++)
            for(int s = 0; s < PatternData::kNumSteps; s++)
            {
                const Sequencer::Step &st = p.steps[t][s];
                buf[n++] = (st.on ? 1 : 0) | (st.accent ? 2 : 0);
                buf[n++] = st.note;
            }
        for(int t = 0; t < PatternData::kNumTracks; t++)
            for(int k = 0; k < PatternData::kNumParams; k++)
            {
                float v = p.params[t][k];
                v       = v < 0.f ? 0.f : (v > 1.f ? 1.f : v);
                const uint16_t q = static_cast<uint16_t>(v * 65535.f + 0.5f);
                buf[n++]         = q & 0xff;
                buf[n++]         = q >> 8;
            }
        return n;
    }

    /** Reads a pattern written by Encode.
     *  @return false, leaving p unchanged, if the data is not a valid
     *  version 1 pattern.
     */
    static bool Decode(const uint8_t *buf, size_t len, PatternData *p)
    {
        if(len != kSize || std::memcmp(buf, "PLN1", 4) != 0
           || buf[4] != kVersion)
            return false;
        PatternData out;
        size_t      n = 5;
        for(int t = 0; t < PatternData::kNumTracks; t++)
            for(int s = 0; s < PatternData::kNumSteps; s++)
            {
                const uint8_t flags = buf[n++];
                const uint8_t note  = buf[n++];
                if(note > Sequencer::kMaxNote || (flags & ~3u))
                    return false;
                out.steps[t][s] = Sequencer::Step{(flags & 1) != 0,
                                                  (flags & 2) != 0,
                                                  note};
            }
        for(int t = 0; t < PatternData::kNumTracks; t++)
            for(int k = 0; k < PatternData::kNumParams; k++)
            {
                const uint16_t q = buf[n] | (buf[n + 1] << 8);
                n += 2;
                out.params[t][k] = q / 65535.f;
            }
        *p = out;
        return true;
    }

    /** The file name for slot 0-15: POLLEN01.PAT to POLLEN16.PAT. */
    static void SlotFileName(int slot, char *name, size_t cap)
    {
        if(cap < 13)
            return;
        const int n = slot + 1;
        std::memcpy(name, "POLLEN00.PAT", 13);
        name[6] = static_cast<char>('0' + (n / 10) % 10);
        name[7] = static_cast<char>('0' + n % 10);
    }
};

} // namespace pollen
