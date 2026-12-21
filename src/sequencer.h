#pragma once

#include <cstdint>

namespace pollen
{
/** 16-step sequencer clock and pattern for one track.
 *
 *  Tick() is called once per audio sample. It counts samples with a phase
 *  accumulator, so step timing is sample-accurate and tempo changes take
 *  effect smoothly. A step is a 16th note: four steps per beat.
 *
 *  This class has no hardware dependencies so it can be unit tested on the
 *  host (see tests/sequencer_test.cpp).
 */
class Sequencer
{
  public:
    static constexpr int   kNumSteps = 16;
    static constexpr float kMinBpm   = 30.f;
    static constexpr float kMaxBpm   = 300.f;

    void Init(float sample_rate)
    {
        sample_rate_ = sample_rate;
        running_     = false;
        pending_     = false;
        current_     = -1;
        phase_       = 0.f;
        for(auto &s : steps_)
            s = false;
        SetTempo(120.f);
    }

    /** Sets the tempo in beats per minute, clamped to kMinBpm..kMaxBpm. */
    void SetTempo(float bpm)
    {
        if(bpm < kMinBpm)
            bpm = kMinBpm;
        if(bpm > kMaxBpm)
            bpm = kMaxBpm;
        bpm_ = bpm;
        // steps per second = bpm / 60 * 4
        phase_inc_ = (bpm_ * 4.f / 60.f) / sample_rate_;
    }

    float Tempo() const { return bpm_; }

    /** Starts playback from step 1. The next Tick() fires step 1. */
    void Start()
    {
        running_ = true;
        pending_ = true;
        phase_   = 0.f;
        current_ = -1;
    }

    /** Stops playback. CurrentStep() returns -1 while stopped. */
    void Stop()
    {
        running_ = false;
        pending_ = false;
        current_ = -1;
    }

    void TogglePlay() { running_ ? Stop() : Start(); }

    bool IsRunning() const { return running_; }

    /** The step that is playing (0..15), or -1 when stopped. */
    int CurrentStep() const { return current_; }

    void ToggleStep(int idx)
    {
        if(idx >= 0 && idx < kNumSteps)
            steps_[idx] = !steps_[idx];
    }

    void SetStep(int idx, bool on)
    {
        if(idx >= 0 && idx < kNumSteps)
            steps_[idx] = on;
    }

    bool StepOn(int idx) const
    {
        return idx >= 0 && idx < kNumSteps && steps_[idx];
    }

    /** Advances the clock by one sample.
     *  @return true on the sample where a new step begins. CurrentStep() then
     *  holds the new step; check StepOn(CurrentStep()) to decide whether to
     *  trigger the voice.
     */
    bool Tick()
    {
        if(!running_)
            return false;
        if(pending_)
        {
            pending_ = false;
            current_ = 0;
            return true;
        }
        phase_ += phase_inc_;
        if(phase_ >= 1.f)
        {
            phase_ -= 1.f;
            current_ = (current_ + 1) % kNumSteps;
            return true;
        }
        return false;
    }

  private:
    float sample_rate_ = 48000.f;
    float bpm_         = 120.f;
    float phase_       = 0.f;
    float phase_inc_   = 0.f;
    // Written from the audio callback, read from the LED callback. Single
    // aligned stores are atomic on the Cortex-M7, so a torn read can only
    // show a step one frame late.
    volatile int  current_ = -1;
    volatile bool running_ = false;
    bool          pending_ = false;
    volatile bool steps_[kNumSteps] = {};
};

} // namespace pollen
