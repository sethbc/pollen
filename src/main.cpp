/** Pollen: 16-step groovebox for the Daisy Seed3 Desktop DevKit
 *
 *  Milestone 3: five tracks (kick, snare, hi-hat, percussion, bass), track
 *  select and mute, and per-track pots. See docs/controls.md.
 *
 *  Execution contexts:
 *  - Audio callback (48 kHz, 48-sample blocks): reads controls, handles
 *    button presses, runs the sequencer clock, renders the voices.
 *  - Low-priority callback (250 Hz): draws the LEDs.
 *  - Main loop: prints CPU load over USB serial once a second.
 */
#include "daisy.h"
#include "daisysp.h"
#include "desktop_devkit.h"
#include "pot_takeover.h"
#include "sequencer.h"
#include "voices.h"

using namespace daisy;
using namespace daisy::desktop_devkit;
using pollen::kNumTrackParams;
using pollen::kNumTracks;

static_assert(pollen::Sequencer::kNumTracks == pollen::kNumTracks,
              "sequencer and voices must agree on the track count");

namespace
{
// Track mode button layout (0-based indices)
constexpr int kButtonFirstTrack = 0; // buttons 1-5 select a track
constexpr int kButtonFirstMute  = 8; // buttons 9-13 mute a track
constexpr int kButtonPlay       = 15; // button 16

// Pots (0-based indices)
constexpr int kPotBassCutoff = 4; // pot 5
constexpr int kPotBassRes    = 5; // pot 6
constexpr int kPotTempo      = 7; // pot 8

constexpr float kMinTempo = 60.f;
constexpr float kMaxTempo = 200.f;

// LED brightness levels (0-1)
constexpr float kLedFull        = 1.f;
constexpr float kLedStepOn      = 0.35f;
constexpr float kLedPlayheadOff = 0.12f; // playhead over an empty step
constexpr float kLedUnselected  = 0.15f;

Hardware            hw;
pollen::Sequencer   seq;
pollen::Voices      voices;
pollen::PotTakeover takeover[kNumTrackParams];
CpuLoadMeter        cpu_meter;

volatile bool step_mode      = true;
volatile int  selected_track = pollen::kTrackKick;
volatile bool muted[kNumTracks] = {};

inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }

void SelectTrack(int track)
{
    if(track == selected_track)
        return;
    selected_track = track;
    // The track pots now point at a new track: wait for a real turn
    for(int p = 0; p < kNumTrackParams; p++)
        takeover[p].Reset(hw.pot[p].Value());
}

void HandleButtons()
{
    for(int i = 0; i < static_cast<int>(kNumButtons); i++)
    {
        if(!hw.button[i].RisingEdge())
            continue;
        if(step_mode)
        {
            seq.ToggleStep(selected_track, i);
        }
        else if(i >= kButtonFirstTrack && i < kButtonFirstTrack + kNumTracks)
        {
            SelectTrack(i - kButtonFirstTrack);
        }
        else if(i >= kButtonFirstMute && i < kButtonFirstMute + kNumTracks)
        {
            const int t = i - kButtonFirstMute;
            muted[t]    = !muted[t];
        }
        else if(i == kButtonPlay)
        {
            seq.TogglePlay();
        }
    }
}

void ReadPots()
{
    for(int p = 0; p < kNumTrackParams; p++)
    {
        const float v = hw.pot[p].Value();
        if(takeover[p].Process(v))
            voices.SetParam(selected_track, p, v);
    }
    voices.SetBassFilter(hw.pot[kPotBassCutoff].Value(),
                         hw.pot[kPotBassRes].Value());
    seq.SetTempo(Lerp(kMinTempo, kMaxTempo, hw.pot[kPotTempo].Value()));
}

void AudioCallback(AudioHandle::InputBuffer  in,
                   AudioHandle::OutputBuffer out,
                   size_t                    size)
{
    cpu_meter.OnBlockStart();

    hw.UpdateAllControls();
    step_mode = hw.tog_sw18.Read() == Switch3::POS_UP;
    HandleButtons();
    ReadPots();

    for(size_t i = 0; i < size; i++)
    {
        if(seq.Tick())
        {
            const int step = seq.CurrentStep();
            for(int t = 0; t < kNumTracks; t++)
                if(!muted[t] && seq.StepOn(t, step))
                    voices.Trigger(t);
        }

        float l, r;
        voices.Process(&l, &r);
        // Audio inputs pass straight through, mixed with the voices
        out[0][i] = in[0][i] + l;
        out[1][i] = in[1][i] + r;
    }

    cpu_meter.OnBlockEnd();
}

void DrawLeds(void *)
{
    const int cur   = seq.CurrentStep();
    const int track = selected_track;
    for(int i = 0; i < static_cast<int>(kNumLeds); i++)
    {
        float b = 0.f;
        if(step_mode)
        {
            const bool on = seq.StepOn(track, i);
            if(i == cur)
                b = on ? kLedFull : kLedPlayheadOff;
            else
                b = on ? kLedStepOn : 0.f;
        }
        else if(i >= kButtonFirstTrack && i < kButtonFirstTrack + kNumTracks)
        {
            const int t = i - kButtonFirstTrack;
            if(t == track)
                b = kLedFull;
            else
                b = muted[t] ? 0.f : kLedUnselected;
        }
        else if(i >= kButtonFirstMute && i < kButtonFirstMute + kNumTracks)
        {
            b = muted[i - kButtonFirstMute] ? kLedFull : 0.f;
        }
        else if(i == kButtonPlay)
        {
            b = seq.IsRunning() ? kLedFull : 0.f;
        }
        hw.SetLed(i, b);
    }
    hw.UpdateLeds();

    // Seed LED flashes on each beat while playing
    hw.seed.SetLed(cur >= 0 && (cur % 4) == 0);
}

void LoadDemoPattern()
{
    using namespace pollen;
    for(int i = 0; i < Sequencer::kNumSteps; i++)
    {
        seq.SetStep(kTrackKick, i, i % 4 == 0);
        seq.SetStep(kTrackSnare, i, i % 8 == 4);
        seq.SetStep(kTrackHat, i, i % 2 == 0);
        seq.SetStep(kTrackPerc, i, i == 3 || i == 11 || i == 14);
        seq.SetStep(kTrackBass, i, i % 4 == 2);
    }
}

} // namespace

int main(void)
{
    hw.Init();
    hw.seed.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);
    hw.seed.SetAudioBlockSize(48);
    const float sr = hw.seed.AudioSampleRate();

    seq.Init(sr);
    LoadDemoPattern();
    voices.Init(sr);
    for(int p = 0; p < kNumTrackParams; p++)
        takeover[p].Reset(hw.pot[p].Value());

    cpu_meter.Init(sr, hw.seed.AudioBlockSize());

    Logger<LOGGER_EXTERNAL>::StartLog(false);
    Logger<LOGGER_EXTERNAL>::PrintLine("Pollen milestone 3: five tracks");

    hw.StartLowPriorityCallback(DrawLeds, 250);
    hw.seed.StartAudio(AudioCallback);

    uint32_t last_print = System::GetNow();
    while(true)
    {
        const uint32_t now = System::GetNow();
        if(now - last_print >= 1000)
        {
            last_print = now;
            Logger<LOGGER_EXTERNAL>::PrintLine(
                "CPU avg " FLT_FMT(1) "%%  max " FLT_FMT(1) "%%  tempo "
                FLT_FMT(1),
                FLT_VAR(1, cpu_meter.GetAvgCpuLoad() * 100.f),
                FLT_VAR(1, cpu_meter.GetMaxCpuLoad() * 100.f),
                FLT_VAR(1, seq.Tempo()));
        }
        System::Delay(10);
    }
}
