// Host unit tests for pollen::Sequencer. Run with `make test`.
#include "../src/sequencer.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

static int failures = 0;

#define CHECK(cond)                                                    \
    do                                                                 \
    {                                                                  \
        if(!(cond))                                                    \
        {                                                              \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                \
        }                                                              \
    } while(0)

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
    CHECK(!s.StepOn(3));
    s.ToggleStep(3);
    CHECK(s.StepOn(3));
    s.ToggleStep(3);
    CHECK(!s.StepOn(3));
    s.ToggleStep(16); // out of range is ignored
    s.ToggleStep(-1);
    CHECK(!s.StepOn(16));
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

int main()
{
    TestStoppedDoesNothing();
    TestStartFiresStepOneImmediately();
    TestStepLengthAt120Bpm();
    TestBarLengthHasNoDrift();
    TestStepToggle();
    TestTempoClamp();
    TestStopAndRestart();
    if(failures == 0)
        std::printf("All sequencer tests passed\n");
    return failures == 0 ? 0 : 1;
}
