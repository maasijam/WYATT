// WYATT dada - one drum slot
#include "voice.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace dada {

using namespace app;
using stmlib::SemitonesToRatio;

float AttackTime(float v) { return v <= 0.f ? 0.f : 0.001f * SemitonesToRatio(v * 96.f); }  // 1 .. 256 ms
float HoldTime(float v) { return v <= 0.f ? 0.f : 0.002f * SemitonesToRatio(v * 108.f); }   // 2 ms .. 1 s
float DecayTime(float v) { return 0.02f * SemitonesToRatio(v * 108.f); }                    // 20 ms .. 10 s
float PitchEnvSemitones(float a) { return a * std::fabs(a) * 48.f; }                        // fine around the center

// Output level of the sounds: brings them to about the same peak (measured with the default values)
static const float kGain[kSounds] = {
    1.0f,                                     // SAMPLE
    2.1f, 1.05f, 0.85f, 1.0f, 0.95f, 0.55f,   // Plaits: drums
    0.9f, 0.95f, 1.05f, 0.9f,                 // Peaks
    2.0f, 1.15f, 5.5f, 0.85f, 1.5f,           // Plaits: engines
};

static inline float unit(float v) { return std::clamp(v, 0.f, 1.f); }

void Voice::Init(uint8_t* memory)
{
    memory_ = memory;
    std::memset(memory_, 0, kMemory);
    bd808_.Init();
    bd909_.Init();
    sd808_.Init();
    sd909_.Init();
    hh808_.Init();
    hhring_.Init();
    pk_bd_.Init();
    pk_sd_.Init();
    pk_hh_.Init();
    pk_fm_.Init();
    drive_.Init();
    limiter_.Init();
    lpg_.Init();
    player_     = {};
    ghost_      = {};
    ghost_gain_ = 0.f;
    sound_      = -1;
    stage_      = IDLE;
    env_ = gain_ = pitch_env_ = hold_left_ = note_tune_ = 0.f;
    velocity_   = 1.f;
    choke_gain_ = 1.f;
    choking_    = false;
}

plaits::Engine* Voice::EngineOf(int sound)
{
    switch (sound) {
        case SND_FM: return &fm_;
        case SND_MODAL: return &modal_;
        case SND_STRING: return &string_;
        case SND_PARTICLE: return &particle_;
        case SND_NOISE: return &noise_;
        default: return nullptr;
    }
}

void Voice::SwitchEngine(int sound)
{
    sound_ = sound;
    if (plaits::Engine* e = EngineOf(sound)) {
        // the engines share the memory, like in Plaits
        stmlib::BufferAllocator allocator(memory_, kMemory);
        e->Init(&allocator);
        e->Reset();
    }
    limiter_.Init();
    stage_ = IDLE;
    env_   = 0.f;
    gain_  = 0.f;
}

// ---------------------------------------------------------------------------
// Sample player
// ---------------------------------------------------------------------------
void Voice::SetSample(const Sample& s)
{
    if (player_.on) { // the old sample fades out
        ghost_      = player_;
        ghost_gain_ = gain_;
    }
    player_   = {};
    player_.s = s;
}

void Voice::StartPlayer(const VoiceParams& p)
{
    if (player_.on) {
        ghost_      = player_;
        ghost_gain_ = gain_;
    }
    Player& pl = player_;
    pl.on      = pl.s.data && pl.s.frames > 8;
    if (!pl.on) return;
    const uint32_t n     = pl.s.frames;
    const uint32_t start = (uint32_t)(unit(p.p[0]) * 0.99f * (float)n);
    // LENGTH: square curve, short pieces can be set more finely
    const float    len   = unit(p.p[1]);
    uint32_t       count = (uint32_t)(len * len * (float)(n - start));
    count                = std::clamp<uint32_t>(count, std::min<uint32_t>(48, n - start), n - start);
    pl.reverse           = p.p[2] >= 0.5f;
    pl.pos               = pl.reverse ? start + count - 1 : start;
    pl.frac              = 0.f;
    pl.left              = count;
}

float Voice::Position() const
{
    return sound_ == SND_SAMPLE && player_.on && player_.s.frames ? (float)player_.pos / (float)player_.s.frames : -1.f;
}

void Voice::RenderPlayer(Player& pl, float ratio, float* out, size_t size)
{
    size_t i = 0;
    if (pl.on) {
        const int32_t  last = (int32_t)pl.s.frames - 1;
        const int16_t* d    = pl.s.data;
        const int32_t  dir  = pl.reverse ? -1 : 1;
        for (; i < size; i++) {
            const int32_t p  = (int32_t)pl.pos;
            const float   x0 = d[std::clamp<int32_t>(p - dir, 0, last)], x1 = d[p];
            const float   x2 = d[std::clamp<int32_t>(p + dir, 0, last)], x3 = d[std::clamp<int32_t>(p + 2 * dir, 0, last)];
            // Hermite interpolation
            const float t = pl.frac, c = (x2 - x0) * 0.5f, v = x1 - x2, w = c + v, a = w + v + (x3 - x1) * 0.5f, b = w + a;
            float       s = ((((a * t) - b) * t + c) * t + x1) * (1.f / 32768.f);
            if (pl.left < 64) s *= (float)pl.left * (1.f / 64.f); // no click when LENGTH cuts the sample
            out[i] = s;

            pl.frac += ratio;
            const uint32_t step = (uint32_t)pl.frac;
            pl.frac -= (float)step;
            if (step >= pl.left) {
                pl.on = false;
                i++;
                break;
            }
            pl.left -= step;
            pl.pos += dir * (int32_t)step;
        }
    }
    for (; i < size; i++) out[i] = 0.f;
}

// ---------------------------------------------------------------------------
// Sounds. note = transposition in semitones
// ---------------------------------------------------------------------------
void Voice::RenderSound(const VoiceParams& p, bool trigger, float accent, float note, float* out, size_t size)
{
    const float p1 = unit(p.p[0]), p2 = unit(p.p[1]), p3 = unit(p.p[2]), decay = unit(p.decay);
    float       aux[kBlock], temp[kBlock];
    float       drive  = 0.f;
    float       limit  = 0.f;

    switch (sound_) {
        case SND_SAMPLE: {
            const float ratio = player_.s.rate * SemitonesToRatio(std::clamp(note, -96.f, 60.f));
            RenderPlayer(player_, ratio, out, size);
            break;
        }
        case SND_BD808:
            bd808_.Render(false, trigger, accent, plaits::NoteToFrequency(33.f + note), p1, decay, p2, p3, out, size);
            break;
        case SND_BD909:
            bd909_.Render(false, trigger, accent, plaits::NoteToFrequency(33.f + note), p1, decay, p2, p3, 0.3f, out, size);
            break;
        case SND_SD808:
            sd808_.Render(false, trigger, accent, plaits::NoteToFrequency(54.f + note), p1, decay, p2, out, size);
            drive = p3;
            break;
        case SND_SD909:
            sd909_.Render(false, trigger, accent, plaits::NoteToFrequency(54.f + note), p1, decay, p2, out, size);
            drive = p3;
            break;
        case SND_HH808:
            hh808_.Render(false, trigger, accent, plaits::NoteToFrequency(56.f + note), p1, decay, p2, temp, aux, out, size);
            drive = p3;
            break;
        case SND_HHRING:
            hhring_.Render(false, trigger, accent, plaits::NoteToFrequency(56.f + note), p1, decay, p2, temp, aux, out, size);
            drive = p3;
            break;
        case SND_PK_BD:
        case SND_PK_SD:
        case SND_PK_HH:
        case SND_PK_FM: {
            peaks::GateFlags flags[kBlock];
            int16_t          buf[kBlock];
            for (size_t i = 0; i < size; i++) flags[i] = peaks::GATE_FLAG_LOW;
            if (trigger) flags[0] = peaks::GATE_FLAG_RISING;
            const int32_t  pitch = (int32_t)(std::clamp(note, -96.f, 96.f) * 128.f);
            const uint16_t u1 = (uint16_t)(p1 * 65535.f), u2 = (uint16_t)(p2 * 65535.f), ud = (uint16_t)(decay * 65535.f);
            if (sound_ == SND_PK_BD) {
                pk_bd_.set_pitch(pitch);
                pk_bd_.set_punch(u1);
                pk_bd_.set_tone(u2);
                pk_bd_.set_decay(ud);
                pk_bd_.Process(flags, buf, size);
            }
            else if (sound_ == SND_PK_SD) {
                pk_sd_.set_pitch(pitch);
                pk_sd_.set_tone(u1);
                pk_sd_.set_snappy(u2);
                pk_sd_.set_decay(ud);
                pk_sd_.Process(flags, buf, size);
            }
            else if (sound_ == SND_PK_HH) {
                pk_hh_.set_pitch(SemitonesToRatio(std::clamp(note, -60.f, 48.f)));
                pk_hh_.set_tone((int16_t)((70.f + p1 * 48.f) * 128.f)); // 70 % = close to the original
                pk_hh_.set_resonance((int16_t)(p2 * 30000.f));
                pk_hh_.set_decay((uint16_t)(4096.f - 60.f * SemitonesToRatio(-decay * 72.f)));
                pk_hh_.Process(flags, buf, size);
            }
            else {
                pk_fm_.set_frequency(12288); // selects the character of a bass drum or tom
                pk_fm_.set_pitch((38 << 7) + pitch);
                pk_fm_.set_fm_amount((uint16_t)((u1 >> 2) * 3));
                pk_fm_.set_decay(ud);
                pk_fm_.set_noise(u2);
                pk_fm_.Process(flags, buf, size);
            }
            for (size_t i = 0; i < size; i++) out[i] = buf[i] * (1.f / 32768.f);
            drive = p3;
            break;
        }
        default: {
            plaits::Engine* e = EngineOf(sound_);
            if (!e) {
                std::fill(out, out + size, 0.f);
                return;
            }
            plaits::EngineParameters ep;
            ep.trigger   = trigger ? plaits::TRIGGER_RISING_EDGE | plaits::TRIGGER_HIGH : plaits::TRIGGER_LOW;
            ep.harmonics = p1;
            ep.timbre    = p2;
            ep.morph     = p3;
            ep.accent    = accent;
            // base pitch
            ep.note      = std::clamp(note + (sound_ == SND_NOISE ? 84.f : sound_ == SND_PARTICLE ? 72.f : 48.f), -20.f, 127.f);
            bool enveloped = false;
            e->Render(ep, out, aux, size, &enveloped);
            // output stage of Plaits: gain or limiter (see voice.cc)
            if (sound_ == SND_PARTICLE) limit = 2.f;
            else if (sound_ != SND_FM) limit = 1.f;
            else for (size_t i = 0; i < size; i++) out[i] *= 0.6f;
            break;
        }
    }
    if (limit > 0.f) limiter_.Process(limit, out, size);
    if (drive > 0.f) drive_.Process(0.3f + 0.7f * drive, out, size);
}

void Voice::Render(const VoiceParams& p, bool trigger, float velocity, float tune, float* out, size_t size)
{
    // a new sound starts with the next hit, the old one may fade out
    if (p.sound != sound_ && (trigger || stage_ == IDLE)) SwitchEngine(p.sound);

    if (trigger) {
        velocity_   = std::clamp(velocity, 0.f, 1.f);
        note_tune_  = tune;
        pitch_env_  = 1.f;
        stage_      = ATTACK;
        hold_left_  = HoldTime(unit(p.hold));
        choking_    = false;
        choke_gain_ = 1.f;
        if (sound_ == SND_SAMPLE) StartPlayer(p);
    }
    const float dt = (float)size / kRate;

    // DSP sounds have their own decay. The VCA follows it more slowly, so that DECAY shapes both
    const bool  enveloped = sound_ >= SND_BD808 && sound_ <= SND_PK_FM;
    const bool  resonator = sound_ == SND_MODAL || sound_ == SND_STRING;

    // --- VCA envelope: attack, hold, decay ---
    const float before = gain_;
    const float attack = AttackTime(unit(p.attack));
    switch (stage_) {
        case ATTACK:
            if (attack <= dt) env_ = 1.f;
            else env_ += dt / attack;
            if (env_ >= 1.f) {
                env_   = 1.f;
                stage_ = hold_left_ > 0.f ? HOLD : DECAY;
            }
            break;
        case HOLD:
            hold_left_ -= dt;
            if (hold_left_ <= 0.f) stage_ = DECAY;
            break;
        case DECAY: {
            const float t = DecayTime(unit(p.decay)) * (enveloped ? 6.f : resonator ? 2.f : 1.f);
            env_ *= std::exp(-6.9078f * dt / t);
            if (env_ < 0.0001f) {
                env_   = 0.f;
                stage_ = IDLE;
            }
            break;
        }
        default: break;
    }
    if (choking_) {
        choke_gain_ -= dt / 0.005f;
        if (choke_gain_ <= 0.f) {
            choke_gain_ = 0.f;
            choking_    = false;
            env_        = 0.f;
            stage_      = IDLE;
        }
    }

    // Idle: nothing to compute. The resonators of Plaits stay as they are until the next hit
    if (stage_ == IDLE && !trigger && before <= 0.f && ghost_gain_ <= 0.f) {
        std::fill(out, out + size, 0.f);
        player_.on = false;
        return;
    }

    // --- Pitch envelope (decay envelope of Plaits: 1 -> 0) ---
    const float note = p.tune + note_tune_ + PitchEnvSemitones(p.pitch_env) * pitch_env_;
    const float pt   = 0.005f * SemitonesToRatio(unit(p.pitch_decay) * 96.f); // 5 ms .. 1.3 s
    pitch_env_ *= std::exp(-3.f * dt / pt);

    RenderSound(p, trigger, velocity_, note, out, size);

    // --- Low-pass gate of Plaits: COLOR goes from VCFA (the filter closes) to VCA ---
    const float hf  = unit(p.color);
    const float g   = env_ * choke_gain_;
    const float g2  = g * g, tail = (1.f - g) * (1.f - g);
    const float frq = 0.003f + 0.3f * g2 * g2 + hf * 0.04f;
    const float bleed = (tail + (1.f - tail) * hf) * hf * hf;
    // the velocity changes the level by up to 26 dB. Sounds with an accent input already react to it
    const float vel = enveloped ? 0.35f + 0.65f * velocity_ : 0.05f + 0.95f * velocity_ * velocity_;
    const float to  = g * vel * kGain[sound_];
    // a hit starts at once, everything else is interpolated
    float       gain = trigger && attack <= dt ? to : before;
    const float inc  = (to - gain) / (float)size;
    lpg_.set_f_q<stmlib::FREQUENCY_DIRTY>(frq, 0.4f);
    for (size_t i = 0; i < size; i++) {
        gain += inc;
        const float s  = out[i] * gain;
        const float lp = lpg_.Process<stmlib::FILTER_MODE_LOW_PASS>(s);
        out[i]         = lp + (s - lp) * bleed;
    }
    gain_ = to;

    // --- Rest of the previous sample, 3 ms ---
    if (ghost_gain_ > 0.f) {
        float tmp[kBlock];
        RenderPlayer(ghost_, ghost_.s.rate, tmp, size);
        for (size_t i = 0; i < size && ghost_gain_ > 0.f; i++) {
            out[i] += tmp[i] * ghost_gain_;
            ghost_gain_ -= 1.f / 144.f;
        }
        if (ghost_gain_ <= 0.f || !ghost_.on) ghost_gain_ = 0.f;
    }
}

} // namespace dada
