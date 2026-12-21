#pragma once

#include <cstdint>

namespace pollen
{
/** 16-step sequencer clock and pattern for kNumTracks tracks.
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
    static constexpr int   kNumSteps  = 16;
    static constexpr int   kNumTracks = 5;
    static constexpr float kMinBpm   = 30.f;
    static constexpr float kMaxBpm   = 300.f;
    static constexpr float kMaxSwing = 0.75f;
    static constexpr int   kMaxNote  = 24; // semitones above the bass root

    /** One step of one track. */
    struct Step
    {
        bool    on;
        bool    accent;
        uint8_t note; // 0..kMaxNote, used by the bass track
    };

    void Init(float sample_rate)
    {
        sample_rate_ = sample_rate;
        running_     = false;
        pending_     = false;
        current_     = -1;
        phase_       = 0.f;
        for(auto &track : steps_)
            for(auto &s : track)
                s = Step{false, false, 0};
        swing_ = 0.5f;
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

    /** Sets swing, from 0.5 (straight) to kMaxSwing.
     *  Swing is the share of each pair of steps taken by the first step, so
     *  at 0.66 the off-beat 16ths land on a triplet.
     */
    void SetSwing(float swing)
    {
        if(swing < 0.5f)
            swing = 0.5f;
        if(swing > kMaxSwing)
            swing = kMaxSwing;
        swing_ = swing;
    }

    float Swing() const { return swing_; }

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

    void ToggleStep(int track, int idx)
    {
        if(Valid(track, idx))
            steps_[track][idx].on = !steps_[track][idx].on;
    }

    void SetStep(int track, int idx, bool on)
    {
        if(Valid(track, idx))
            steps_[track][idx].on = on;
    }

    bool StepOn(int track, int idx) const
    {
        return Valid(track, idx) && steps_[track][idx].on;
    }

    /** Toggles a step's accent. Accenting an off step also turns it on. */
    void ToggleAccent(int track, int idx)
    {
        if(!Valid(track, idx))
            return;
        Step &s = steps_[track][idx];
        if(!s.on)
        {
            s.on     = true;
            s.accent = true;
        }
        else
        {
            s.accent = !s.accent;
        }
    }

    bool StepAccent(int track, int idx) const
    {
        return Valid(track, idx) && steps_[track][idx].accent;
    }

    void SetNote(int track, int idx, int note)
    {
        if(!Valid(track, idx))
            return;
        if(note < 0)
            note = 0;
        if(note > kMaxNote)
            note = kMaxNote;
        steps_[track][idx].note = static_cast<uint8_t>(note);
    }

    int StepNote(int track, int idx) const
    {
        return Valid(track, idx) ? steps_[track][idx].note : 0;
    }

    /** Direct access for saving and loading patterns. */
    Step       &At(int track, int idx) { return steps_[track][idx]; }
    const Step &At(int track, int idx) const { return steps_[track][idx]; }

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
        // Swing stretches even steps and shrinks odd ones, keeping each pair
        // of steps the same total length.
        const float len = (current_ % 2 == 0) ? 2.f * swing_
                                               : 2.f * (1.f - swing_);
        phase_ += phase_inc_ / len;
        if(phase_ >= 1.f)
        {
            phase_ -= 1.f;
            current_ = (current_ + 1) % kNumSteps;
            return true;
        }
        return false;
    }

  private:
    static bool Valid(int track, int idx)
    {
        return track >= 0 && track < kNumTracks && idx >= 0 && idx < kNumSteps;
    }

    float sample_rate_ = 48000.f;
    float bpm_         = 120.f;
    float phase_       = 0.f;
    float phase_inc_   = 0.f;
    float swing_       = 0.5f;
    // Written from the audio callback, read from the LED callback. Single
    // aligned stores are atomic on the Cortex-M7, so a torn read can only
    // show a step one frame late. Steps are edited only from the audio
    // callback; the LED callback only reads them.
    volatile int  current_ = -1;
    volatile bool running_ = false;
    bool          pending_ = false;
    Step          steps_[kNumTracks][kNumSteps] = {};
};

} // namespace pollen
