// WYATT grainstorm - MIDI CC via TRS
#include "midi_map.h"
#include "app.h"
#include "util/PersistentStorage.h"
#include <cstdio>
#include <cstring>
#include <new>

using namespace daisy;

namespace app {
namespace midi {

// Target of an entry: parameter ID, pot or button
enum Target : int16_t { T_POT_PITCH = -1, T_POT_LENGTH = -2, T_POT_POSITION = -3, T_POT_DENSITY = -4,
                        // buttons: value >= 64 (change from < 64) or note = press
                        T_REC = -5, T_GRAIN = -6 };

struct Entry {
    const char* name;
    int16_t     target;   // >= 0: ParamId, < 0: Target
    uint8_t     page;     // 1 = GRAIN, 2 = LFO, 9 = SOUND
    uint8_t     cc;       // default CC
};

static const Entry kEntries[kCount] = {
    // GRAIN
    { "COUNT",     P_COUNT_PTS,    1,  14 }, { "SPLAY",     P_SPLAY,        1,  15 },
    { "JITTER",    P_JITTER,       1,  16 }, { "SCAN",      P_SCAN,         1,  17 },
    { "RND PAN",   P_RND_PAN,      1,  18 }, { "RND OCT",   P_RND_OCT,      1,  19 },
    { "WINDOW",    P_WINDOW,       1,  20 }, { "REVERB",    P_REVERB,       1,  21 },
    { "PITCH",     T_POT_PITCH,    1,  22 }, { "LENGTH",    T_POT_LENGTH,   1,  23 },
    { "POSITION",  T_POT_POSITION, 1,  24 }, { "DENSITY",   T_POT_DENSITY,  1,  25 },
    { "REC",       T_REC,          1,  26 }, { "GRAIN",     T_GRAIN,        1,  27 },
    // LFO / envelope follower
    { "LFO1 WAVE", P_LFO1_WAVE,    2,  28 }, { "LFO1 SPD",  P_LFO1_SPD,     2,  29 },
    { "LFO1 RNG",  P_LFO1_RNG,     2,  30 }, { "LFO2 WAVE", P_LFO2_WAVE,    2,  31 },
    { "LFO2 SPD",  P_LFO2_SPD,     2,  85 }, { "LFO2 RNG",  P_LFO2_RNG,     2,  86 },
    { "EF1 SRC",   P_EF1_SRC,      2,  87 }, { "EF1 SPD",   P_EF1_SPD,      2,  88 },
    { "EF1 GAIN",  P_EF1_GAIN,     2,  89 }, { "EF2 SRC",   P_EF2_SRC,      2,  90 },
    { "EF2 SPD",   P_EF2_SPD,      2, 102 }, { "EF2 GAIN",  P_EF2_GAIN,     2, 103 },
    // Sound
    { "RV TIME",   P_RV_TIME,      9, 104 }, { "RV DAMP",   P_RV_DAMP,      9, 105 },
    { "RV HPF",    P_RV_HPF,       9, 106 }, { "IN LVL",    P_IN_LVL,       9, 107 },
    { "OUT LVL",   P_OUT_LVL,      9, 108 },
};

static constexpr uint32_t kMagic       = 0x4753544D; // "GSTM"
static constexpr uint32_t kFlashOffset = 4096 * 8;   // 32 KB (presets from 16 KB)

struct Stored {
    uint32_t magic;
    Map      map;
    bool operator==(const Stored& o) const { return std::memcmp(this, &o, sizeof(Stored)) == 0; }
    bool operator!=(const Stored& o) const { return !operator==(o); }
};

alignas(PersistentStorage<Stored>) static uint8_t storage_mem[sizeof(PersistentStorage<Stored>)];
static PersistentStorage<Stored>* storage = nullptr;

static Map      map_;
static bool     dirty_    = false;
static int      learning_ = -1;
static bool     key_state_[kCount]   = {};  // last state of the button entries (>= 64)
static char     last_msg_[32]        = "";
static uint32_t last_time_           = 0;

const char* Name(int i) { return kEntries[i].name; }
uint8_t     DefaultCc(int i) { return kEntries[i].cc; }
const char* PageTag(int i)
{
    switch (kEntries[i].page) {
        case 1: return "GRN";
        case 2: return "LFO";
        default: return "SND";
    }
}

static Map default_map()
{
    Map m;
    m.valid   = 1;
    m.channel = 0;
    for (int i = 0; i < kCount; i++) m.cc[i] = kEntries[i].cc;
    return m;
}

Map& Current() { return map_; }

void Init()
{
    map_ = default_map();
    Stored def;
    std::memset(&def, 0, sizeof(def));
    def.magic = kMagic;
    def.map   = map_;
    storage   = new (storage_mem) PersistentStorage<Stored>(hw.seed.qspi);
    storage->Init(def, kFlashOffset);
    const Stored& s = storage->GetSettings();
    if (s.magic == kMagic && s.map.valid == 1 && s.map.channel <= 16) map_ = s.map;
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
    if (m.valid != 1 || m.channel > 16) return;
    map_   = m;
    dirty_ = true;
}

void SaveIfChanged()
{
    if (!dirty_ || !storage) return;
    dirty_ = false;
    storage->GetSettings().magic = kMagic;
    storage->GetSettings().map   = map_;
    storage->Save();
}

void StartLearn(int i) { learning_ = i; }
void StopLearn() { learning_ = -1; }
int  Learning() { return learning_; }

const char* LastMessage() { return last_msg_; }
uint32_t    LastMessageTime() { return last_time_; }

static void press(int16_t t)
{
    switch (t) {
        case T_REC:   RequestRec(); break;
        case T_GRAIN: RequestGrain(); break;
        default: break;
    }
}

static void apply_value(int i, uint8_t value)
{
    const int16_t t    = kEntries[i].target;
    const float   norm = value / 127.f;
    if (t >= 0) {
        const auto& d = kParams[t];
        const int   v = d.min + (int)((d.max - d.min) * norm + .5f);
        param[t]      = ClampParam(t, v);
        return;
    }
    if (t <= T_REC) {
        // only trigger on a change to >= 64 (repeated values do not retrigger)
        const bool on = value >= 64;
        if (on && !key_state_[i]) press(t);
        key_state_[i] = on;
        return;
    }
    SetPotOverride(-1 - t, norm); // T_POT_PITCH = -1 -> pot 0 ...
}

bool IsBinary(int i)
{
    const int16_t t = kEntries[i].target;
    if (t >= 0) return kParams[t].max - kParams[t].min == 1;
    return t <= T_REC; // buttons
}

void NoteName(uint8_t note, char* out, int len)
{
    static const char* const n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    snprintf(out, len, "%s%d", n[note % 12], note / 12 - 1); // 60 = C4
}

// Note: every note-on toggles (note off is ignored)
static void toggle_value(int i)
{
    const int16_t t = kEntries[i].target;
    if (t >= 0) {
        const auto& d = kParams[t];
        param[t]      = param[t] == d.min ? d.max : d.min;
        return;
    }
    press(t);
}

static void handle_note(int channel, uint8_t note)
{
    char nn[8];
    NoteName(note, nn, sizeof(nn));
    snprintf(last_msg_, sizeof(last_msg_), "CH%d NOTE %s", channel + 1, nn);
    last_time_ = System::GetNow();
    if (note > 126) return;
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
        if (map_.cc[i] == code) toggle_value(i);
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
    // limited per pass so display and controls never starve
    for (int n = 0; n < 64 && hw.midi.HasEvents(); n++) {
        auto e = hw.midi.PopEvent();
        if (e.type == ControlChange) {
            auto c = e.AsControlChange();
            if (c.control_number < 120) handle_cc(c.channel, c.control_number, c.value);
        } else if (e.type == NoteOn) {
            auto n = e.AsNoteOn();
            if (n.velocity > 0) handle_note(n.channel, n.note);
        }
    }
}

} // namespace midi
} // namespace app
