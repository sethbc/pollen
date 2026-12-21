// Host unit tests for pollen::Sequencer. Run with `make test`.
#include "../src/sequencer.h"

#include "check.h"

#include <cmath>
#include <cstdlib>

using pollen::Sequencer;

static void TestStoppedDoesNothing()
{
    Sequencer s;
    s.Init(48000.f);
    for(int i = 0; i < 100000; i++)
        CHECK(!s.Tick());
    CHECK(s.CurrentStep() == -1);
}

static void TestStartFiresStepOneImmediately()
{
    Sequencer s;
    s.Init(48000.f);
    s.Start();
    CHECK(s.Tick());
    CHECK(s.CurrentStep() == 0);
}

static void TestStepLengthAt120Bpm()
{
    // 120 BPM = 8 sixteenth steps per second = 6000 samples per step at 48 kHz
    Sequencer s;
    s.Init(48000.f);
    s.SetTempo(120.f);
    s.Start();
    s.Tick(); // step 1
    int samples = 0;
    while(!s.Tick())
        samples++;
    samples++;
    CHECK(std::abs(samples - 6000) <= 1);
    CHECK(s.CurrentStep() == 1);
}

static void TestBarLengthHasNoDrift()
{
    // 16 steps at 97 BPM: 16 * 48000 * 60 / (97 * 4) = 118762.9 samples
    Sequencer s;
    s.Init(48000.f);
    s.SetTempo(97.f);
    s.Start();
    s.Tick();
    long samples = 0;
    int  steps   = 0;
    while(steps < 16)
    {
        samples++;
        if(s.Tick())
            steps++;
    }
    CHECK(s.CurrentStep() == 0); // wrapped back to step 1
    CHECK(std::labs(samples - 118763) <= 16);
}

static void TestStepToggle()
{
    Sequencer s;
    s.Init(48000.f);
    CHECK(!s.StepOn(2, 3));
    s.ToggleStep(2, 3);
    CHECK(s.StepOn(2, 3));
    CHECK(!s.StepOn(1, 3)); // tracks are independent
    s.ToggleStep(2, 3);
    CHECK(!s.StepOn(2, 3));
    s.ToggleStep(0, 16); // out of range is ignored
    s.ToggleStep(0, -1);
    s.ToggleStep(5, 0);
    s.ToggleStep(-1, 0);
    CHECK(!s.StepOn(0, 16));
    CHECK(!s.StepOn(5, 0));
}

static void TestTempoClamp()
{
    Sequencer s;
    s.Init(48000.f);
    s.SetTempo(5.f);
    CHECK(s.Tempo() == Sequencer::kMinBpm);
    s.SetTempo(1000.f);
    CHECK(s.Tempo() == Sequencer::kMaxBpm);
}

static void TestStopAndRestart()
{
    Sequencer s;
    s.Init(48000.f);
    s.Start();
    for(int i = 0; i < 20000; i++)
        s.Tick();
    CHECK(s.CurrentStep() > 0);
    s.TogglePlay();
    CHECK(!s.IsRunning());
    CHECK(s.CurrentStep() == -1);
    s.TogglePlay();
    CHECK(s.Tick());
    CHECK(s.CurrentStep() == 0);
}

static long SamplesUntilNextStep(Sequencer &s)
{
    long n = 0;
    do
        n++;
    while(!s.Tick());
    return n;
}

static void TestSwing()
{
    // At 120 BPM a step is 6000 samples. With swing 0.66, even steps are
    // 7920 and odd steps 4080; a pair stays 12000.
    Sequencer s;
    s.Init(48000.f);
    s.SetTempo(120.f);
    s.SetSwing(0.66f);
    s.Start();
    s.Tick(); // step 1 (even)
    const long even = SamplesUntilNextStep(s);
    const long odd  = SamplesUntilNextStep(s);
    CHECK(std::labs(even - 7920) <= 2);
    CHECK(std::labs(odd - 4080) <= 2);
    CHECK(std::labs(even + odd - 12000) <= 2);
}

static void TestSwingClamp()
{
    Sequencer s;
    s.Init(48000.f);
    s.SetSwing(0.1f);
    CHECK(s.Swing() == 0.5f);
    s.SetSwing(0.9f);
    CHECK(s.Swing() == Sequencer::kMaxSwing);
}

static void TestAccentAndNotes()
{
    Sequencer s;
    s.Init(48000.f);
    s.ToggleAccent(0, 2); // accenting an off step turns it on
    CHECK(s.StepOn(0, 2));
    CHECK(s.StepAccent(0, 2));
    s.ToggleAccent(0, 2);
    CHECK(s.StepOn(0, 2));
    CHECK(!s.StepAccent(0, 2));
    s.SetNote(4, 7, 12);
    CHECK(s.StepNote(4, 7) == 12);
    s.SetNote(4, 7, 99);
    CHECK(s.StepNote(4, 7) == Sequencer::kMaxNote);
    s.SetNote(4, 7, -3);
    CHECK(s.StepNote(4, 7) == 0);
}

static void TestMidiClock()
{
    Sequencer s;
    s.Init(48000.f);
    s.SetClockSource(Sequencer::ClockSource::kMidi);
    s.Start();
    CHECK(!s.Tick()); // nothing until the first clock pulse
    s.ExternalPulse(); // first pulse plays step 1
    CHECK(s.Tick());
    CHECK(s.CurrentStep() == 0);
    for(int i = 0; i < 5; i++)
        s.ExternalPulse();
    CHECK(!s.Tick()); // 5 pulses are not a step yet
    s.ExternalPulse();
    CHECK(s.Tick());
    CHECK(s.CurrentStep() == 1);
    CHECK(!s.Tick());
}

static void TestMidiClockSwing()
{
    // Swing 0.66 splits each 12-pulse pair into 8 + 4
    Sequencer s;
    s.Init(48000.f);
    s.SetSwing(0.66f);
    s.SetClockSource(Sequencer::ClockSource::kMidi);
    s.Start();
    s.ExternalPulse();
    s.Tick(); // step 1
    int pulses = 0;
    do
    {
        s.ExternalPulse();
        pulses++;
    } while(!s.Tick());
    CHECK(pulses == 8);
    pulses = 0;
    do
    {
        s.ExternalPulse();
        pulses++;
    } while(!s.Tick());
    CHECK(pulses == 4);
}

static void TestGateClockAndReset()
{
    Sequencer s;
    s.Init(48000.f);
    s.SetClockSource(Sequencer::ClockSource::kGate);
    s.Start();
    for(int i = 0; i < 6; i++)
    {
        s.ExternalPulse();
        CHECK(s.Tick());
        CHECK(s.CurrentStep() == i);
    }
    s.Reset();
    s.ExternalPulse();
    CHECK(s.Tick());
    CHECK(s.CurrentStep() == 0);
}

static void TestPulsesIgnoredWhenStoppedOrInternal()
{
    Sequencer s;
    s.Init(48000.f);
    s.SetClockSource(Sequencer::ClockSource::kGate);
    s.ExternalPulse(); // stopped
    CHECK(!s.Tick());
    s.SetClockSource(Sequencer::ClockSource::kInternal);
    s.Start();
    CHECK(s.Tick()); // internal start
    s.ExternalPulse(); // ignored on the internal clock
    CHECK(!s.Tick());
}

static void TestInternalClockOut()
{
    // 24 PPQN: 96 pulses per 16-step bar, whatever the swing
    Sequencer s;
    s.Init(48000.f);
    s.SetTempo(133.f);
    s.SetSwing(0.7f);
    s.Start();
    int steps  = 0;
    int pulses = 0;
    while(true)
    {
        const bool step = s.Tick();
        if(step && ++steps == 17) // back to step 1 of the next bar
            break;
        pulses += s.TakeClockPulses();
    }
    CHECK(std::abs(pulses - 96) <= 1);
}

int main()
{
    TestMidiClock();
    TestMidiClockSwing();
    TestGateClockAndReset();
    TestPulsesIgnoredWhenStoppedOrInternal();
    TestInternalClockOut();
    TestSwing();
    TestSwingClamp();
    TestAccentAndNotes();
    TestStoppedDoesNothing();
    TestStartFiresStepOneImmediately();
    TestStepLengthAt120Bpm();
    TestBarLengthHasNoDrift();
    TestStepToggle();
    TestTempoClamp();
    TestStopAndRestart();
    return Report("sequencer");
}
