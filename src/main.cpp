/** Pollen: 16-step groovebox for the Daisy Seed3 Desktop DevKit
 *
 *  Milestone 2: one kick track, 16 step buttons with a playhead LED, a tempo
 *  pot and play/stop.
 *
 *  Controls (see docs/controls.md):
 *  - SW18 up (step mode): buttons 1-16 toggle steps.
 *  - SW18 center or down (track mode): button 9 mutes the kick,
 *    button 16 is play/stop.
 *  - Pots 1-4: kick tune, decay, tone, level. Pot 8: tempo, 60-200 BPM.
 *
 *  Execution contexts:
 *  - Audio callback (48 kHz, 48-sample blocks): reads controls, handles
 *    button presses, runs the sequencer clock, renders the kick.
 *  - Low-priority callback (250 Hz): draws the LEDs.
 *  - Main loop: prints CPU load over USB serial once a second.
 */
#include "daisy.h"
#include "daisysp.h"
#include "desktop_devkit.h"
#include "sequencer.h"

using namespace daisy;
using namespace daisy::desktop_devkit;

namespace
{
constexpr int kButtonMute     = 8;  // button 9
constexpr int kButtonPlay     = 15; // button 16
constexpr int kPotKickTune    = 0;
constexpr int kPotKickDecay   = 1;
constexpr int kPotKickTone    = 2;
constexpr int kPotKickLevel   = 3;
constexpr int kPotTempo       = 7;
constexpr float kMinTempo     = 60.f;
constexpr float kMaxTempo     = 200.f;

// LED brightness levels (0-1)
constexpr float kLedStepOn     = 0.35f;
constexpr float kLedPlayhead   = 1.f;
constexpr float kLedPlayheadOff = 0.12f; // playhead over an empty step

Hardware                hw;
pollen::Sequencer       seq;
daisysp::AnalogBassDrum kick;
CpuLoadMeter            cpu_meter;

volatile bool kick_muted = false;
volatile bool step_mode  = true;
float         kick_level = 0.8f;

inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }

void HandleButtons()
{
    for(int i = 0; i < static_cast<int>(kNumButtons); i++)
    {
        if(!hw.button[i].RisingEdge())
            continue;
        if(step_mode)
        {
            seq.ToggleStep(i);
        }
        else if(i == kButtonMute)
        {
            kick_muted = !kick_muted;
        }
        else if(i == kButtonPlay)
        {
            seq.TogglePlay();
        }
    }
}

void ReadPots()
{
    seq.SetTempo(
        Lerp(kMinTempo, kMaxTempo, hw.pot[kPotTempo].Value()));
    // Tune: 30-90 Hz, exponential so the low end gets more travel
    const float tune = hw.pot[kPotKickTune].Value();
    kick.SetFreq(30.f * powf(3.f, tune));
    kick.SetDecay(Lerp(0.05f, 1.f, hw.pot[kPotKickDecay].Value()));
    kick.SetTone(hw.pot[kPotKickTone].Value());
    kick_level = hw.pot[kPotKickLevel].Value();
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
        bool trig = false;
        if(seq.Tick())
            trig = !kick_muted && seq.StepOn(seq.CurrentStep());

        const float k = kick.Process(trig) * kick_level;
        // Audio inputs pass straight through, mixed with the kick
        out[0][i] = in[0][i] + k;
        out[1][i] = in[1][i] + k;
    }

    cpu_meter.OnBlockEnd();
}

void DrawLeds(void *)
{
    const int cur = seq.CurrentStep();
    for(int i = 0; i < static_cast<int>(kNumLeds); i++)
    {
        float b = 0.f;
        if(step_mode)
        {
            const bool on = seq.StepOn(i);
            if(i == cur)
                b = on ? kLedPlayhead : kLedPlayheadOff;
            else
                b = on ? kLedStepOn : 0.f;
        }
        else
        {
            if(i == 0)
                b = kLedPlayhead; // track 1 (kick) selected
            else if(i == kButtonMute)
                b = kick_muted ? kLedPlayhead : 0.f;
            else if(i == kButtonPlay)
                b = seq.IsRunning() ? kLedPlayhead : 0.f;
        }
        hw.SetLed(i, b);
    }
    hw.UpdateLeds();

    // Seed LED flashes on each beat while playing
    hw.seed.SetLed(cur >= 0 && (cur % 4) == 0);
}

} // namespace

int main(void)
{
    hw.Init();
    hw.seed.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);
    hw.seed.SetAudioBlockSize(48);
    const float sr = hw.seed.AudioSampleRate();

    seq.Init(sr);
    // A four-on-the-floor pattern so there is something to hear at power-up
    for(int i = 0; i < pollen::Sequencer::kNumSteps; i += 4)
        seq.SetStep(i, true);

    kick.Init(sr);
    kick.SetAccent(0.8f);
    kick.SetAttackFmAmount(0.3f);
    kick.SetSelfFmAmount(0.3f);

    cpu_meter.Init(sr, hw.seed.AudioBlockSize());

    Logger<LOGGER_EXTERNAL>::StartLog(false);
    Logger<LOGGER_EXTERNAL>::PrintLine("Pollen milestone 2: kick track");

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
