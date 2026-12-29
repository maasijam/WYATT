// WYATT dada - MIDI notes, clock and CC via TRS (from WYATT betty / gene / spock)
#include "midi_map.h"
#include "app.h"
#include "flash.h"
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace daisy;

namespace app {
namespace midi {

// Target of an entry: parameter ID or one of these
enum Target : int16_t {
    T_PLAY   = -1, // note or value >= 64: start / stop
    T_RANDOM = -2, // one roll of the dice
    T_FILL   = -3, // as long as the note is held or the value is >= 64
    T_TRIG   = -10 // -10 .. -13: play a slot
};
static bool is_trig(int16_t t) { return t <= T_TRIG; }

struct Entry {
    const char* name;
    int16_t     target; // >= 0: ParamId, < 0: Target
    uint8_t     cc;     // default CC or note
};

// The order is fixed, because the mapping is stored by position. New entries only at the end
static const Entry kEntries[] = {
    { "TRIG 1", T_TRIG - 0, kNoteFlag | 36 }, { "TRIG 2", T_TRIG - 1, kNoteFlag | 38 },
    { "TRIG 3", T_TRIG - 2, kNoteFlag | 42 }, { "TRIG 4", T_TRIG - 3, kNoteFlag | 46 },
    { "PLAY", T_PLAY, 106 }, { "RANDOM", T_RANDOM, 107 },
    { "FILL", T_FILL, 108 }, { "1 LEVEL", SlotId(0, SP_LEVEL), 20 },
    { "2 LEVEL", SlotId(1, SP_LEVEL), 21 }, { "3 LEVEL", SlotId(2, SP_LEVEL), 22 },
    { "4 LEVEL", SlotId(3, SP_LEVEL), 23 }, { "1 PAN", SlotId(0, SP_PAN), 24 },
    { "2 PAN", SlotId(1, SP_PAN), 25 }, { "3 PAN", SlotId(2, SP_PAN), 26 },
    { "4 PAN", SlotId(3, SP_PAN), 27 }, { "1 TUNE", SlotId(0, SP_TUNE), 28 },
    { "2 TUNE", SlotId(1, SP_TUNE), 29 }, { "3 TUNE", SlotId(2, SP_TUNE), 30 },
    { "4 TUNE", SlotId(3, SP_TUNE), 31 }, { "1 DECAY", SlotId(0, SP_DECAY), 52 },
    { "2 DECAY", SlotId(1, SP_DECAY), 53 }, { "3 DECAY", SlotId(2, SP_DECAY), 54 },
    { "4 DECAY", SlotId(3, SP_DECAY), 55 }, { "1 PARAM 1", SlotId(0, SP_P1), 56 },
    { "2 PARAM 1", SlotId(1, SP_P1), 57 }, { "3 PARAM 1", SlotId(2, SP_P1), 58 },
    { "4 PARAM 1", SlotId(3, SP_P1), 59 }, { "1 PARAM 2", SlotId(0, SP_P2), 60 },
    { "2 PARAM 2", SlotId(1, SP_P2), 61 }, { "3 PARAM 2", SlotId(2, SP_P2), 62 },
    { "4 PARAM 2", SlotId(3, SP_P2), 63 }, { "1 FX1", SlotId(0, SP_FX1), 70 },
    { "2 FX1", SlotId(1, SP_FX1), 71 }, { "3 FX1", SlotId(2, SP_FX1), 72 },
    { "4 FX1", SlotId(3, SP_FX1), 73 }, { "1 FX2", SlotId(0, SP_FX2), 74 },
    { "2 FX2", SlotId(1, SP_FX2), 75 }, { "3 FX2", SlotId(2, SP_FX2), 76 },
    { "4 FX2", SlotId(3, SP_FX2), 77 }, { "1 DENSITY", SlotId(0, SP_DENS), 78 },
    { "2 DENSITY", SlotId(1, SP_DENS), 79 }, { "3 DENSITY", SlotId(2, SP_DENS), 80 },
    { "4 DENSITY", SlotId(3, SP_DENS), 81 }, { "1 MUTE", SlotId(0, SP_MUTE), 82 },
    { "2 MUTE", SlotId(1, SP_MUTE), 83 }, { "3 MUTE", SlotId(2, SP_MUTE), 84 },
    { "4 MUTE", SlotId(3, SP_MUTE), 85 }, { "FX1 A", P_FX1_A, 86 },
    { "FX1 B", P_FX1_B, 87 }, { "FX1 C", P_FX1_C, 88 },
    { "FX2 A", P_FX2_A, 89 }, { "FX2 B", P_FX2_B, 90 },
    { "FX2 C", P_FX2_C, 102 }, { "THRESH", P_COMP_THR, 103 },
    { "BPM", P_BPM, 104 }, { "SWING", P_SWING, 105 },
    { "OUT LVL", P_OUT_LVL, 109 },
};
static_assert(sizeof(kEntries) / sizeof(kEntries[0]) == kCount, "number of MIDI entries");

static constexpr uint32_t kMagic = 0x4441444D; // "DADM"

struct Stored {
    uint32_t magic;
    Map      map;
};
// scratch for writing, not in the DTCM
static Stored stored_;

static Map      map_;
static bool     dirty_    = false;
static int      learning_ = -1;
static bool     key_state_[kCount]   = {};  // last state of the button entries (>= 64)
static char     last_msg_[32]        = "";
static uint32_t last_time_           = 0;

const char* Name(int i) { return kEntries[i].name; }
uint8_t     DefaultCc(int i) { return kEntries[i].cc; }
static Map default_map()
{
    Map m;
    std::memset(&m, 0, sizeof(m));
    m.valid   = 1;
    m.channel = 0;
    for (int i = 0; i < kCount; i++) m.cc[i] = kEntries[i].cc;
    return m;
}

static bool valid(const Map& m) { return m.valid == 1 && m.channel <= 16; }

Map& Current() { return map_; }

void Init()
{
    map_ = default_map();
    std::memcpy(&stored_, flash::Data(flash::kMidi), sizeof(stored_));
    if (stored_.magic == kMagic && valid(stored_.map)) map_ = stored_.map;
}

// WYATT port: robust receive start.
// Without this the module hung at power-up when MIDI data was already
// arriving: the UART is active from hw.Init(), received bytes set the
// overrun flag. Starting the DMA receive then immediately raises an error IRQ,
// libDaisy stops receiving but leaves the circular DMA stream running,
// whose interrupts are no longer acknowledged.
// The processor then hangs in an interrupt loop.
static void uart_quiet(USART_TypeDef* u)
{
    u->CR1 &= ~USART_CR1_UE;          // OVRDIS can only be changed with UE = 0
    u->CR3 |= USART_CR3_OVRDIS;       // overrun no longer raises an error
    u->CR1 |= USART_CR1_UE;
    u->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF
             | USART_ICR_IDLECF;
    (void)u->RDR;
}

void StartReceive()
{
    USART_TypeDef* u = USART1;
    uart_quiet(u);
    hw.midi.StartReceive();
    // error interrupts off: noise/framing errors (e.g. when plugging in)
    // must not stop receiving, the parser discards broken bytes.
    u->CR3 &= ~USART_CR3_EIE;
    u->CR1 &= ~USART_CR1_PEIE;
}

void SetCc(int i, uint8_t cc)
{
    if (cc != kNone) {
        for (int k = 0; k < kCount; k++)
            if (k != i && map_.cc[k] == cc) map_.cc[k] = kNone;
    }
    map_.cc[i] = cc;
    dirty_     = true;
}

void ResetDefaults(int i)
{
    if (i < 0) map_ = default_map();
    else SetCc(i, kEntries[i].cc);
    dirty_ = true;
}

void SetChannel(uint8_t ch)
{
    map_.channel = ch > 16 ? 16 : ch;
    dirty_       = true;
}

void Apply(const Map& m)
{
    if (!valid(m)) return;
    map_   = m;
    dirty_ = true;
}

void SaveIfChanged()
{
    if (!dirty_) return;
    dirty_ = false;
    std::memset(&stored_, 0, sizeof(stored_));
    stored_.magic = kMagic;
    stored_.map   = map_;
    if (std::memcmp(&stored_, flash::Data(flash::kMidi), sizeof(stored_)) != 0) flash::Write(flash::kMidi, &stored_, sizeof(stored_));
}

void StartLearn(int i) { learning_ = i; }
void StopLearn() { learning_ = -1; }
int  Learning() { return learning_; }

const char* LastMessage() { return last_msg_; }
uint32_t    LastMessageTime() { return last_time_; }

static void press(int16_t t)
{
    if (t == T_PLAY) TogglePlay();
    else if (t == T_RANDOM) RequestDice();
}

static void apply_value(int i, uint8_t value)
{
    const int16_t t = kEntries[i].target;
    if (t >= 0) {
        // 64 = center of the bipolar parameters
        const auto& d    = Def(t);
        const float norm = d.min < 0 && d.max == -d.min ? (value < 64 ? value / 128.f : 0.5f + (value - 64) / 126.f) : value / 127.f;
        param[t]         = ClampParam(t, d.min + (int)std::floor((d.max - d.min) * norm + .5f));
        return;
    }
    // only a change of the state counts (repeated values do not retrigger)
    const bool on = value >= 64, was = key_state_[i];
    key_state_[i] = on;
    if (t == T_FILL) SetFill(1, on);
    else if (on && !was) {
        if (is_trig(t)) Trigger(T_TRIG - t, value / 127.f);
        else press(t);
    }
}

bool IsBinary(int i)
{
    const int16_t t = kEntries[i].target;
    return t < 0 || Def(t).max - Def(t).min == 1;
}

void NoteName(uint8_t note, char* out, int len)
{
    static const char* const n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    snprintf(out, len, "%s%d", n[note % 12], note / 12 - 1); // 60 = C4
}

// Notes: buttons and switches react to every note-on, FILL is active as long as the note is held. The triggers have
// already been played by the audio callback
static void note_on(int i)
{
    const int16_t t = kEntries[i].target;
    if (t >= 0) param[t] = param[t] == Def(t).min ? Def(t).max : Def(t).min;
    else if (t == T_FILL) SetFill(1, true);
    else if (!is_trig(t)) press(t);
}

static void handle_note(int channel, uint8_t note)
{
    char nn[8];
    NoteName(note, nn, sizeof(nn));
    snprintf(last_msg_, sizeof(last_msg_), "CH%d NOTE %s", channel + 1, nn);
    last_time_ = System::GetNow();
    if (note > 126) return; // 0xFF = not assigned
    const uint8_t code = kNoteFlag | note;

    if (learning_ >= 0) {
        // notes only for entries with two states; otherwise keep waiting for a CC
        if (IsBinary(learning_)) {
            SetCc(learning_, code);
            learning_ = -1;
        }
        return;
    }
    if (map_.channel != 0 && map_.channel != channel + 1) return;
    for (int i = 0; i < kCount; i++) {
        if (map_.cc[i] == code) note_on(i);
    }
}

static void handle_cc(int channel, uint8_t cc, uint8_t value)
{
    snprintf(last_msg_, sizeof(last_msg_), "CH%d CC%u = %u", channel + 1, (unsigned)cc, (unsigned)value);
    last_time_ = System::GetNow();

    if (learning_ >= 0) {
        SetCc(learning_, cc);
        learning_ = -1;
        return;
    }
    if (map_.channel != 0 && map_.channel != channel + 1) return;
    for (int i = 0; i < kCount; i++) {
        if (map_.cc[i] == cc) apply_value(i, value);
    }
}

// ---------------------------------------------------------------------------
// Audio callback: play notes, pass everything the main loop needs through a small queue
// ---------------------------------------------------------------------------
struct Message { uint8_t is_note, channel, number, value; };
static constexpr uint32_t kMessages = 64;
static Message            msg_[kMessages];
static volatile uint32_t  msg_write_ = 0, msg_read_ = 0;

static void forward(bool is_note, int channel, uint8_t number, uint8_t value)
{
    if (msg_write_ - msg_read_ >= kMessages) return;
    msg_[msg_write_ % kMessages] = { is_note, (uint8_t)channel, number, value };
    msg_write_                   = msg_write_ + 1;
}

Events ProcessEvents()
{
    Events ev = {};
    for (int n = 0; n < 16 && hw.midi.HasEvents(); n++) {
        auto          e  = hw.midi.PopEvent();
        const bool    ok = map_.channel == 0 || map_.channel == e.channel + 1;
        const uint8_t d0 = e.data[0] & 0x7F, d1 = e.data[1] & 0x7F;
        if (e.type == SystemRealTime) {
            if (e.srt_type == TimingClock) ev.clock = true;
            else if (e.srt_type == Start) ev.start = true;
            else if (e.srt_type == Continue) ev.resume = true;
            else if (e.srt_type == Stop) ev.stop = true;
            if (ev.clock) break; // at most one clock per block
        }
        else if (e.type == NoteOn && d1 > 0) {
            forward(true, e.channel, d0, d1);
            if (!ok || learning_ >= 0 || d0 > 126) continue;
            for (int i = 0; i < kSlots; i++) // the first entries are the triggers
                if (map_.cc[i] == (kNoteFlag | d0)) ev.velocity[i] = d1 / 127.f;
        }
        else if (e.type == NoteOff || e.type == NoteOn) {
            if (!ok) continue;
            for (int i = 0; i < kCount; i++)
                if (kEntries[i].target == T_FILL && map_.cc[i] == (kNoteFlag | d0)) SetFill(1, false);
        }
        else if (e.type == ControlChange && d0 < 120) forward(false, e.channel, d0, d1);
    }
    return ev;
}

void Process()
{
    if (!hw.midi.RxActive()) {
        // emergency restart: stop the DMA stream cleanly, clear flags
        DMA1_Stream5->CR &= ~DMA_SxCR_EN;
        while (DMA1_Stream5->CR & DMA_SxCR_EN) {}
        DMA1->HIFCR = DMA_HIFCR_CFEIF5 | DMA_HIFCR_CDMEIF5 | DMA_HIFCR_CTEIF5
                      | DMA_HIFCR_CHTIF5 | DMA_HIFCR_CTCIF5;
        StartReceive();
    }
    while (msg_read_ != msg_write_) {
        const Message m = msg_[msg_read_ % kMessages];
        msg_read_       = msg_read_ + 1;
        if (m.is_note) handle_note(m.channel, m.number);
        else handle_cc(m.channel, m.number, m.value);
    }
}

} // namespace midi
} // namespace app
