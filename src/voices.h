#pragma once

#include "daisysp.h"

namespace pollen
{
/** Track numbers, in button and LED order. */
enum Track
{
    kTrackKick = 0,
    kTrackSnare,
    kTrackHat,
    kTrackPerc,
    kTrackBass,
    kNumTracks
};

/** Each track has four parameters on pots 1-4, all 0-1. */
constexpr int kNumTrackParams = 4;

/** The five sound sources and the stereo mix.
 *
 *  | Track | Pot 1 | Pot 2 | Pot 3 | Pot 4 |
 *  | --- | --- | --- | --- | --- |
 *  | Kick | tune | decay | tone | level |
 *  | Snare | tune | decay | snappy | level |
 *  | Hi-hat | tune | decay | tone | level |
 *  | Perc | pitch | decay | brightness | level |
 *  | Bass | note | decay | env amount | level |
 *
 *  The bass filter cutoff and resonance are separate (pots 5 and 6).
 */
class Voices
{
  public:
    void Init(float sample_rate)
    {
        kick_.Init(sample_rate);
        kick_.SetAccent(kAccentOff);
        kick_.SetAttackFmAmount(0.3f);
        kick_.SetSelfFmAmount(0.3f);

        snare_.Init(sample_rate);
        snare_.SetAccent(kAccentOff);

        hat_.Init(sample_rate);
        hat_.SetAccent(kAccentOff);
        hat_.SetNoisiness(0.5f);

        perc_.Init(sample_rate);
        perc_.SetAccent(kAccentOff);
        perc_.SetStructure(0.4f);

        bass_osc_.Init(sample_rate);
        bass_osc_.SetWaveform(daisysp::Oscillator::WAVE_POLYBLEP_SAW);
        bass_osc_.SetAmp(1.f);
        bass_filter_.Init(sample_rate);
        bass_env_.Init(sample_rate);
        bass_env_.SetTime(daisysp::ADENV_SEG_ATTACK, 0.002f);
        bass_env_.SetMin(0.f);
        bass_env_.SetMax(1.f);

        // Default sound for each track, pots 1-4
        static const float kDefaults[kNumTracks][kNumTrackParams] = {
            {0.4f, 0.5f, 0.5f, 0.8f},  // kick
            {0.4f, 0.4f, 0.6f, 0.6f},  // snare
            {0.5f, 0.3f, 0.6f, 0.4f},  // hat
            {0.4f, 0.4f, 0.5f, 0.5f},  // perc
            {0.25f, 0.3f, 0.5f, 0.6f}, // bass
        };
        for(int t = 0; t < kNumTracks; t++)
        {
            triggers_[t] = false;
            for(int p = 0; p < kNumTrackParams; p++)
                SetParam(t, p, kDefaults[t][p]);
        }
        SetBassFilter(0.3f, 0.3f);
    }

    /** Sets one of a track's four parameters (0-1). */
    void SetParam(int track, int param, float value)
    {
        if(track < 0 || track >= kNumTracks || param < 0
           || param >= kNumTrackParams)
            return;
        params_[track][param] = value;
        switch(track)
        {
            case kTrackKick:
                if(param == 0)
                    kick_.SetFreq(30.f * powf(3.f, value)); // 30-90 Hz
                else if(param == 1)
                    kick_.SetDecay(Lerp(0.05f, 1.f, value));
                else if(param == 2)
                    kick_.SetTone(value);
                break;
            case kTrackSnare:
                if(param == 0)
                    snare_.SetFreq(100.f * powf(4.f, value)); // 100-400 Hz
                else if(param == 1)
                    snare_.SetDecay(value);
                else if(param == 2)
                    snare_.SetSnappy(value);
                break;
            case kTrackHat:
                if(param == 0)
                    hat_.SetFreq(2000.f * powf(4.f, value)); // 2-8 kHz
                else if(param == 1)
                    hat_.SetDecay(value);
                else if(param == 2)
                    hat_.SetTone(value);
                break;
            case kTrackPerc:
                if(param == 0)
                    perc_.SetFreq(100.f * powf(16.f, value)); // 100-1600 Hz
                else if(param == 1)
                    perc_.SetDamping(1.f - value);
                else if(param == 2)
                    perc_.SetBrightness(value);
                break;
            case kTrackBass:
                if(param == 0)
                    bass_root_ = 24.f + roundf(value * 24.f); // C1-C3
                else if(param == 1)
                    bass_env_.SetTime(daisysp::ADENV_SEG_DECAY,
                                      Lerp(0.05f, 1.f, value));
                else if(param == 2)
                    bass_env_amount_ = value;
                break;
            default: break;
        }
    }

    float Param(int track, int param) const
    {
        return params_[track][param];
    }

    /** Transposes the bass, in semitones (from CV in 2). */
    void SetBassTranspose(int semitones) { bass_transpose_ = semitones; }

    /** The MIDI note the bass plays for a step note (0-24 above the root). */
    int BassMidiNote(int step_note) const
    {
        int n = static_cast<int>(bass_root_) + step_note + bass_transpose_;
        if(n < 0)
            n = 0;
        if(n > 127)
            n = 127;
        return n;
    }

    /** Bass filter cutoff and resonance, both 0-1. */
    void SetBassFilter(float cutoff, float resonance)
    {
        bass_cutoff_ = 40.f * powf(200.f, cutoff); // 40 Hz - 8 kHz
        bass_filter_.SetRes(resonance * 0.95f);
    }

    /** Fires a track on the next Process() call.
     *  @param accent plays the hit louder and brighter
     *  @param note semitones above the bass root (bass track only)
     */
    void Trigger(int track, bool accent = false, int note = 0)
    {
        if(track < 0 || track >= kNumTracks)
            return;
        triggers_[track] = true;
        float a          = kAccentOff;
        if(accent)
            a = kAccentOn;
        switch(track)
        {
            case kTrackKick: kick_.SetAccent(a); break;
            case kTrackSnare: snare_.SetAccent(a); break;
            case kTrackHat: hat_.SetAccent(a); break;
            case kTrackPerc: perc_.SetAccent(a); break;
            case kTrackBass:
                bass_note_   = note;
                bass_accent_ = accent;
                break;
            default: break;
        }
    }

    /** Renders one stereo sample. */
    void Process(float *left, float *right)
    {
        const float kick  = kick_.Process(TakeTrigger(kTrackKick));
        const float snare = snare_.Process(TakeTrigger(kTrackSnare));
        const float hat   = hat_.Process(TakeTrigger(kTrackHat));
        const float perc  = perc_.Process(TakeTrigger(kTrackPerc));
        const float bass  = ProcessBass(TakeTrigger(kTrackBass));

        const float k = kick * params_[kTrackKick][3];
        const float s = snare * params_[kTrackSnare][3];
        const float h = hat * params_[kTrackHat][3];
        const float p = perc * params_[kTrackPerc][3];
        const float b = bass * params_[kTrackBass][3];

        // Hat a little right, perc a little left, the rest centred
        *left  = k + s + b + h * 0.35f + p * 0.65f;
        *right = k + s + b + h * 0.65f + p * 0.35f;
    }

  private:
    static constexpr float kAccentOn  = 1.f;
    static constexpr float kAccentOff = 0.6f;

    static float Lerp(float a, float b, float t) { return a + (b - a) * t; }

    bool TakeTrigger(int track)
    {
        const bool t     = triggers_[track];
        triggers_[track] = false;
        return t;
    }

    float ProcessBass(bool trigger)
    {
        if(trigger)
        {
            bass_osc_.SetFreq(daisysp::mtof(BassMidiNote(bass_note_)));
            bass_env_.SetMax(bass_accent_ ? 1.f : 0.7f);
            bass_env_.Trigger();
        }
        const float env = bass_env_.Process();
        // The envelope opens the filter by up to 4 octaves, 5 on an accent
        const float octaves = bass_accent_ ? 5.f : 4.f;
        float cutoff
            = bass_cutoff_ * powf(2.f, bass_env_amount_ * env * octaves);
        if(cutoff > 18000.f)
            cutoff = 18000.f;
        bass_filter_.SetFreq(cutoff);
        return bass_filter_.Process(bass_osc_.Process()) * env;
    }

    daisysp::AnalogBassDrum  kick_;
    daisysp::AnalogSnareDrum snare_;
    daisysp::HiHat<>         hat_;
    daisysp::ModalVoice      perc_;
    daisysp::Oscillator      bass_osc_;
    daisysp::LadderFilter    bass_filter_;
    daisysp::AdEnv           bass_env_;

    float params_[kNumTracks][kNumTrackParams] = {};
    bool  triggers_[kNumTracks]                = {};
    float bass_root_                           = 36.f;
    int   bass_note_                           = 0;
    int   bass_transpose_                      = 0;
    bool  bass_accent_                         = false;
    float bass_env_amount_                     = 0.5f;
    float bass_cutoff_                         = 400.f;
};

} // namespace pollen
