/** Pollen: 16-step groovebox for the Daisy Seed3 Desktop DevKit
 *
 *  Milestone 6: 16 pattern slots on the SD card. Together with the earlier
 *  milestones: five tracks, swing, accents, bass notes, MIDI and gate sync,
 *  and CV/gate bass out. See docs/controls.md and docs/sync.md.
 *
 *  Execution contexts:
 *  - Audio callback (48 kHz, 48-sample blocks): reads controls, handles
 *    button presses, runs the sequencer clock, renders the voices.
 *  - Low-priority callback (250 Hz): draws the LEDs.
 *  - MIDI receive interrupt: counts realtime messages (clock, start, stop).
 *  - Main loop: sends queued MIDI out messages, saves and loads patterns on
 *    the SD card, prints status once a second.
 */
#include "daisy.h"
#include "daisysp.h"
#include "desktop_devkit.h"
#include "fatfs.h"
#include "pattern_file.h"
#include "pot_takeover.h"
#include "sequencer.h"
#include "spsc_queue.h"
#include "voices.h"

using namespace daisy;
using namespace daisy::desktop_devkit;
using pollen::kNumTrackParams;
using ClockSource = pollen::Sequencer::ClockSource;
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

// Sync
constexpr uint8_t  kMidiChannel     = 0;    // bass notes go out on channel 1
constexpr uint32_t kMidiClockTimeout = 500;  // ms without clock = not synced
constexpr uint32_t kGateClockTimeout = 2000; // ms without gate = not synced

// CV out. The DevKit's DAC range is not documented yet: this assumes
// 0-5 V across the 12-bit range. Check with a meter and adjust.
constexpr float kDacMaxVolts  = 5.f;
constexpr int   kCvLowestNote = 24; // C1 = 0 V, then 1 V per octave

// Patterns
constexpr int      kNumSlots    = 16;
constexpr uint32_t kSaveHoldMs  = 1000; // hold a slot this long to save
constexpr uint32_t kFlashMs     = 400;  // LED flash after a save or error

constexpr float kMinTempo = 60.f;
constexpr float kMaxTempo = 200.f;

// LED brightness levels (0-1)
constexpr float kLedFull        = 1.f;
constexpr float kLedStepOn      = 0.3f;
constexpr float kLedStepAccent  = 0.6f;
constexpr float kLedPlayheadOff = 0.12f; // playhead over an empty step
constexpr float kLedUnselected  = 0.15f;
constexpr float kLedSlotSaved   = 0.25f;

Hardware            hw;
pollen::Sequencer   seq;
pollen::Voices      voices;
pollen::PotTakeover takeover[kNumTrackParams];
daisysp::Limiter    limiter[2];
CpuLoadMeter        cpu_meter;

// The step button being held in step mode, or -1. While a bass step is held,
// pot 1 sets its note. A step is toggled on release, unless its note was
// edited while it was held.
// MIDI out messages, queued by the audio callback, sent by the main loop
struct MidiOut
{
    uint8_t bytes[3];
    uint8_t len;
};
pollen::SpscQueue<MidiOut, 64> midi_out;

// MIDI realtime messages, counted in the MIDI receive interrupt. Each count
// only goes up; the audio callback keeps its own copy of what it has handled.
volatile uint32_t midi_clocks_rx  = 0;
volatile uint32_t midi_starts_rx  = 0;
volatile uint32_t midi_stops_rx   = 0;
volatile uint32_t last_midi_clock = 0;
uint32_t          midi_clocks_done = 0;
uint32_t          midi_starts_done = 0;
uint32_t          midi_stops_done  = 0;
uint32_t          last_gate_clock  = 0;
bool              have_midi_clock  = false;
bool              have_gate_clock  = false;

// Bass note state for MIDI and CV/gate out
int      bass_midi_note   = -1; // note sounding on MIDI out, or -1
uint32_t gate_samples_left = 0;
uint32_t step_period       = 6000; // samples between the last two steps
uint32_t samples_since_step = 0;
bool     was_running        = false;

// Pattern slots. The audio callback asks for a save or load; the main loop
// does the SD card work and hands a loaded pattern back to the audio
// callback, which applies it between blocks.
SdmmcHandler          sdmmc;
FatFSInterface        fsi;
FIL                   pattern_fil;
bool                  sd_mounted = false;
uint8_t               pattern_buf[pollen::PatternFile::kSize];
pollen::PatternData   load_staging;
volatile int          save_request   = -1;
volatile int          load_request   = -1;
volatile bool         load_ready     = false;
volatile int          loaded_slot    = -1;
volatile int          current_slot   = -1;
volatile uint16_t     slot_saved     = 0; // bit per slot with a file on SD
volatile uint32_t     flash_until    = 0;
volatile bool         flash_is_error = false;
int                   pattern_held   = -1;
bool                  pattern_saved  = false;

int                 held_step   = -1;
bool                held_edited = false;
pollen::PotTakeover note_takeover;

enum class Mode
{
    kStep,    // SW18 up
    kTrack,   // SW18 center
    kPattern, // SW18 down
};

volatile Mode mode           = Mode::kStep;
volatile int  selected_track = pollen::kTrackKick;
volatile bool muted[kNumTracks] = {};

inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }

void SendMidi(uint8_t b0, uint8_t b1, uint8_t b2, uint8_t len)
{
    MidiOut m = {{b0, b1, b2}, len};
    midi_out.Push(m); // drops the message if the queue is full
}

void MidiRealtime(MidiEvent &e)
{
    // Runs in the MIDI receive interrupt: count and get out
    switch(e.srt_type)
    {
        case TimingClock:
            midi_clocks_rx = midi_clocks_rx + 1;
            last_midi_clock = System::GetNow();
            break;
        case Start:
        case Continue: midi_starts_rx = midi_starts_rx + 1; break;
        case Stop: midi_stops_rx = midi_stops_rx + 1; break;
        default: break;
    }
}

void BassNoteOff()
{
    if(bass_midi_note >= 0)
    {
        SendMidi(0x80 | kMidiChannel, bass_midi_note, 0, 3);
        bass_midi_note = -1;
    }
}

uint16_t VoltsToDac(float volts)
{
    const float code = volts / kDacMaxVolts * 4095.f;
    return static_cast<uint16_t>(daisysp::fclamp(code, 0.f, 4095.f));
}

/** Picks the clock source and feeds external pulses to the sequencer. */
void HandleSync()
{
    const uint32_t now = System::GetNow();

    // Gate in 1 = clock (one pulse per step), gate in 2 = reset
    const bool gate_pulse = hw.gate_in[0].Trig();
    if(gate_pulse)
        last_gate_clock = now;
    have_midi_clock = midi_clocks_rx != midi_clocks_done
                      || (have_midi_clock
                          && now - last_midi_clock < kMidiClockTimeout);
    have_gate_clock
        = gate_pulse || (have_gate_clock && now - last_gate_clock < kGateClockTimeout);

    // MIDI clock wins over gate, and gate wins over the internal clock
    if(have_midi_clock)
        seq.SetClockSource(ClockSource::kMidi);
    else if(have_gate_clock)
        seq.SetClockSource(ClockSource::kGate);
    else
        seq.SetClockSource(ClockSource::kInternal);

    // MIDI start and stop control playback
    const uint32_t starts = midi_starts_rx;
    if(starts != midi_starts_done)
    {
        midi_starts_done = starts;
        seq.SetClockSource(ClockSource::kMidi);
        seq.Start();
    }
    const uint32_t stops = midi_stops_rx;
    if(stops != midi_stops_done)
    {
        midi_stops_done = stops;
        seq.Stop();
    }

    // Feed the pulses. MIDI clock is passed through to MIDI out.
    const uint32_t clocks = midi_clocks_rx;
    while(midi_clocks_done != clocks)
    {
        midi_clocks_done++;
        seq.ExternalPulse();
        SendMidi(0xF8, 0, 0, 1);
    }
    if(gate_pulse)
        seq.ExternalPulse();
    if(hw.gate_in[1].Trig())
        seq.Reset();

    // Playback changes go out as MIDI start and stop
    const bool running = seq.IsRunning();
    if(running != was_running)
    {
        SendMidi(running ? 0xFA : 0xFC, 0, 0, 1);
        if(!running)
        {
            BassNoteOff();
            gate_samples_left = 0;
            hw.SetDacOut(DacHandle::Channel::TWO, 0);
        }
        was_running = running;
    }
}

/** Sends the bass step to MIDI out and CV/gate out. */
void OutputBassStep(int step)
{
    BassNoteOff();
    if(muted[pollen::kTrackBass] || !seq.StepOn(pollen::kTrackBass, step))
        return;
    const int  note   = voices.BassMidiNote(seq.StepNote(pollen::kTrackBass, step));
    const bool accent = seq.StepAccent(pollen::kTrackBass, step);
    SendMidi(0x90 | kMidiChannel, note, accent ? 127 : 100, 3);
    bass_midi_note = note;

    const float volts = (note - kCvLowestNote) / 12.f;
    hw.SetDacOut(DacHandle::Channel::ONE, VoltsToDac(volts));
    hw.SetDacOut(DacHandle::Channel::TWO, 4095);
    gate_samples_left = step_period / 2;
}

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

void HandlePatternButtons()
{
    for(int i = 0; i < kNumSlots; i++)
    {
        const DigitalControl &b = hw.button[i];
        if(b.RisingEdge())
        {
            pattern_held  = i;
            pattern_saved = false;
        }
        if(i != pattern_held)
            continue;
        if(b.Pressed() && !pattern_saved && b.TimeHeldMs() >= kSaveHoldMs)
        {
            save_request  = i; // a long hold saves
            pattern_saved = true;
        }
        else if(b.FallingEdge())
        {
            if(!pattern_saved)
                load_request = i; // a short press loads
            pattern_held = -1;
        }
    }
}

/** Applies a pattern the main loop has loaded. Runs in the audio callback,
 *  so the pattern never changes halfway through a block.
 */
void ApplyLoadedPattern()
{
    if(!load_ready)
        return;
    for(int t = 0; t < kNumTracks; t++)
    {
        for(int s = 0; s < pollen::Sequencer::kNumSteps; s++)
            seq.At(t, s) = load_staging.steps[t][s];
        for(int k = 0; k < kNumTrackParams; k++)
            voices.SetParam(t, k, load_staging.params[t][k]);
    }
    // The pots no longer match the loaded sounds: wait for a real turn
    for(int p = 0; p < kNumTrackParams; p++)
        takeover[p].Reset(hw.pot[p].Value());
    current_slot = loaded_slot;
    load_ready   = false;
}

void HandleButtons()
{
    if(mode == Mode::kStep)
    {
        pattern_held = -1;
        HandleStepButtons();
        return;
    }
    held_step = -1;
    if(mode == Mode::kPattern)
    {
        HandlePatternButtons();
        return;
    }
    pattern_held = -1;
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
    // CV in 1 adds to the bass cutoff, CV in 2 transposes the bass by up to
    // an octave either way. Both CV ins read -1 to 1.
    const float cutoff = daisysp::fclamp(
        hw.pot[kPotBassCutoff].Value() + hw.cv[0].Value() * 0.5f, 0.f, 1.f);
    voices.SetBassFilter(cutoff, hw.pot[kPotBassRes].Value());
    voices.SetBassTranspose(static_cast<int>(roundf(hw.cv[1].Value() * 12.f)));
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
    switch(hw.tog_sw18.Read())
    {
        case Switch3::POS_UP: mode = Mode::kStep; break;
        case Switch3::POS_DOWN: mode = Mode::kPattern; break;
        default: mode = Mode::kTrack; break;
    }
    ApplyLoadedPattern();
    HandleButtons();
    ReadPots();
    HandleSync();

    for(size_t i = 0; i < size; i++)
    {
        samples_since_step++;
        if(gate_samples_left > 0 && --gate_samples_left == 0)
            hw.SetDacOut(DacHandle::Channel::TWO, 0);

        if(seq.Tick())
        {
            const int step = seq.CurrentStep();
            if(step > 0)
                step_period = samples_since_step;
            samples_since_step = 0;
            OutputBassStep(step);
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

    // MIDI clock out from the internal clock (external clock is passed
    // through in HandleSync)
    for(int n = seq.TakeClockPulses(); n > 0; n--)
        SendMidi(0xF8, 0, 0, 1);

    // Keep the mix from clipping when several accented hits line up
    limiter[0].ProcessBlock(out[0], size, 1.f);
    limiter[1].ProcessBlock(out[1], size, 1.f);

    cpu_meter.OnBlockEnd();
}

void DrawLeds(void *)
{
    const int      cur   = seq.CurrentStep();
    const int      track = selected_track;
    const uint32_t now   = System::GetNow();
    const bool     flashing = now < flash_until;
    const bool     blink    = (now / 100) % 2 == 0;
    for(int i = 0; i < static_cast<int>(kNumLeds); i++)
    {
        float b = 0.f;
        if(mode == Mode::kPattern)
        {
            if(flashing && flash_is_error)
                b = blink ? kLedFull : 0.f; // SD card problem: all blink
            else if(i == current_slot)
                b = (flashing && !blink) ? 0.f : kLedFull;
            else if(i == pattern_held && hw.button[i].TimeHeldMs() > 300)
                b = blink ? kLedFull : 0.f; // keep holding to save
            else if(slot_saved & (1u << i))
                b = kLedSlotSaved;
        }
        else if(mode == Mode::kStep)
        {
            const bool on = seq.StepOn(track, i);
            if(i == cur)
                b = on ? kLedFull : kLedPlayheadOff;
            else if(on)
                b = seq.StepAccent(track, i) ? kLedStepAccent : kLedStepOn;
        }
        else if(i >= kButtonFirstTrack && i < kButtonFirstTrack + kNumTracks)
        {
            const int t = i - kButtonFirstTrack; // track mode from here on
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

void Flash(bool error)
{
    flash_is_error = error;
    flash_until    = System::GetNow() + kFlashMs;
}

bool MountSd()
{
    if(!sd_mounted)
        sd_mounted = f_mount(&fsi.GetSDFileSystem(), fsi.GetSDPath(), 1)
                     == FR_OK;
    return sd_mounted;
}

void ScanSlots()
{
    uint16_t saved = 0;
    if(MountSd())
    {
        char    name[13];
        FILINFO info;
        for(int i = 0; i < kNumSlots; i++)
        {
            pollen::PatternFile::SlotFileName(i, name, sizeof(name));
            if(f_stat(name, &info) == FR_OK)
                saved |= 1u << i;
        }
    }
    slot_saved = saved;
}

/** Saves the playing pattern to a slot. Runs in the main loop. */
bool SavePattern(int slot)
{
    pollen::PatternData p;
    for(int t = 0; t < kNumTracks; t++)
    {
        for(int s = 0; s < pollen::Sequencer::kNumSteps; s++)
            p.steps[t][s] = seq.At(t, s);
        for(int k = 0; k < kNumTrackParams; k++)
            p.params[t][k] = voices.Param(t, k);
    }
    const size_t len
        = pollen::PatternFile::Encode(p, pattern_buf, sizeof(pattern_buf));

    char name[13];
    pollen::PatternFile::SlotFileName(slot, name, sizeof(name));
    if(!MountSd()
       || f_open(&pattern_fil, name, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK)
    {
        sd_mounted = false; // card may have been swapped: remount next time
        return false;
    }
    UINT       written = 0;
    const bool ok = f_write(&pattern_fil, pattern_buf, len, &written) == FR_OK
                    && written == len;
    return (f_close(&pattern_fil) == FR_OK) && ok;
}

/** Reads a slot into load_staging. Runs in the main loop. */
bool LoadPattern(int slot)
{
    char name[13];
    pollen::PatternFile::SlotFileName(slot, name, sizeof(name));
    if(!MountSd() || f_open(&pattern_fil, name, FA_READ) != FR_OK)
    {
        sd_mounted = false;
        return false;
    }
    UINT read = 0;
    const bool ok
        = f_read(&pattern_fil, pattern_buf, sizeof(pattern_buf), &read) == FR_OK;
    f_close(&pattern_fil);
    return ok
           && pollen::PatternFile::Decode(pattern_buf, read, &load_staging);
}

void HandlePatternRequests()
{
    using Log = Logger<LOGGER_EXTERNAL>;
    const int save = save_request;
    if(save >= 0)
    {
        save_request = -1;
        if(SavePattern(save))
        {
            slot_saved   = slot_saved | (1u << save);
            current_slot = save;
            Flash(false);
            Log::PrintLine("Saved pattern %d", save + 1);
        }
        else
        {
            Flash(true);
            Log::PrintLine("Could not save pattern %d: check the SD card",
                           save + 1);
        }
    }
    const int load = load_request;
    if(load >= 0 && !load_ready)
    {
        load_request = -1;
        if(LoadPattern(load))
        {
            loaded_slot = load;
            load_ready  = true; // the audio callback applies it
            Log::PrintLine("Loaded pattern %d", load + 1);
        }
        else
        {
            Flash(true);
            Log::PrintLine("Could not load pattern %d: empty slot or SD error",
                           load + 1);
        }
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
    limiter[0].Init();
    limiter[1].Init();
    for(int p = 0; p < kNumTrackParams; p++)
        takeover[p].Reset(hw.pot[p].Value());

    cpu_meter.Init(sr, hw.seed.AudioBlockSize());

    Logger<LOGGER_EXTERNAL>::StartLog(false);
    Logger<LOGGER_EXTERNAL>::PrintLine("Pollen milestone 6: pattern slots");

    // SD card for pattern slots
    SdmmcHandler::Config sd_cfg;
    sd_cfg.Defaults();
    sd_cfg.speed = SdmmcHandler::Speed::STANDARD;
    sdmmc.Init(sd_cfg);
    FatFSInterface::Config fsi_cfg;
    fsi_cfg.media = FatFSInterface::Config::MEDIA_SD;
    fsi.Init(fsi_cfg);
    ScanSlots();

    hw.SetDacOut(DacHandle::Channel::ONE, 0);
    hw.SetDacOut(DacHandle::Channel::TWO, 0);
    hw.midi.StartReceiveRt(MidiRealtime);

    hw.StartLowPriorityCallback(DrawLeds, 250);
    hw.seed.StartAudio(AudioCallback);

    uint32_t last_print = System::GetNow();
    while(true)
    {
        // Send queued MIDI out messages straight away, so clock out has
        // little jitter. UART sends block, so they stay out of the audio
        // callback.
        MidiOut m;
        while(midi_out.Pop(&m))
            hw.midi.SendMessage(m.bytes, m.len);

        // Drain other MIDI input (notes etc.) that Pollen ignores for now,
        // and restart receiving after a UART error
        while(hw.midi.HasEvents())
            hw.midi.PopEvent();
        hw.midi.Listen();

        HandlePatternRequests();

        const uint32_t now = System::GetNow();
        if(now - last_print >= 1000)
        {
            last_print = now;
            Logger<LOGGER_EXTERNAL>::PrintLine(
                "CPU avg " FLT_FMT(1) "%%  max " FLT_FMT(1) "%%  tempo "
                FLT_FMT(1) "  swing " FLT_FMT(2) "  clock %s",
                FLT_VAR(1, cpu_meter.GetAvgCpuLoad() * 100.f),
                FLT_VAR(1, cpu_meter.GetMaxCpuLoad() * 100.f),
                FLT_VAR(1, seq.Tempo()),
                FLT_VAR(2, seq.Swing()),
                have_midi_clock   ? "MIDI"
                : have_gate_clock ? "gate"
                                  : "internal");
        }
    }
}
