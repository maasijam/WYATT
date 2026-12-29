// WYATT hwtest - MIDI input and output
#include "midi_test.h"
#include <cstdio>
#include <cstring>

using namespace daisy;

namespace app {
namespace midi {

static constexpr uint32_t kTimeout = 50; // ms

static char     lines_[kLines][28] = {};
static uint32_t count_             = 0;

static Loop     loop_    = {};
static bool     waiting_ = false;
static uint32_t sent_ms_ = 0, sent_us_ = 0;
static uint8_t  note_ = 0, velocity_ = 0, channel_ = 0;

uint32_t    Count() { return count_; }
const char* Line(int i) { return lines_[i]; }
const Loop& LoopResult() { return loop_; }

// Without this the module can hang at power-up when MIDI data is already arriving: a byte that nobody has read raises an
// error interrupt as soon as the reception starts, and libDaisy stops receiving without stopping its DMA stream
void Start()
{
    USART_TypeDef* u = USART1;
    u->CR1 &= ~USART_CR1_UE; // OVRDIS can only be changed with UE = 0
    u->CR3 |= USART_CR3_OVRDIS;
    u->CR1 |= USART_CR1_UE;
    u->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF | USART_ICR_IDLECF;
    (void)u->RDR;
    hw.midi.StartReceive();
    u->CR3 &= ~USART_CR3_EIE; // noise while plugging in must not stop the reception
    u->CR1 &= ~USART_CR1_PEIE;
}

static void add_line(const MidiEvent& e)
{
    char      text[28];
    const int ch = e.channel + 1, a = e.data[0], b = e.data[1];
    switch (e.type) {
        case NoteOn: snprintf(text, sizeof(text), "NOTE ON   ch%2d %3d %3d", ch, a, b); break;
        case NoteOff: snprintf(text, sizeof(text), "NOTE OFF  ch%2d %3d %3d", ch, a, b); break;
        case ControlChange: snprintf(text, sizeof(text), "CC        ch%2d %3d %3d", ch, a, b); break;
        case ProgramChange: snprintf(text, sizeof(text), "PROGRAM   ch%2d %3d", ch, a); break;
        case ChannelPressure: snprintf(text, sizeof(text), "PRESSURE  ch%2d %3d", ch, a); break;
        case PitchBend: snprintf(text, sizeof(text), "BEND      ch%2d %5d", ch, (b << 7 | a) - 8192); break;
        case SystemRealTime:
            snprintf(text, sizeof(text), "%s",
                     e.srt_type == TimingClock ? "CLOCK" : e.srt_type == daisy::Start ? "START"
                     : e.srt_type == Continue ? "CONTINUE" : e.srt_type == Stop ? "STOP" : "REALTIME");
            break;
        default: snprintf(text, sizeof(text), "OTHER MESSAGE"); break;
    }
    if (std::strcmp(text, "CLOCK") == 0 && std::strcmp(lines_[0], "CLOCK") == 0) return; // one line is enough
    std::memmove(lines_[1], lines_[0], sizeof(lines_[0]) * (kLines - 1));
    std::memcpy(lines_[0], text, sizeof(text));
}

void SendNote(bool on)
{
    uint8_t data[3] = { static_cast<uint8_t>(on ? 0x90 : 0x80), 60, static_cast<uint8_t>(on ? 100 : 0) };
    hw.midi.SendMessage(data, 3);
}

void StartLoop()
{
    if (loop_.run == Run::RUNNING) return;
    loop_     = {};
    loop_.run = Run::RUNNING;
    waiting_  = false;
}

static void send_next()
{
    // all 16 channels, all bits of note and velocity
    channel_  = loop_.sent & 15;
    note_     = (loop_.sent * 37 + 5) & 127;
    velocity_ = 1 + (loop_.sent * 53) % 127;
    uint8_t data[3] = { static_cast<uint8_t>(0x90 | channel_), note_, velocity_ };
    sent_ms_        = System::GetNow();
    sent_us_        = System::GetUs();
    hw.midi.SendMessage(data, 3);
    loop_.sent++;
    waiting_ = true;
}

static void step_loop()
{
    if (waiting_) {
        if (System::GetNow() - sent_ms_ < kTimeout) return;
        waiting_ = false; // lost
        if (loop_.sent == 8 && loop_.received == 0) loop_.sent = kMessages; // no cable, no need to wait for the rest
    }
    if (loop_.sent < kMessages) {
        send_next();
        return;
    }
    loop_.run     = Run::DONE;
    const State r = loop_.received == kMessages && loop_.wrong == 0 ? OK : FAIL;
    SetState(IT_MIDI_IN, r);
    SetState(IT_MIDI_OUT, r);
}

void Process()
{
    hw.midi.Listen();
    while (hw.midi.HasEvents()) {
        const MidiEvent e = hw.midi.PopEvent();
        count_++;
        add_line(e);
        if (loop_.run != Run::RUNNING) {
            if (GetState(IT_MIDI_IN) != OK) SetState(IT_MIDI_IN, OK);
            continue;
        }
        if (e.type == SystemRealTime) continue; // clock of another device
        if (waiting_ && e.type == NoteOn && e.channel == channel_ && e.data[0] == note_ && e.data[1] == velocity_) {
            const uint32_t us = System::GetUs() - sent_us_;
            if (us > loop_.longest_us) loop_.longest_us = us;
            loop_.received++;
            waiting_ = false;
        }
        else loop_.wrong++;
    }
    if (loop_.run == Run::RUNNING) step_loop();
}

} // namespace midi
} // namespace app
