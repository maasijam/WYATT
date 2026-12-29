// WYATT dada - audio callback: clock, sequencer, four voices, sends, compressor, gate input
#include "app.h"
#include "cv.h"
#include "fx.h"
#include "midi_map.h"
#include "voice.h"
#include <algorithm>
#include <cmath>

using namespace daisy;
using dada::kBlock;

namespace app {

wyatt::DaisyWyatt hw;
ILI9341UiDriver   tft;
tftlib::Tft_lib   tft_lib;
CpuLoadMeter      cpu_meter;
Sequencer         seq;

static dada::Voice             voice[kSlots];
static uint8_t DTCM_MEM_SECTION __attribute__((aligned(8))) voice_memory[kSlots][dada::Voice::kMemory];
static dada::SendFx            send_fx[2];
static dada::SendFx::Memory DSY_SDRAM_BSS fx_memory[2];
static dada::Compressor        compressor;

// -----------------------------------------------------------------------------
// Commands from the main loop
// -----------------------------------------------------------------------------
enum Command : uint8_t { CMD_NONE, CMD_START, CMD_CONTINUE, CMD_STOP };
static volatile uint8_t command         = CMD_NONE;
static volatile bool    reset_request   = false;
static volatile int8_t  pattern_request = -1;
static volatile bool    fill_source[4]  = {}; // panel, MIDI, gate, modulation
static volatile bool    fill_now        = false;
static volatile float   manual_hit[kSlots] = {}; // velocity, 0 = none
static volatile bool    dice_request    = false;

struct SampleHandover {
    dada::Sample  sample;
    volatile bool pending;
};
static SampleHandover handover[kSlots];
static volatile bool  running = false;

void SetPlay(bool on, bool from_start) { command = !on ? CMD_STOP : from_start ? CMD_START : CMD_CONTINUE; }
void TogglePlay() { SetPlay(!seq.Running(), true); }
void ResetPosition() { reset_request = true; }
void SelectPattern(int p) { pattern_request = (int8_t)std::clamp(p, 0, kPatterns - 1); }
void SetFill(int source, bool on) { fill_source[source] = on; }
bool FillActive() { return fill_now; }
void Trigger(int slot, float velocity) { manual_hit[slot] = std::clamp(velocity, 0.01f, 1.f); }
void RequestDice() { dice_request = true; }
bool TakeDiceRequest()
{
    if (!dice_request) return false;
    dice_request = false;
    return true;
}

void SetSlotSample(int slot, const int16_t* data, uint32_t frames, float rate)
{
    SampleHandover& h = handover[slot];
    h.sample          = { data, frames, rate };
    if (!running) {
        voice[slot].SetSample(h.sample);
        return;
    }
    __DMB();
    h.pending = true;
    for (int i = 0; i < 10 && h.pending; i++) System::Delay(1);
}

// -----------------------------------------------------------------------------
// Display values
// -----------------------------------------------------------------------------
static volatile float    peak_l = 0.f, peak_r = 0.f;
static volatile float    slot_peak[kSlots] = {};
static volatile uint32_t hit_count[kSlots] = {};
static volatile float    sample_pos[kSlots] = { -1.f, -1.f, -1.f, -1.f };

Levels   GetLevels() { return { peak_l, peak_r }; }
float    SlotLevel(int slot) { return slot_peak[slot]; }
uint32_t Hits(int slot) { return hit_count[slot]; }
float    SamplePosition(int slot) { return sample_pos[slot]; }
float    Reduction() { return compressor.ReductionDb(); }

float KnobPosition(int pot)
{
    static const int kKnob[4] = { wyatt::DaisyWyatt::KNOB_1, wyatt::DaisyWyatt::KNOB_2, wyatt::DaisyWyatt::KNOB_3,
                                  wyatt::DaisyWyatt::KNOB_4 };
    // the pots do not quite reach their ends: make sure that 0 and 1 do
    return std::clamp((hw.GetKnobValue(kKnob[pot]) - 0.5f) * 1.015f + 0.5f, 0.f, 1.f);
}

// -----------------------------------------------------------------------------
// Gate input with the resolution of one sample (from WYATT betty): an interrupt notes the time of every edge
// -----------------------------------------------------------------------------
struct Edge { uint32_t tick; bool level; };
static constexpr uint32_t kEdges = 32;
static volatile uint32_t  edge_write = 0, edge_read = 0;
static Edge               edges[kEdges];
static constexpr uint32_t kGateLine = 1u << 12; // D0 = PB12

void OnGateEdge()
{
    const uint32_t tick = DWT->CYCCNT;
    if (edge_write - edge_read >= kEdges) { // far beyond any clock: pause until the next block
        EXTI_D1->IMR1 &= ~kGateLine;
        return;
    }
    edges[edge_write % kEdges] = { tick, (GPIOB->IDR & kGateLine) != 0 };
    edge_write                 = edge_write + 1;
}

static void start_gate_interrupt()
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; // cycle counter
    DWT->LAR = 0xC5ACCE55;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    SYSCFG->EXTICR[3] = (SYSCFG->EXTICR[3] & ~SYSCFG_EXTICR4_EXTI12) | SYSCFG_EXTICR4_EXTI12_PB;
    EXTI->RTSR1 |= kGateLine;
    EXTI->FTSR1 |= kGateLine;
    EXTI_D1->PR1 = kGateLine;
    EXTI_D1->IMR1 |= kGateLine;
    HAL_NVIC_SetPriority(EXTI15_10_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
    // The interrupt has to get through during the audio callback. MIDI moves down together with the audio, because both use
    // the same queue
    for (IRQn_Type irq : { DMA1_Stream0_IRQn, DMA1_Stream1_IRQn, DMA1_Stream5_IRQn, USART1_IRQn }) HAL_NVIC_SetPriority(irq, 1, 0);
}

// Returns the sample of a rising edge in this block, -1 = none. level: state at the end of the block
static int read_gate(bool* level_out, size_t size)
{
    static uint32_t last  = 0;
    static bool     level = false;
    const uint32_t  now   = DWT->CYCCNT;
    const uint32_t  span  = std::max<uint32_t>(1, now - last);
    int             rise  = -1;
    while (edge_read != edge_write) {
        const Edge     e   = edges[edge_read % kEdges];
        const uint32_t age = now - e.tick;
        if ((int32_t)age < 0) break; // came after the start of this block
        const int at = age >= span ? 0 : (int)std::min<uint64_t>(size - 1, (uint64_t)(span - age) * size / span);
        if (e.level && !level && rise < 0) rise = at;
        level     = e.level;
        edge_read = edge_read + 1;
    }
    if (edge_read == edge_write) { // the level itself has the last word, should an edge get lost
        const bool now_level = hw.Gate();
        if (now_level && !level && rise < 0) rise = (int)size - 1;
        level = now_level;
    }
    EXTI_D1->IMR1 |= kGateLine;
    last       = now;
    *level_out = level;
    return rise;
}

// -----------------------------------------------------------------------------
// Audio
// -----------------------------------------------------------------------------
static uint32_t           settle        = 0;
static constexpr uint32_t kSettleBlocks = 400; // 0.2 s: ignore gates until the inputs have settled

struct SlotGains { float l, r, s1l, s1r, s2l, s2r; };
static SlotGains            gain_now[kSlots] = {}, gain_to[kSlots] = {};
static dada::VoiceParams    vp[kSlots] = {};
static Sequencer::Settings  settings = {};
static float                out_gain = 0.f;

static inline float unit(float v) { return std::clamp(v, 0.f, 1.f); }

static void control()
{
    hw.ProcessAnalogControls();
    cv::Process();

    const float tune_all = cv::ModSemitones(MT_TUNE_ALL), decay_all = cv::Mod(MT_DECAY_ALL);
    fill_source[3] = cv::ModGate(MT_FILL);
    const bool fill = fill_source[0] || fill_source[1] || fill_source[2] || fill_source[3];
    fill_now        = fill;
    for (int i = 0; i < kSlots; i++) {
        const int16_t*     p = &param[SlotId(i, 0)];
        dada::VoiceParams& v = vp[i];
        v.sound       = p[SP_MODEL];
        v.p[0]        = p[SP_P1] * 0.01f + cv::Mod(MT_P1 + i);
        v.p[1]        = p[SP_P2] * 0.01f + cv::Mod(MT_P2 + i);
        v.p[2]        = p[SP_P3] * 0.01f;
        v.tune        = p[SP_TUNE] * 0.01f + tune_all + cv::ModSemitones(MT_TUNE + i);
        v.pitch_env   = p[SP_PENV] * 0.01f;
        v.pitch_decay = p[SP_PDEC] * 0.01f;
        v.attack      = p[SP_ATTACK] * 0.01f;
        v.hold        = p[SP_HOLD] * 0.01f;
        v.decay       = p[SP_DECAY] * 0.01f + decay_all + cv::Mod(MT_DECAY + i);
        v.color       = p[SP_COLOR] * 0.01f;

        const float lvl = unit(p[SP_LEVEL] * 0.01f + cv::Mod(MT_LEVEL + i));
        const float g   = lvl * lvl;
        // constant power, 0 dB in the center
        const float pan = std::clamp(p[SP_PAN] * 0.01f + cv::Mod(MT_PAN + i) * 2.f, -1.f, 1.f);
        const float pl  = std::sqrt(1.f - pan), pr = std::sqrt(1.f + pan);
        const float s   = param[P_SENDS] == SEND_PRE ? 0.5f : g; // PRE: independent of LEVEL
        const float s1  = p[SP_FX1] * 0.01f, s2 = p[SP_FX2] * 0.01f;
        gain_to[i]      = { g * pl, g * pr, s * s1 * s1 * pl, s * s1 * s1 * pr, s * s2 * s2 * pl, s * s2 * s2 * pr };

        float d = p[SP_DENS] * 0.01f + cv::Mod(MT_DENS + i) * 2.f;
        // FILL adds hits, except on tracks that are protected from the dice
        if (fill && p[SP_RND_PAT] > 0) d = std::max(d, 0.f) + 0.35f;
        settings.density[i] = std::clamp(d, -1.f, 1.f);
        settings.mute[i]    = p[SP_MUTE] != 0;
    }
    const int   clock  = param[P_CLOCK];
    static const uint8_t kDiv[4] = { 96, 48, 24, 4 };
    static const uint8_t kChain[4] = { 1, 2, 4, 8 }, kBars[5] = { 0, 1, 2, 4, 8 };
    settings.bpm       = param[P_BPM];
    settings.external  = clock != CLK_INT;
    settings.pulse     = clock == CLK_MIDI ? 4 : kDiv[param[P_CLKDIV] & 3];
    settings.swing     = param[P_SWING] * 0.01f;
    settings.chain     = kChain[param[P_CHAIN] & 3];
    settings.resync    = kBars[std::min<int>(param[P_POLY], 4)];
    settings.auto_dice = kBars[std::min<int>(param[P_AUTO], 4)];
    settings.fill      = fill;

    const float bpm = seq.Bpm() > 0.f ? seq.Bpm() : settings.bpm;
    send_fx[0].SetParams({ param[P_FX1_TYPE], dada::FxPosition(param[P_FX1_TYPE], param[P_FX1_A]) + cv::Mod(MT_FX1_A), param[P_FX1_B] * 0.01f + cv::Mod(MT_FX1_B),
                           param[P_FX1_C] * 0.01f }, bpm);
    send_fx[1].SetParams({ param[P_FX2_TYPE], dada::FxPosition(param[P_FX2_TYPE], param[P_FX2_A]) + cv::Mod(MT_FX2_A), param[P_FX2_B] * 0.01f + cv::Mod(MT_FX2_B),
                           param[P_FX2_C] * 0.01f }, bpm);
    compressor.Set(param[P_COMP_THR], param[P_COMP_RATIO], param[P_COMP_ATK] * 0.01f, param[P_COMP_REL] * 0.01f);
}

// Gate input, modulation gates, MIDI and the buttons
static void handle_events(size_t size, Hit extra[kSlots])
{
    bool       level;
    int        rise  = read_gate(&level, size);
    const auto ev    = midi::ProcessEvents();
    const bool ready = settle >= kSettleBlocks;
    if (!ready) {
        settle++;
        rise  = -1;
        level = false;
    }
    const int clock = param[P_CLOCK];

    // --- commands ---
    const uint8_t cmd = command;
    if (cmd != CMD_NONE) {
        command = CMD_NONE;
        if (cmd == CMD_START) seq.Start();
        else if (cmd == CMD_CONTINUE) seq.Continue();
        else seq.Stop();
    }
    if (pattern_request >= 0) {
        seq.SelectPattern(pattern_request);
        pattern_request = -1;
    }
    if (reset_request) {
        reset_request = false;
        seq.Restart(0);
    }
    for (int i = 0; i < kSlots; i++) {
        const float v = manual_hit[i];
        if (v > 0.f) {
            manual_hit[i] = 0.f;
            extra[i]      = { true, 0, v, 0.f };
        }
        if (ev.velocity[i] > 0.f) extra[i] = { true, 0, ev.velocity[i], 0.f };
    }

    // --- MIDI clock ---
    if (clock == CLK_MIDI) {
        if (ev.start) seq.Start();
        if (ev.resume) seq.Continue();
        if (ev.stop) seq.Stop();
        if (ev.clock) seq.Pulse(0);
    }

    // --- gate input. With CLOCK = GATE it is the clock ---
    fill_source[2] = clock != CLK_GATE && param[P_GATE] == GATE_FILL && level;
    if (clock == CLK_GATE) {
        if (rise >= 0) seq.Pulse(rise);
    }
    else {
        const int mode = param[P_GATE];
        if (mode == GATE_RUN && ready) {
            static bool prev = false;
            if (level && !prev) seq.Start();
            else if (!level && prev) seq.Stop();
            prev = level;
        }
        if (rise >= 0) {
            if (mode == GATE_RANDOM) dice_request = true;
            else if (mode == GATE_RESET) seq.Restart(rise);
            else if (mode >= GATE_TRIG1) extra[mode - GATE_TRIG1] = { true, rise, 0.9f, 0.f };
        }
    }

    // --- modulation gates ---
    static bool prev[MT_COUNT] = {};
    auto        edge           = [&](int t) {
        const bool now = ready && cv::ModGate(t), r = now && !prev[t];
        prev[t] = now;
        return r;
    };
    if (edge(MT_RESET)) seq.Restart(0);
    if (edge(MT_RANDOM)) dice_request = true;
    for (int i = 0; i < kSlots; i++)
        if (edge(MT_TRIG + i)) extra[i] = { true, 0, 0.9f, 0.f };
}

static void audio_callback(AudioHandle::InputBuffer in, AudioHandle::OutputBuffer out, size_t size)
{
    // size = kBlock
    const uint32_t start = DWT->CYCCNT;
    cpu_meter.OnBlockStart();
    static uint32_t phase = 0;
    if ((phase++ & 1) == 0) control();

    Hit hits[kSlots], extra[kSlots] = {};
    handle_events(size, extra);
    seq.Process(settings, hits, size);
    if (seq.TakeDice()) dice_request = true;

    for (int i = 0; i < kSlots; i++) {
        if (handover[i].pending) {
            voice[i].SetSample(handover[i].sample);
            handover[i].pending = false;
        }
        if (extra[i].on) hits[i] = extra[i];
        if (hits[i].on) hit_count[i] = hit_count[i] + 1;
    }
    // choke groups: a hit stops the other slots of its group, the last hit wins
    for (int i = 0; i < kSlots; i++) {
        const int group = SlotVal(i, SP_CHOKE);
        if (!hits[i].on || group == 0) continue;
        for (int k = 0; k < kSlots; k++)
            if (k != i && SlotVal(k, SP_CHOKE) == group && (!hits[k].on || hits[k].at < hits[i].at)) voice[k].Choke();
    }

    // Should the engine ever need more time than there is, the main loop would never run again and the controls would
    // hang. In this case leave out 2 ms of sound from time to time
    static uint32_t overload = 0, pause = 0;
    float bus_l[kBlock] = {}, bus_r[kBlock] = {}, s1l[kBlock] = {}, s1r[kBlock] = {}, s2l[kBlock] = {}, s2r[kBlock] = {};
    if (pause > 0) pause--;
    else {
        for (int i = 0; i < kSlots; i++) {
            float     buf[kBlock];
            const int at = hits[i].on ? std::clamp(hits[i].at, 0, (int)size - 1) : 0;
            if (at > 0) voice[i].Render(vp[i], false, 0.f, 0.f, buf, at);
            voice[i].Render(vp[i], hits[i].on, hits[i].velocity, hits[i].tune, buf + at, size - at);
            sample_pos[i] = voice[i].Position();

            SlotGains&       g = gain_now[i];
            const SlotGains& t = gain_to[i];
            const float      k = 1.f / (float)size;
            const SlotGains  d = { (t.l - g.l) * k, (t.r - g.r) * k, (t.s1l - g.s1l) * k, (t.s1r - g.s1r) * k, (t.s2l - g.s2l) * k, (t.s2r - g.s2r) * k };
            float            peak = 0.f;
            for (size_t n = 0; n < size; n++) {
                g.l += d.l;
                g.r += d.r;
                g.s1l += d.s1l;
                g.s1r += d.s1r;
                g.s2l += d.s2l;
                g.s2r += d.s2r;
                const float x = buf[n];
                bus_l[n] += x * g.l;
                bus_r[n] += x * g.r;
                s1l[n] += x * g.s1l;
                s1r[n] += x * g.s1r;
                s2l[n] += x * g.s2l;
                s2r[n] += x * g.s2r;
                peak = std::max(peak, std::fabs(x));
            }
            g            = t;
            const float v = unit(peak) * std::max(t.l, t.r);
            slot_peak[i]  = std::max(v, slot_peak[i] * 0.995f);
        }
        send_fx[0].Process(s1l, s1r, size);
        send_fx[1].Process(s2l, s2r, size);
        for (size_t n = 0; n < size; n++) {
            bus_l[n] += s1l[n] + s2l[n];
            bus_r[n] += s1r[n] + s2r[n];
        }
        compressor.Process(bus_l, bus_r, size);
    }

    const float lvl = param[P_OUT_LVL] * 0.01f, to = lvl * lvl * 1.25f, inc = (to - out_gain) / (float)size;
    float       pl = 0.f, pr = 0.f;
    for (size_t n = 0; n < size; n++) {
        out_gain += inc;
        out[0][n] = dada::SoftClip(bus_l[n] * out_gain);
        out[1][n] = dada::SoftClip(bus_r[n] * out_gain);
        pl        = std::max(pl, std::fabs(out[0][n]));
        pr        = std::max(pr, std::fabs(out[1][n]));
    }
    out_gain = to;
    peak_l   = std::max(pl, peak_l * 0.995f);
    peak_r   = std::max(pr, peak_r * 0.995f);

    cv::ProcessFollowers(in[0], in[1], out[0], out[1], size);
    cpu_meter.OnBlockEnd();
    static constexpr uint32_t kLimit = (uint32_t)(480e6f * kBlock / 48000.f * 0.97f);
    overload = DWT->CYCCNT - start > kLimit ? overload + 1 : 0;
    if (overload >= 20) { // 10 ms without a break
        overload = 0;
        pause    = 4;
    }
}

// -----------------------------------------------------------------------------
// Init
// -----------------------------------------------------------------------------
void InitEngine()
{
    for (int i = 0; i < kSlots; i++) SlotVal(i, SP_MODEL) = DefaultValue(SlotId(i, SP_MODEL));
    for (int i = 0; i < P_COUNT; i++) param[i] = DefaultValue(i);
    for (auto& p : pattern) ClearPattern(p);
    for (int i = 0; i < kSlots; i++) {
        voice[i].Init(voice_memory[i]);
        handover[i].pending = false;
    }
    for (int i = 0; i < 2; i++) send_fx[i].Init(&fx_memory[i]);
    compressor.Init();
    seq.Init(48000.f);
    cpu_meter.Init(hw.AudioSampleRate(), hw.AudioBlockSize());
    for (auto& k : hw.knob) k.SetSampleRate(kControlRate); // read by control()
}

void StartAudio()
{
    hw.StartAudio(audio_callback);
    running = true;
    start_gate_interrupt();
}

} // namespace app

extern "C" void EXTI15_10_IRQHandler(void)
{
    if (EXTI_D1->PR1 & (1u << 12)) {
        EXTI_D1->PR1 = 1u << 12;
        app::OnGateEdge();
    }
}
