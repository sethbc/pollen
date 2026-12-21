/** Pollen: 16-step groovebox for the Daisy Seed3 Desktop DevKit
 *
 *  Milestone 4: five tracks with swing, accents, a bass note per step and a
 *  limiter on the output. See docs/controls.md.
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
constexpr int kPotSwing      = 6; // pot 7
constexpr int kPotTempo      = 7; // pot 8
constexpr int kPotNote       = 0; // pot 1 sets a held bass step's note

constexpr float kMinTempo = 60.f;
constexpr float kMaxTempo = 200.f;

// LED brightness levels (0-1)
constexpr float kLedFull        = 1.f;
constexpr float kLedStepOn      = 0.3f;
constexpr float kLedStepAccent  = 0.6f;
constexpr float kLedPlayheadOff = 0.12f; // playhead over an empty step
constexpr float kLedUnselected  = 0.15f;

Hardware            hw;
pollen::Sequencer   seq;
pollen::Voices      voices;
pollen::PotTakeover takeover[kNumTrackParams];
daisysp::Limiter    limiter[2];
CpuLoadMeter        cpu_meter;

// The step button being held in step mode, or -1. While a bass step is held,
// pot 1 sets its note. A step is toggled on release, unless its note was
// edited while it was held.
int                 held_step   = -1;
bool                held_edited = false;
pollen::PotTakeover note_takeover;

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

void HandleStepButtons()
{
    const bool accent_mode = hw.tog_sw17.Pressed();
    for(int i = 0; i < static_cast<int>(kNumButtons); i++)
    {
        if(hw.button[i].RisingEdge())
        {
            held_step   = i;
            held_edited = false;
            note_takeover.Reset(hw.pot[kPotNote].Value());
        }
        else if(hw.button[i].FallingEdge() && i == held_step)
        {
            if(!held_edited)
            {
                if(accent_mode)
                    seq.ToggleAccent(selected_track, i);
                else
                    seq.ToggleStep(selected_track, i);
            }
            held_step = -1;
            // Pot 1 goes back to the track parameter only after a new turn
            takeover[kPotNote].Reset(hw.pot[kPotNote].Value());
        }
    }

    if(held_step >= 0 && selected_track == pollen::kTrackBass)
    {
        const float v = hw.pot[kPotNote].Value();
        if(note_takeover.Process(v))
        {
            seq.SetNote(selected_track,
                        held_step,
                        static_cast<int>(
                            roundf(v * pollen::Sequencer::kMaxNote)));
            seq.SetStep(selected_track, held_step, true);
            held_edited = true;
        }
    }
}

void HandleButtons()
{
    if(step_mode)
    {
        HandleStepButtons();
        return;
    }
    held_step = -1;
    for(int i = 0; i < static_cast<int>(kNumButtons); i++)
    {
        if(!hw.button[i].RisingEdge())
            continue;
        if(i >= kButtonFirstTrack && i < kButtonFirstTrack + kNumTracks)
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
        // Pot 1 edits the held step's note instead, while one is held
        if(p == kPotNote && held_step >= 0)
            continue;
        const float v = hw.pot[p].Value();
        if(takeover[p].Process(v))
            voices.SetParam(selected_track, p, v);
    }
    voices.SetBassFilter(hw.pot[kPotBassCutoff].Value(),
                         hw.pot[kPotBassRes].Value());
    seq.SetSwing(Lerp(0.5f, pollen::Sequencer::kMaxSwing,
                      hw.pot[kPotSwing].Value()));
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
                    voices.Trigger(
                        t, seq.StepAccent(t, step), seq.StepNote(t, step));
        }

        float l, r;
        voices.Process(&l, &r);
        // Audio inputs pass straight through, mixed with the voices
        out[0][i] = in[0][i] + l;
        out[1][i] = in[1][i] + r;
    }

    // Keep the mix from clipping when several accented hits line up
    limiter[0].ProcessBlock(out[0], size, 1.f);
    limiter[1].ProcessBlock(out[1], size, 1.f);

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
            else if(on)
                b = seq.StepAccent(track, i) ? kLedStepAccent : kLedStepOn;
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
    seq.ToggleAccent(kTrackKick, 0);
    seq.ToggleAccent(kTrackSnare, 12);
    seq.SetNote(kTrackBass, 6, 7);
    seq.SetNote(kTrackBass, 14, 12);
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
    limiter[0].Init();
    limiter[1].Init();
    for(int p = 0; p < kNumTrackParams; p++)
        takeover[p].Reset(hw.pot[p].Value());

    cpu_meter.Init(sr, hw.seed.AudioBlockSize());

    Logger<LOGGER_EXTERNAL>::StartLog(false);
    Logger<LOGGER_EXTERNAL>::PrintLine("Pollen milestone 4: swing, accents, notes");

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
                FLT_FMT(1) "  swing " FLT_FMT(2),
                FLT_VAR(1, cpu_meter.GetAvgCpuLoad() * 100.f),
                FLT_VAR(1, cpu_meter.GetMaxCpuLoad() * 100.f),
                FLT_VAR(1, seq.Tempo()),
                FLT_VAR(2, seq.Swing()));
        }
        System::Delay(10);
    }
}
