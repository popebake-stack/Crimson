#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
using namespace juce;

// parameter indices: two oscillators of 8, then the rest
enum { OSC=0, SUB=16, NOISE, FTYPE, CUT, RES, FENV, ENV=22, LFO=30, DRIVE=46, CHORUS, DMIX, DTIME, DFB, VERB, GAIN, PHASER, COMP, FDRIVE, GLIDE, MACRO, AMODE=MACRO+4, ARATE, AOCT, AGATE, SYNC, LMODE=SYNC+4, ASYNC=LMODE+4, F2TYPE, F2CUT, DTYPE, FLANGE, SLVL, SSEMI, E3, OC=E3+8, F2RES=OC+8, F3TYPE, F3CUT, F3RES, F1OUT, F2OUT, RA, RB, RC, RSUB, RSMP, NUM };
static int oscBase(int o) { return o < 2 ? o * 8 : OC; }
struct Def { String id, name; float lo, hi, def, mid; StringArray choices; bool whole; };

static const std::vector<Def>& defs() {
    static const std::vector<Def> all = [] {
        std::vector<Def> d;
        auto k = [&](String id, String n, float lo, float hi, float def, float mid = 0, bool whole = false) { d.push_back({ id, n, lo, hi, def, mid, {}, whole }); };
        auto c = [&](String id, String n, StringArray items, int def) { d.push_back({ id, n, 0, float(items.size() - 1), float(def), 0, items, true }); };
        for (int o = 0; o < 2; ++o) {
            String x = o ? "b" : "a";
            c(x+"Tab", "Table", { "Basic Shapes", "Pulse Width", "Harmonics", "Saw Stack", "Square Sync", "Sine Sync", "Saw Sync", "FM Soft", "FM Bright", "FM Metal", "Phase Bend", "Wavefold", "Soft Clip", "Bit Crush", "Stair Steps", "Formant", "Vowel Sweep", "Organ", "Hollow", "Octaves", "Fifths", "Triangle Fold", "Half Sine", "Digital", "Comb", "User WAV" }, o);
            c(x+"Warp", "Warp", { "Warp Off", "Bend", "Sync", "Mirror", "PWM", "Quantize", "FM Other", "Ring Other" }, 0);
            k(x+"Pos", "Position", 0, 1, .66f); k(x+"WAmt", "Warp", 0, 1, 0); k(x+"Semi", "Semi", -24, 24, o ? -12.f : 0.f, 0, true);
            k(x+"Uni", "Unison", 1, 16, o ? 1.f : 3.f, 0, true); k(x+"Det", "Detune", 0, 1, .2f); k(x+"Lvl", "Level", 0, 1, o ? 0.f : .8f);
        }
        k("sub", "Sub", 0, 1, 0); k("noise", "Noise", 0, 1, 0);
        c("fType", "Type", { "Low 12", "Band 12", "High 12", "Low 24", "Notch", "High 24", "Band 24", "Low 48", "Peak", "All Pass", "Comb +", "Comb -", "Formant", "Draw" }, 0);
        k("cut", "Cutoff", 20, 20000, 6000, 1000); k("res", "Reso", 0, 1, .15f); k("fEnv", "Env Amt", -1, 1, .2f);
        for (String x : { "e", "m" }) {
            k(x+"A", "Attack", .001f, 8, .005f, .5f); k(x+"D", "Decay", .001f, 8, .4f, .5f);
            k(x+"S", "Sustain", 0, 1, x == "e" ? .8f : .2f); k(x+"R", "Release", .001f, 8, .25f, .5f);
        }
        for (int i = 1; i <= 4; ++i) {
            String x = "l" + String(i);
            c(x+"Shape", "Shape", { "Sine", "Triangle", "Saw", "Square", "Sample & Hold", "Custom" }, 0);
            c(x+"Dest", "Target", { "Off", "A Position", "B Position", "Cutoff", "Pitch", "A Warp", "B Warp", "Volume" }, 0);
            k(x+"Rate", "Rate", .02f, 30, 2, 2); k(x+"Amt", "Amount", 0, 1, .5f);
        }
        k("drive", "Drive", 0, 1, 0); k("chorus", "Chorus", 0, 1, 0); k("dMix", "Delay", 0, 1, 0);
        k("dTime", "Time", .02f, 1.5f, .35f, .3f); k("dFb", "Feedback", 0, .9f, .35f); k("verb", "Reverb", 0, 1, .1f); k("gain", "Gain", 0, 1, .5f);
        k("phaser", "Phaser", 0, 1, 0); k("comp", "Compress", 0, 1, 0); k("fDrive", "Drive", 0, 1, 0); k("glide", "Glide", 0, 1, 0);
        for (int i = 1; i <= 4; ++i) k("m" + String(i), "Macro " + String(i), 0, 1, 0);
        c("aMode", "Arp", { "Arp Off", "Up", "Down", "Up Down", "Random" }, 0);
        k("aRate", "Notes/sec", 1, 24, 8, 8); k("aOct", "Octaves", 1, 4, 1, 0, true); k("aGate", "Gate", .05f, .95f, .5f);
        const StringArray div { "Free", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/8T" };
        for (int i = 1; i <= 4; ++i) c("l" + String(i) + "Sync", "Sync", div, 0);
        for (int i = 1; i <= 4; ++i) c("l" + String(i) + "Mode", "Mode", { "Retrig", "One Shot" }, 0);
        c("aSync", "Arp Sync", div, 0); c("f2Type", "Filter 2", { "Low 12", "Band 12", "High 12", "Low 24", "Notch", "High 24", "Band 24", "Low 48", "Peak", "All Pass", "Comb +", "Comb -", "Formant", "Draw" }, 0);
        k("f2Cut", "Cutoff 2", 20, 20000, 2000, 1000); c("dType", "Drive Type", { "Soft", "Hard", "Fold", "Crush" }, 0);
        k("flange", "Flanger", 0, 1, 0); k("sLvl", "Level", 0, 1, 0); k("sSemi", "Tune", -24, 24, 0, 0, true);
        for (String x : { "g", "h" }) { k(x+"A", "Attack", .001f, 8, .2f, .5f); k(x+"D", "Decay", .001f, 8, .5f, .5f);
            k(x+"S", "Sustain", 0, 1, .5f); k(x+"R", "Release", .001f, 8, .4f, .5f); }
        c("cTab", "Table", { "Basic Shapes", "Pulse Width", "Harmonics", "Saw Stack", "Square Sync", "Sine Sync", "Saw Sync", "FM Soft", "FM Bright", "FM Metal", "Phase Bend", "Wavefold", "Soft Clip", "Bit Crush", "Stair Steps", "Formant", "Vowel Sweep", "Organ", "Hollow", "Octaves", "Fifths", "Triangle Fold", "Half Sine", "Digital", "Comb", "User WAV" }, 2); c("cWarp", "Warp", { "Warp Off", "Bend", "Sync", "Mirror", "PWM", "Quantize", "FM Other", "Ring Other" }, 0);
        k("cPos", "Position", 0, 1, .3f); k("cWAmt", "Warp", 0, 1, 0); k("cSemi", "Semi", -24, 24, 0, 0, true);
        k("cUni", "Unison", 1, 16, 1, 0, true); k("cDet", "Detune", 0, 1, .2f); k("cLvl", "Level", 0, 1, 0);
        k("f2Res", "Reso", 0, 1, .15f); c("f3Type", "Filter 3", { "Low 12", "Band 12", "High 12", "Low 24", "Notch", "High 24", "Band 24", "Low 48", "Peak", "All Pass", "Comb +", "Comb -", "Formant", "Draw" }, 2); k("f3Cut", "Cutoff 3", 20, 20000, 500, 1000); k("f3Res", "Reso", 0, 1, .15f);
        c("f1Out", "Out 1", { "To Output", "To F2", "To F3" }, 0); c("f2Out", "Out 2", { "To Output", "To F3" }, 0);
        for (String x : { "rA", "rB", "rC", "rSub", "rSmp" }) c(x, "Route", { "To F1", "To F2", "To F3", "No Filter" }, 0);
        jassert((int) d.size() == NUM);
        return d;
    }();
    return all;
}

// every table is a set of 2048-sample frames, band-limited per octave with an FFT
struct Table {
    static constexpr int N = 2048, L = 11;
    int frames; std::vector<float> d;
    float* at(int f, int l) { return d.data() + (size_t) (f * L + l) * (N + 1); }
    const float* at(int f, int l) const { return d.data() + (size_t) (f * L + l) * (N + 1); }
    Table(const std::vector<float>& raw) : frames((int) raw.size() / N), d((size_t) frames * L * (N + 1)) {
        dsp::FFT fft(11); std::vector<float> spec(2 * N), work(2 * N); float peak = 1.0e-6f;
        for (int f = 0; f < frames; ++f) {
            std::fill(spec.begin(), spec.end(), 0.f);
            std::copy_n(raw.begin() + f * N, N, spec.begin());
            fft.performRealOnlyForwardTransform(spec.data());
            spec[0] = spec[1] = 0;
            for (int l = 0; l < L; ++l) {
                work = spec;
                for (int h = (1024 >> l) + 1; h <= N / 2; ++h) work[2 * h] = work[2 * h + 1] = 0;
                fft.performRealOnlyInverseTransform(work.data());
                std::copy_n(work.begin(), N, at(f, l)); at(f, l)[N] = work[0];
                if (l == 0) for (int i = 0; i < N; ++i) peak = jmax(peak, std::abs(work[i]));
            }
        }
        for (auto& x : d) x /= peak;
    }
    float get(float pos, int l, float ph) const {
        const float x = ph * N, fp = pos * (frames - 1);
        const int i = jlimit(0, N - 1, (int) x), f = jlimit(0, jmax(0, frames - 2), (int) fp), g = jmin(f + 1, frames - 1);
        const float fr = x - i, m = fp - f;
        const float a = at(f, l)[i] + fr * (at(f, l)[i + 1] - at(f, l)[i]);
        const float b = at(g, l)[i] + fr * (at(g, l)[i + 1] - at(g, l)[i]);
        return a + m * (b - a);
    }
    static int level(float hz, double sr) { int l = 0; while (l < L - 1 && (1024 >> l) * hz > sr * .5) ++l; return l; }
};

static float shape(int type, float p) {
    if (type == 0) return std::sin(MathConstants<float>::twoPi * p);
    if (type == 1) return 1 - 4 * std::abs(p - .5f);
    if (type == 2) return 2 * p - 1;
    return p < .5f ? 1.f : -1.f;
}
static float wave(int w, int f, float p) {
    const float a = f / 7.f, tau = MathConstants<float>::twoPi;
    auto S = [tau](float x) { return std::sin(tau * x); };
    auto fr = [](float x) { return x - std::floor(x); };
    float y = 0;
    switch (w) {
        case 0: return shape(f, p);
        case 1: return p < .5f - f * .064f ? 1.f : -1.f;
        case 2: return S(p) + .7f * S(p * (f + 1));
        case 3: for (int k = 0; k < 3; ++k) y += 2 * fr(p * (k + 1) + a * k * .33f) - 1; return y;
        case 4: return shape(3, fr(p * (1 + a * 5)));
        case 5: return S(fr(p * (1 + a * 5)));
        case 6: return shape(2, fr(p * (1 + a * 5)));
        case 7: return S(p + a * .4f * S(p));
        case 8: return S(p + a * .5f * S(p * 3));
        case 9: return S(p + a * .6f * S(p * 7));
        case 10: return S(std::pow(p, 1 + a * 3));
        case 11: return std::sin(S(p) * (1.5f + a * 8));
        case 12: return std::tanh(S(p) * (1 + a * 12));
        case 13: { const float q = 16 - f * 2.f; return std::round(S(p) * q) / q; }
        case 14: { const float q = 3.f + f * 2; return std::floor(p * q) / q * 2 - 1; }
        case 15: return (1 - p) * S(p * (2 + f * 2));
        case 16: return (1 - p) * (S(p * (3 + f)) + .6f * S(p * (14 - f)));
        case 17: return S(p) + S(p * 2) * (1 - a) + S(p * 3) * .6f + S(p * 4) * a + S(p * 8) * a;
        case 18: for (int k = 1; k <= 3 + f * 2; k += 2) y += S(p * k) / std::sqrt((float) k); return y;
        case 19: for (int k = 0; k <= f / 2 + 1; ++k) y += S(p * (1 << k)) / (1 + k * .5f); return y;
        case 20: return shape(2, fr(p * 2)) + a * shape(2, fr(p * 3));
        case 21: return std::sin(shape(1, p) * (1.6f + a * 7));
        case 22: return std::abs(std::sin(tau * p * .5f)) * (1 - a) + jmax(0.f, S(p * (f + 1))) * a;
        case 23: return shape(3, fr(p * (f + 2))) * (p < .5f ? 1.f : .4f) + shape(3, p);
        default: for (int k = 1; k <= 24; ++k) y += std::cos(tau * k * (.05f + a * .2f)) * S(p * k) / k; return y;
    }
}
static std::shared_ptr<const Table> builtIn(int which) {
    static const auto all = [] {
        std::array<std::shared_ptr<const Table>, 25> t;
        for (int w = 0; w < 25; ++w) {
            const int frames = w == 0 ? 4 : 8;
            std::vector<float> r((size_t) frames * Table::N);
            for (int f = 0; f < frames; ++f) for (int i = 0; i < Table::N; ++i)
                r[(size_t) (f * Table::N + i)] = wave(w, f, float(i) / Table::N);
            t[(size_t) w] = std::make_shared<const Table>(r);
        }
        return t;
    }();
    return all[(size_t) jlimit(0, 24, which)];
}

struct Shared { std::vector<std::atomic<float>*> p; std::shared_ptr<const Table> user[3];
    std::atomic<float> curve[4][256];
    std::vector<RangedAudioParameter*> param; float lastNote = 60, bpm = 120;
    mutable std::atomic<float> visPos[3] {}, visWarp[3] {}, visCut[3] {}, visRes[3] {}, visPh[4] {}, visEnv[4] {};
    std::atomic<float> drawn[12] {};
    std::shared_ptr<const AudioBuffer<float>> sample; double sampleSr = 44100;
    float rateHz(int div, float freeHz) const {
        static const float beats[8] = { 1, 4, 2, 1, .5f, .25f, .125f, 1.f / 3 };
        return div <= 0 ? freeHz : bpm / 60.f / beats[jmin(div, 7)];
    }
    std::atomic<int> src[NUM] {}; std::atomic<float> depth[NUM] {};
    float mv(int i, const float* lv) const {
        const int r = src[i].load(); if (r < 1 || r > 14) return v(i);
        auto* q = param[(size_t) i];
        return q->convertFrom0to1(jlimit(0.f, 1.f, q->convertTo0to1(v(i)) + lv[r - 1] * depth[i].load()));
    }
    float v(int i) const { return p[(size_t) i]->load(); }
    const Table& table(int o, int t = -1) const { if (t < 0) t = (int) v(oscBase(o)); if (t == 25) return user[o] ? *user[o] : *builtIn(0); return *builtIn(t); }
};

struct Sound : SynthesiserSound { bool appliesToNote(int) override { return true; } bool appliesToChannel(int) override { return true; } };

struct Multi {
    dsp::StateVariableTPTFilter<float> f[4], band[12]; std::vector<float> comb[2]; int type = 0, w = 0, len = 100; float res = 0, fb = 0;
    void prepare(double sr) { for (auto& x : f) x.prepare({ sr, 512, 2 }); for (auto& x : band) { x.prepare({ sr, 512, 2 }); x.setType(dsp::StateVariableTPTFilterType::bandpass); x.setResonance(2); }
        for (auto& c : comb) c.assign(8192, 0.f); }
    void reset() { for (auto& x : f) x.reset(); for (auto& x : band) x.reset(); for (auto& c : comb) std::fill(c.begin(), c.end(), 0.f); }
    float q() const { return .707f + res * 8; }
    void set(int t, float cut, float r, double sr) {
        type = t; res = r; const float top = float(sr * .45);
        const int kind = (t == 1 || t == 6 || t == 8 || t == 9 || t == 4 || t == 12) ? 1 : (t == 2 || t == 5) ? 2 : 0;
        static const float vowel[3] = { .7f, 1.2f, 2.6f };
        for (int i = 0; i < 4; ++i) {
            f[i].setType((dsp::StateVariableTPTFilterType) kind);
            f[i].setCutoffFrequency(jlimit(20.f, top, t == 12 ? cut * vowel[i % 3] : cut));
            f[i].setResonance(t == 12 ? 4 + r * 8 : i == 0 ? q() : .707f);
        }
        if (t == 13) for (int i = 0; i < 12; ++i) band[i].setCutoffFrequency(jlimit(20.f, top, 40 * std::pow(2.f, i * .75f) * cut / 6000));
        len = jlimit(1, 8191, int(sr / cut)); fb = (t == 11 ? -1.f : 1.f) * (.3f + .65f * r);
    }
    float run(int ch, float x, const std::atomic<float>* gains) {
        if (type == 10 || type == 11) {
            const float y = x + fb * comb[ch][(size_t) ((w - len + 8192) % 8192)]; comb[ch][(size_t) w] = y;
            return y * (1 - std::abs(fb) * .5f);
        }
        if (type == 12) { float y = 0; for (int i = 0; i < 3; ++i) y += f[i].processSample(ch, x) / (4 + res * 8); return y * 1.5f; }
        if (type == 13) { float y = 0; for (int i = 0; i < 12; ++i) y += band[i].processSample(ch, x) * .5f * gains[i].load(); return y; }
        float y = f[0].processSample(ch, x);
        if (type == 4) return x - y / q();
        if (type == 8) return x + y / q() * (2 + res * 6);
        if (type == 9) return x - 2 * y / q();
        if (type == 3 || type == 5 || type == 6 || type == 7) y = f[1].processSample(ch, y);
        if (type == 7) y = f[3].processSample(ch, f[2].processSample(ch, y));
        return y;
    }
    void advance() { w = (w + 1) % 8192; }
    static float response(int t, float hz, float cut, float res, const std::atomic<float>* gains) {
        const float Q = .707f + res * 8;
        auto D = [](float r, float q) { return std::sqrt((1 - r * r) * (1 - r * r) + (r / q) * (r / q)); };
        const float r = hz / cut, d = D(r, Q), d2 = D(r, .707f);
        if (t == 0) return 1 / d; if (t == 1) return r / d; if (t == 2) return r * r / d;
        if (t == 3) return 1 / (d * d2); if (t == 4) return std::abs(1 - r * r) / d;
        if (t == 5) return r * r * r * r / (d * d2); if (t == 6) return r / d * r / d2; if (t == 7) return 1 / (d * d2 * d2 * d2);
        if (t == 8) return 1 + (2 + res * 6) * r / Q / d; if (t == 9) return 1;
        if (t < 12) { const float b = (t == 11 ? -1.f : 1.f) * (.3f + .65f * res); return (1 - std::abs(b) * .5f) / std::sqrt(1 + b * b - 2 * b * std::cos(MathConstants<float>::twoPi * r)); }
        float y = 0; const float q = t == 12 ? 4 + res * 8 : 2.f;
        static const float vowel[3] = { .7f, 1.2f, 2.6f };
        for (int i = 0; i < (t == 12 ? 3 : 12); ++i) {
            const float fc = t == 12 ? cut * vowel[i] : 40 * std::pow(2.f, i * .75f) * cut / 6000, x = hz / fc;
            y += x / D(x, q) / q * (t == 12 ? 1.5f : gains[i].load());
        }
        return y;
    }
};

struct Voice : SynthesiserVoice {
    const Shared& s; ADSR amp, mod; Multi multi[3]; ADSR e3, e4; double smp = 0; Random rng;
    float ph[3][16] {}, subPh = 0, lfoPh[4] {}, held[4] {}, last[14] {}, other[3] {}, cur = 60, rnd = 0, envVal = 0, vel = 0, bend = 0; int note = 60;
    Voice(const Shared& sh) : s(sh) {}
    bool canPlaySound(SynthesiserSound*) override { return true; }
    void prepare(double sr) { amp.setSampleRate(sr); mod.setSampleRate(sr); for (auto& x : multi) x.prepare(sr); e3.setSampleRate(sr); e4.setSampleRate(sr);  }
    void startNote(int n, float velocity, SynthesiserSound*, int wheel) override {
        note = n; vel = velocity; cur = s.v(GLIDE) > 0 ? s.lastNote : (float) n;
        const_cast<Shared&>(s).lastNote = (float) n; rnd = rng.nextFloat(); envVal = 0; pitchWheelMoved(wheel); subPh = 0;
        for (auto& x : lfoPh) x = 0;
        for (auto& x : held) x = rng.nextFloat() * 2 - 1;
        for (auto& o : ph) for (auto& x : o) x = rng.nextFloat();
        amp.reset(); mod.reset(); for (auto& x : multi) x.reset(); e3.reset(); e4.reset(); e3.noteOn(); e4.noteOn(); smp = 0; amp.noteOn(); mod.noteOn();
    }
    void stopNote(float, bool tail) override { if (tail) { amp.noteOff(); mod.noteOff(); e3.noteOff(); e4.noteOff(); } else { amp.reset(); clearCurrentNote(); } }
    void pitchWheelMoved(int w) override { bend = 2.f * (w - 8192) / 8192.f; }
    void controllerMoved(int, int) override {}
    static float warp(int type, float a, float p) {
        if (type == 1) return p / (p + (1 + a * 7) * (1 - p));
        if (type == 2) { const float x = p * (1 + a * 7); return x - std::floor(x); }
        if (type == 3) return p + a * ((p < .5f ? p * 2 : 2 - p * 2) * .999f - p);
        if (type == 4) { const float w = 1 - a * .9f; return p < w ? p / w : 0.f; }
        if (type == 5) { const float q = 256 - a * 252; return std::floor(p * q) / q; }
        return p;
    }
    void renderNextBlock(AudioBuffer<float>& out, int start, int num) override {
        if (!isVoiceActive()) return;
        const double sr = getSampleRate();
        auto mv = [&](int i) { return s.mv(i, last); };
        
        for (int n = 0; n < num; ) {
            const int chunk = jmin(16, num - n);
            amp.setParameters({ mv(ENV), mv(ENV+1), mv(ENV+2), mv(ENV+3) });
            mod.setParameters({ mv(ENV+4), mv(ENV+5), mv(ENV+6), mv(ENV+7) });
            float m[8] {};
            for (int k = 0; k < 4; ++k) last[4 + k] = s.v(MACRO + k);
            last[8] = envVal; last[9] = vel; last[10] = (note - 60) / 48.f; last[11] = rnd;
            e3.setParameters({ mv(E3), mv(E3+1), mv(E3+2), mv(E3+3) }); e4.setParameters({ mv(E3+4), mv(E3+5), mv(E3+6), mv(E3+7) });
            for (int k = 0; k < chunk; ++k) { last[12] = e3.getNextSample(); last[13] = e4.getNextSample(); }
            const float gl = s.v(GLIDE);
            cur += (note - cur) * (gl < .001f ? 1.f : 1 - std::exp(-chunk / float(sr * gl * .3)));
            for (int i = 0; i < 4; ++i) {
                const int b = LFO + i * 4;
                const int sh = (int) mv(b);
                const float val = sh == 4 ? held[i] : sh == 5 ? s.curve[i][jlimit(0, 255, int(lfoPh[i] * 256))].load() : shape(sh, lfoPh[i]);
                last[i] = val * mv(b+3);
                m[(int) mv(b+1)] += last[i];
                lfoPh[i] += float(s.rateHz((int) s.v(SYNC + i), mv(b+2)) * chunk / sr);
                if (s.v(LMODE + i) > .5f) lfoPh[i] = jmin(lfoPh[i], .9999f);
                s.visPh[i] = lfoPh[i];
                if (lfoPh[i] >= 1) { lfoPh[i] -= std::floor(lfoPh[i]); held[i] = rng.nextFloat() * 2 - 1; }
            }
            auto hz = [](float x) { return 440.f * std::pow(2.f, (x - 69) / 12.f); };
            const float pitch = cur + bend + m[4] * 2;
            struct Osc { const Table* t; float pos, amt, lvl, inc[16], l[16], r[16]; int count, mip, type; } os[3];
            for (int o = 0; o < 3; ++o) {
                const int b = oscBase(o); auto& q = os[o];
                q.t = &s.table(o, (int) mv(b)); q.type = (int) mv(b+1);
                q.pos = jlimit(0.f, 1.f, mv(b+2) + (o < 2 ? m[1+o] : 0.f)); q.amt = jlimit(0.f, 1.f, mv(b+3) + (o < 2 ? m[5+o] : 0.f));
                s.visPos[o] = q.pos; s.visWarp[o] = q.amt;
                q.count = (int) mv(b+5); q.lvl = mv(b+7) / std::sqrt((float) q.count);
                const float base = pitch + std::round(mv(b+4));
                q.mip = Table::level(hz(base + .5f) * (q.type == 2 ? 1 + q.amt * 7 : 1.f), sr);
                for (int u = 0; u < q.count; ++u) {
                    const float spread = q.count > 1 ? 2.f * u / (q.count - 1) - 1 : 0;
                    q.inc[u] = float(hz(base + spread * mv(b+6) * .5f) / sr);
                    q.l[u] = std::sqrt(.5f * (1 - spread * .8f)); q.r[u] = std::sqrt(.5f * (1 + spread * .8f));
                }
            }
            const double sStep = std::pow(2.0, (pitch - 60 + mv(SSEMI)) / 12.0) * s.sampleSr / sr;
            const float subInc = float(hz(pitch - 12) / sr), vol = jlimit(0.f, 2.f, 1 + m[7]);
            for (int i = 0; i < chunk; ++i, ++n) {
                float bus[4][2] {};
                for (int o = 0; o < 3; ++o) {
                    auto& q = os[o]; float* to = bus[(int) mv(RA + o)];
                    for (int u = 0; u < q.count; ++u) {
                        float wp = warp(q.type, q.amt, ph[o][u]);
                        if (q.type == 6) { wp += q.amt * other[o == 0 ? 1 : 0] * .5f; wp -= std::floor(wp); }
                        float x = q.t->get(q.pos, q.mip, wp);
                        if (u == 0) other[o] = x;
                        if (q.type == 7) x *= 1 - q.amt + q.amt * other[o == 0 ? 1 : 0];
                        x *= q.lvl;
                        to[0] += x * q.l[u]; to[1] += x * q.r[u];
                        ph[o][u] += q.inc[u]; ph[o][u] -= std::floor(ph[o][u]);
                    }
                }
                const float c = shape(0, subPh) * mv(SUB) * .7f + (rng.nextFloat() * 2 - 1) * mv(NOISE) * .4f;
                subPh += subInc; subPh -= std::floor(subPh);
                for (int ch = 0; ch < 2; ++ch) bus[(int) mv(RSUB)][ch] += c;
                if (s.sample != nullptr && mv(SLVL) > 0) {
                    const int len = s.sample->getNumSamples();
                    const float x = s.sample->getSample(0, (int) smp % len) * mv(SLVL);
                    for (int ch = 0; ch < 2; ++ch) bus[(int) mv(RSMP)][ch] += x;
                    smp = std::fmod(smp + sStep, (double) len);
                }
                const float e = mod.getNextSample(); envVal = e;
                if (i == 0) {
                    for (int k = 0; k < 3; ++k) {
                        const float base = mv(k == 0 ? CUT : k == 1 ? F2CUT : F3CUT), res = mv(k == 0 ? RES : k == 1 ? F2RES : F3RES);
                        const float cut = jlimit(20.f, float(sr * .45), k == 0 ? base * std::pow(2.f, e * mv(FENV) * 6 + m[3] * 4) : base);
                        multi[k].set((int) mv(k == 0 ? FTYPE : k == 1 ? F2TYPE : F3TYPE), cut, res, sr);
                        s.visCut[k] = cut; s.visRes[k] = res;
                    }
                }
                const float av = amp.getNextSample();
                if (i == 0) { s.visEnv[0] = av; s.visEnv[1] = e; s.visEnv[2] = last[12]; s.visEnv[3] = last[13]; }
                const float g = av * vel * vol * .35f, fd = mv(FDRIVE);
                if (fd > 0) for (int ch = 0; ch < 2; ++ch) bus[0][ch] = std::tanh(bus[0][ch] * (1 + fd * 8));
                const int o1 = (int) mv(F1OUT), o2 = (int) mv(F2OUT);
                for (int ch = 0; ch < 2; ++ch) {
                    const float a = multi[0].run(ch, bus[0][ch], s.drawn);
                    bus[o1 == 0 ? 3 : o1][ch] += a;
                    const float b = multi[1].run(ch, bus[1][ch], s.drawn);
                    bus[o2 == 0 ? 3 : 2][ch] += b;
                    bus[3][ch] += multi[2].run(ch, bus[2][ch], s.drawn);
                }
                for (auto& x : multi) x.advance();
                const float fl = bus[3][0], fr = bus[3][1];
                out.addSample(0, start + n, fl * g); out.addSample(1, start + n, fr * g);
            }
            if (!amp.isActive()) { clearCurrentNote(); break; }
        }
    }
};

static AudioProcessorValueTreeState::ParameterLayout layout() {
    AudioProcessorValueTreeState::ParameterLayout l;
    for (auto& d : defs()) {
        ParameterID id { d.id, 1 };
        if (!d.choices.isEmpty()) l.add(std::make_unique<AudioParameterChoice>(id, d.id, d.choices, (int) d.def));
        else {
            NormalisableRange<float> range(d.lo, d.hi, d.whole ? 1.f : 0.f);
            if (d.mid > 0) range.setSkewForCentre(d.mid);
            const bool whole = d.whole;
            l.add(std::make_unique<AudioParameterFloat>(id, d.id, range, d.def,
                AudioParameterFloatAttributes().withStringFromValueFunction([whole](float x, int) { return String(x, whole ? 0 : 2); })));
        }
    }
    return l;
}

struct Node { float x, y, c; };
static float curveAt(const std::vector<Node>& n, float x) {
    for (size_t i = 1; i < n.size(); ++i) if (x <= n[i].x) {
        const float t = jlimit(0.f, 1.f, (x - n[i-1].x) / jmax(1.0e-5f, n[i].x - n[i-1].x));
        return n[i-1].y + (n[i].y - n[i-1].y) * std::pow(t, std::pow(2.f, n[i-1].c * 4));
    }
    return n.back().y;
}

struct Crimson : AudioProcessor {
    AudioProcessorValueTreeState state; Shared s; Synthesiser synth; Reverb reverb; dsp::Chorus<float> chorus; dsp::Phaser<float> phaser; dsp::Compressor<float> comp; dsp::Chorus<float> flanger;
    SortedSet<int> held; int arpNote = -1, arpPos = 0, arpStep = 0, arpMode = 0;
    void arpeggiate(MidiBuffer& midi, int num) {
        const int mode = (int) s.v(AMODE);
        MidiBuffer out;
        for (const auto meta : midi) {
            const auto msg = meta.getMessage();
            if (msg.isNoteOn()) held.add(msg.getNoteNumber());
            else if (msg.isNoteOff()) held.removeValue(msg.getNoteNumber());
            else { if (msg.isAllNotesOff()) held.clear(); out.addEvent(msg, meta.samplePosition); }
        }
        if (mode != arpMode) { synth.allNotesOff(0, true); arpMode = mode; arpNote = -1; arpPos = arpStep = 0; }
        if (mode == 0) return;
        const int len = jmax(1, int(getSampleRate() / s.rateHz((int) s.v(ASYNC), s.v(ARATE))));
        for (int i = 0; i < num; ++i) {
            if (arpNote >= 0 && (held.isEmpty() || arpPos >= int(len * s.v(AGATE)))) { out.addEvent(MidiMessage::noteOff(1, arpNote), i); arpNote = -1; }
            if (held.isEmpty()) { arpPos = arpStep = 0; continue; }
            if (arpPos == 0) {
                const int size = held.size(), count = size * (int) s.v(AOCT), cycle = mode == 3 ? jmax(1, 2 * count - 2) : count;
                int k = arpStep % cycle;
                if (mode == 2) k = count - 1 - k;
                if (mode == 3 && k >= count) k = cycle - k;
                if (mode == 4) k = rng.nextInt(count);
                arpNote = jmin(127, held[k % size] + 12 * (k / size));
                out.addEvent(MidiMessage::noteOn(1, arpNote, .8f), i); ++arpStep;
            }
            if (++arpPos >= len) arpPos = 0;
        }
        midi.swapWith(out);
    }
    AudioBuffer<float> delay; int writePos = 0; float gPh[4] {}, gHeld[4] {}; Random rng; MidiKeyboardState keys;
    Crimson() : AudioProcessor(BusesProperties().withOutput("Out", AudioChannelSet::stereo(), true)),
                state(*this, nullptr, "STATE", layout()) {
        for (auto& d : defs()) { s.p.push_back(state.getRawParameterValue(d.id)); s.param.push_back(state.getParameter(d.id)); }
        for (int i = 0; i < 16; ++i) synth.addVoice(new Voice(s));
        synth.addSound(new Sound()); builtIn(0); loadDrawn();
        for (int i = 0; i < 4; ++i) bake(i, getCurve(i));
    }
    void setRoute(int i, int source, float amount) {
        s.depth[i] = amount; s.src[i] = source;
        String text;
        for (int k = 0; k < NUM; ++k) if (s.src[k] > 0) text << k << "," << s.src[k].load() << "," << s.depth[k].load() << ";";
        state.state.setProperty("routes", text, nullptr);
    }
    void loadRoutes() {
        for (auto& x : s.src) x = 0;
        for (auto& item : StringArray::fromTokens(state.state.getProperty("routes").toString(), ";", "")) {
            auto t = StringArray::fromTokens(item, ",", "");
            const int k = t[0].getIntValue();
            if (t.size() == 3 && k >= 0 && k < NUM) { s.depth[k] = t[2].getFloatValue(); s.src[k] = t[1].getIntValue(); }
        }
    }
    std::vector<Node> getCurve(int i) const {
        std::vector<Node> n;
        for (auto& item : StringArray::fromTokens(state.state.getProperty("curve" + String(i)).toString(), ";", "")) {
            auto v = StringArray::fromTokens(item, ",", "");
            if (v.size() == 3) n.push_back({ v[0].getFloatValue(), v[1].getFloatValue(), v[2].getFloatValue() });
        }
        if (n.size() < 2) n = { { 0, -1, 0 }, { .5f, 1, 0 }, { 1, -1, 0 } };
        return n;
    }
    void bake(int i, const std::vector<Node>& n) { for (int k = 0; k < 256; ++k) s.curve[i][k] = curveAt(n, k / 255.f); }
    void setCurve(int i, const std::vector<Node>& n) {
        String text;
        for (auto& p : n) text << p.x << "," << p.y << "," << p.c << ";";
        state.state.setProperty("curve" + String(i), text, nullptr);
        bake(i, n);
    }
    std::atomic<float> ring[1024] {}; std::atomic<int> ringPos { 0 };
    void loadDrawn() {
        auto v = StringArray::fromTokens(state.state.getProperty("filt").toString(), ",", "");
        for (int i = 0; i < 12; ++i) s.drawn[i] = i < v.size() ? v[i].getFloatValue() : (i < 7 ? 1.f : .2f);
    }
    void setDrawn(int i, float g) {
        s.drawn[i] = g; String t; for (auto& x : s.drawn) t << x.load() << ",";
        state.state.setProperty("filt", t, nullptr);
    }
    void initPatch() {
        for (auto* q : s.param) q->setValueNotifyingHost(q->getDefaultValue());
        auto set = [this](int i, float v) { auto* q = s.param[(size_t) i]; q->setValueNotifyingHost(q->convertTo0to1(v)); };
        set(OSC + 5, 1); set(CUT, 20000); set(RES, 0); set(FENV, 0); set(VERB, 0);
        for (auto& x : s.src) x = 0;
        for (auto id : { "routes", "filt", "userA", "userB", "userC", "sample", "curve0", "curve1", "curve2", "curve3" })
            state.state.removeProperty(id, nullptr);
        for (int i = 0; i < 4; ++i) bake(i, getCurve(i));
        loadDrawn();
        const ScopedLock lock(getCallbackLock());
        for (auto& t : s.user) t = nullptr;
        s.sample = nullptr;
    }
    void loadSample(const File& file) {
        AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> in(fm.createReaderFor(file));
        if (in == nullptr || in->lengthInSamples < 2) return;
        const int len = (int) jmin<int64>(in->lengthInSamples, 30 * (int64) in->sampleRate);
        auto b = std::make_shared<AudioBuffer<float>>(1, len); in->read(b.get(), 0, len, 0, true, false);
        { const ScopedLock lock(getCallbackLock()); s.sample = b; s.sampleSr = in->sampleRate; }
        state.state.setProperty("sample", file.getFullPathName(), nullptr);
    }
    bool loadTable(int o, const File& file) {
        AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> in(fm.createReaderFor(file));
        if (in == nullptr || in->lengthInSamples < 2) return false;
        const int len = (int) jmin<int64>(in->lengthInSamples, 256 * Table::N);
        AudioBuffer<float> b(1, len); in->read(&b, 0, len, 0, true, false);
        std::vector<float> raw((size_t) jmax(1, len / Table::N) * Table::N);
        for (size_t i = 0; i < raw.size(); ++i)
            raw[i] = b.getSample(0, len >= Table::N ? (int) i : (int) (i * (size_t) len / Table::N));
        auto t = std::make_shared<const Table>(raw);
        { const ScopedLock lock(getCallbackLock()); s.user[o] = t; }
        state.state.setProperty(o == 0 ? "userA" : o == 1 ? "userB" : "userC", file.getFullPathName(), nullptr);
        return true;
    }
    void prepareToPlay(double sr, int block) override {
        synth.setCurrentPlaybackSampleRate(sr); reverb.setSampleRate(sr);
        chorus.prepare({ sr, (uint32) block, 2 }); phaser.prepare({ sr, (uint32) block, 2 }); comp.prepare({ sr, (uint32) block, 2 }); flanger.prepare({ sr, (uint32) block, 2 });
        flanger.setCentreDelay(1.5f); flanger.setFeedback(.7f); flanger.setRate(.3f); flanger.setDepth(.5f);
        for (int i = 0; i < synth.getNumVoices(); ++i) static_cast<Voice*>(synth.getVoice(i))->prepare(sr);
        delay.setSize(2, int(sr * 2)); delay.clear(); writePos = 0;
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override { return b.getMainOutputChannelSet() == AudioChannelSet::stereo(); }
    void processBlock(AudioBuffer<float>& buf, MidiBuffer& midi) override {
        ScopedNoDenormals nd; buf.clear();
        keys.processNextMidiBuffer(midi, 0, buf.getNumSamples(), true);
        if (auto* head = getPlayHead()) if (auto info = head->getPosition()) if (auto t = info->getBpm()) s.bpm = (float) *t;
        arpeggiate(midi, buf.getNumSamples());
        synth.renderNextBlock(buf, midi, 0, buf.getNumSamples());
        float lv[14] {};
        for (int k = 0; k < 4; ++k) lv[4 + k] = s.v(MACRO + k);
        for (int i = 0; i < 4; ++i) {
            const int o = LFO + i * 4, sh = (int) s.v(o);
            const float val = sh == 4 ? gHeld[i] : sh == 5 ? s.curve[i][jlimit(0, 255, int(gPh[i] * 256))].load() : shape(sh, gPh[i]);
            lv[i] = val * s.v(o + 3);
            gPh[i] += float(s.rateHz((int) s.v(SYNC + i), s.v(o + 2)) * buf.getNumSamples() / getSampleRate());
            if (gPh[i] >= 1) { gPh[i] -= std::floor(gPh[i]); gHeld[i] = rng.nextFloat() * 2 - 1; }
        }
        auto fx = [&](int i) { return s.mv(i, lv); };
        bool playing = false;
        for (int i = 0; i < synth.getNumVoices(); ++i) playing = playing || synth.getVoice(i)->isVoiceActive();
        if (! playing) {
            float c = 0; for (int i = 0; i < 4; ++i) { if ((int) s.v(LFO + i * 4 + 1) == 3) c += lv[i]; s.visPh[i] = gPh[i]; s.visEnv[i] = 0; }
            s.visCut[0] = jlimit(20.f, 20000.f, fx(CUT) * std::pow(2.f, c * 4)); s.visRes[0] = fx(RES);
            s.visCut[1] = fx(F2CUT); s.visRes[1] = fx(F2RES); s.visCut[2] = fx(F3CUT); s.visRes[2] = fx(F3RES);
        }
        if (! playing) for (int o = 0; o < 3; ++o) {
            float p = fx(oscBase(o) + 2), w = fx(oscBase(o) + 3);
            for (int i = 0; i < 4; ++i) {
                const int dest = (int) s.v(LFO + i * 4 + 1);
                if (o < 2 && dest == 1 + o) p += lv[i];
                if (o < 2 && dest == 5 + o) w += lv[i];
            }
            s.visPos[o] = jlimit(0.f, 1.f, p); s.visWarp[o] = jlimit(0.f, 1.f, w);
        }
        const float dr = 1 + fx(DRIVE) * 12, mix = fx(DMIX), fb = fx(DFB);
        const int size = delay.getNumSamples(), time = jlimit(1, size - 1, int(fx(DTIME) * getSampleRate()));
        for (int i = 0; i < buf.getNumSamples(); ++i) {
            for (int c = 0; c < 2; ++c) {
                float x = buf.getSample(c, i);
                if (dr > 1.001f) {
                    const int dt = (int) s.v(DTYPE);
                    if (dt == 0) x = std::tanh(x * dr) / std::tanh(dr);
                    else if (dt == 1) x = jlimit(-1.f, 1.f, x * dr);
                    else if (dt == 2) x = std::sin(x * dr * 1.5f);
                    else { const float q = std::pow(2.f, 12 - fx(DRIVE) * 9); x = std::round(x * q) / q; }
                }
                const float d = delay.getSample(c, (writePos - time + size) % size);
                delay.setSample(c, writePos, x + d * fb);
                buf.setSample(c, i, x + d * mix);
            }
            writePos = (writePos + 1) % size;
        }
        chorus.setMix(fx(CHORUS) * .5f);
        dsp::AudioBlock<float> block(buf); dsp::ProcessContextReplacing<float> ctx(block);
        chorus.process(ctx);
        flanger.setMix(fx(FLANGE) * .5f); flanger.process(ctx);
        phaser.setMix(fx(PHASER) * .5f); phaser.process(ctx);
        const float cm = fx(COMP);
        comp.setThreshold(-30 * cm); comp.setRatio(1 + 7 * cm); comp.process(ctx);
        buf.applyGain(1 + cm);
        Reverb::Parameters rp; rp.wetLevel = fx(VERB) * .5f; rp.dryLevel = .8f; rp.roomSize = .7f;
        reverb.setParameters(rp);
        reverb.processStereo(buf.getWritePointer(0), buf.getWritePointer(1), buf.getNumSamples());
        buf.applyGain(fx(GAIN) * 1.5f);
        for (int i = 0; i < buf.getNumSamples(); ++i) { const int at = ringPos.load(); ring[at] = buf.getSample(0, i); ringPos = (at + 1) % 1024; }
    }
    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const String getName() const override { return "Crimson"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int, const String&) override {}
    void getStateInformation(MemoryBlock& m) override { if (auto x = state.copyState().createXml()) copyXmlToBinary(*x, m); }
    void setStateInformation(const void* data, int n) override { if (auto x = getXmlFromBinary(data, n)) apply(*x); }
    void apply(const XmlElement& x) {
        if (! x.hasTagName(state.state.getType().toString())) return;
        state.replaceState(ValueTree::fromXml(x));
        for (int i = 0; i < 4; ++i) bake(i, getCurve(i));
        loadRoutes(); loadDrawn();
        const String smpPath = state.state.getProperty("sample").toString();
        if (smpPath.isNotEmpty()) loadSample(File(smpPath));
        for (int o = 0; o < 3; ++o) {
            const String path = state.state.getProperty(o == 0 ? "userA" : o == 1 ? "userB" : "userC").toString();
            if (path.isNotEmpty()) loadTable(o, File(path));
        }
    }
};

static const Colour red(0xff2f8cff), white(0xffffffff), paper(0xff080a0f), pale(0xff2a3342), ink(0xffeef4ff), grey(0xff8a97ab), card(0xff151a23);

struct Flat : LookAndFeel_V4 {
    Flat() {
        setColour(Label::textColourId, grey); setColour(TextEditor::textColourId, ink);
        setColour(Slider::textBoxTextColourId, ink); setColour(Slider::textBoxBackgroundColourId, Colours::transparentWhite);
        setColour(Slider::textBoxOutlineColourId, Colours::transparentWhite);
        setColour(ComboBox::backgroundColourId, paper); setColour(ComboBox::textColourId, ink);
        setColour(ComboBox::outlineColourId, pale); setColour(ComboBox::arrowColourId, red);
        setColour(PopupMenu::backgroundColourId, card); setColour(PopupMenu::textColourId, ink);
        setColour(PopupMenu::highlightedBackgroundColourId, red); setColour(PopupMenu::highlightedTextColourId, white);
        setColour(TextButton::buttonColourId, paper); setColour(TextButton::textColourOffId, red);
    }
    void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&) override {
        const float r = jmin(w, h) * .5f - 4, cx = x + w * .5f, cy = y + h * .5f, a = a0 + pos * (a1 - a0);
        const PathStrokeType stroke(3, PathStrokeType::curved, PathStrokeType::rounded);
        Path back, value;
        back.addCentredArc(cx, cy, r, r, 0, a0, a1, true); value.addCentredArc(cx, cy, r, r, 0, a0, a, true);
        g.setColour(pale); g.strokePath(back, stroke);
        g.setColour(red); g.strokePath(value, stroke);
        g.setColour(ink);
        g.drawLine(cx + std::sin(a) * r * .35f, cy - std::cos(a) * r * .35f, cx + std::sin(a) * (r - 4), cy - std::cos(a) * (r - 4), 2);
    }
    void drawComboBox(Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box) override {
        const auto r = Rectangle<float>((float) w, (float) h).reduced(.5f);
        g.setColour(paper); g.fillRoundedRectangle(r, 6);
        g.setColour(box.findColour(ComboBox::outlineColourId)); g.drawRoundedRectangle(r, 6, 1.2f);
        Path p; const float x = w - 14.f, y = h * .5f;
        p.startNewSubPath(x - 4, y - 2); p.lineTo(x, y + 2); p.lineTo(x + 4, y - 2);
        g.setColour(red); g.strokePath(p, PathStrokeType(1.6f));
    }
    void drawButtonBackground(Graphics& g, Button& b, const Colour& c, bool over, bool) override {
        g.setColour(over ? c.darker(.04f) : c);
        g.fillRoundedRectangle(b.getLocalBounds().toFloat(), 5);
    }
};

struct CurveEditor : Component {
    Crimson& proc; int lfo = 0, point = -1, segment = -1; float startC = 0;
    std::vector<Node> n; TextButton close { "Close" }, reset { "Reset" };
    CurveEditor(Crimson& c) : proc(c) {
        addAndMakeVisible(close); addAndMakeVisible(reset);
        close.onClick = [this] { setVisible(false); };
        reset.onClick = [this] { n = { { 0, -1, 0 }, { .5f, 1, 0 }, { 1, -1, 0 } }; changed(); };
    }
    void open(int i) { lfo = i; n = proc.getCurve(i); setVisible(true); toFront(false); repaint(); }
    void changed() { proc.setCurve(lfo, n); repaint(); }
    Rectangle<float> graph() const { return getLocalBounds().toFloat().reduced(20).withTrimmedTop(30); }
    juce::Point<float> screen(float x, float y) const { auto g = graph(); return { g.getX() + x * g.getWidth(), g.getCentreY() - y * g.getHeight() * .5f }; }
    juce::Point<float> value(juce::Point<float> p) const {
        auto g = graph();
        return { jlimit(0.f, 1.f, (p.x - g.getX()) / g.getWidth()), jlimit(-1.f, 1.f, (g.getCentreY() - p.y) / (g.getHeight() * .5f)) };
    }
    int hit(juce::Point<float> p) const {
        for (int i = 0; i < (int) n.size(); ++i) if (screen(n[(size_t) i].x, n[(size_t) i].y).getDistanceFrom(p) < 10) return i;
        return -1;
    }
    void resized() override { reset.setBounds(getWidth() - 164, 12, 68, 24); close.setBounds(getWidth() - 88, 12, 68, 24); }
    void mouseDown(const MouseEvent& e) override {
        point = hit(e.position); segment = -1;
        if (point >= 0) return;
        const float x = value(e.position).x;
        for (int i = 0; i + 1 < (int) n.size(); ++i)
            if (x >= n[(size_t) i].x && x <= n[(size_t) i + 1].x) { segment = i; startC = n[(size_t) i].c; break; }
    }
    void mouseDrag(const MouseEvent& e) override {
        const int last = (int) n.size() - 1;
        if (point >= 0 && point <= last) {
            auto v = value(e.position); auto& p = n[(size_t) point];
            p.y = v.y;
            if (point > 0 && point < last) p.x = jlimit(n[(size_t) point - 1].x, n[(size_t) point + 1].x, v.x);
            changed();
        } else if (segment >= 0 && segment < last) {
            auto& a = n[(size_t) segment];
            const float dir = n[(size_t) segment + 1].y >= a.y ? 1.f : -1.f;
            a.c = jlimit(-1.f, 1.f, startC + dir * e.getDistanceFromDragStartY() / 120.f);
            changed();
        }
    }
    void mouseDoubleClick(const MouseEvent& e) override {
        const int h = hit(e.position);
        if (h > 0 && h + 1 < (int) n.size()) n.erase(n.begin() + h);
        else if (h < 0 && graph().contains(e.position)) {
            auto v = value(e.position);
            for (size_t i = 1; i < n.size(); ++i) if (v.x <= n[i].x) { n.insert(n.begin() + (long) i, { v.x, v.y, 0 }); break; }
        }
        point = segment = -1; changed();
    }
    void paint(Graphics& g) override {
        g.fillAll(card); g.setColour(red); g.drawRect(getLocalBounds(), 2);
        g.setFont(15.f);
        g.drawText("LFO " + String(lfo + 1) + ": double-click adds or removes a point, drag a line to bend it", 20, 12, 560, 24, Justification::centredLeft);
        g.setColour(pale);
        for (int i = 0; i <= 8; ++i) g.drawLine({ screen(i / 8.f, 1), screen(i / 8.f, -1) });
        for (int i = -2; i <= 2; ++i) g.drawLine({ screen(0, i / 2.f), screen(1, i / 2.f) });
        Path path; path.startNewSubPath(screen(n.front().x, n.front().y));
        for (int i = 1; i <= 400; ++i) path.lineTo(screen(i / 400.f, curveAt(n, i / 400.f)));
        g.setColour(red); g.strokePath(path, PathStrokeType(2.5f));
        for (auto& p : n) g.fillEllipse(Rectangle<float>(11, 11).withCentre(screen(p.x, p.y)));
    }
};

template <class Base> struct Mod : Base, DragAndDropTarget {
    std::function<void()> menu; std::function<void(int)> drop; std::function<void(float)> changeDepth;
    float depth = 0, startDepth = 0; bool hover = false, editing = false;
    void mouseDown(const MouseEvent& e) override {
        editing = e.mods.isAltDown() && depth != 0;
        if (e.mods.isPopupMenu()) menu(); else if (editing) startDepth = depth; else Base::mouseDown(e);
    }
    void mouseDrag(const MouseEvent& e) override {
        if (! editing) { Base::mouseDrag(e); return; }
        float d = jlimit(-1.f, 1.f, startDepth - e.getDistanceFromDragStartY() / 120.f);
        if (std::abs(d) < .01f) d = .01f;
        changeDepth(d);
    }
    void mouseUp(const MouseEvent& e) override { if (! editing) Base::mouseUp(e); editing = false; }
    bool isInterestedInDragSource(const SourceDetails& d) override { return d.description.toString().startsWith("lfo"); }
    void itemDragEnter(const SourceDetails&) override { hover = true; this->repaint(); }
    void itemDragExit(const SourceDetails&) override { hover = false; this->repaint(); }
    void itemDropped(const SourceDetails& d) override { hover = false; drop(d.description.toString().getTrailingIntValue()); this->repaint(); }
    void paintOverChildren(Graphics& g) override {
        Base::paintOverChildren(g);
        if (hover || (bool) this->getProperties()["armed"]) {
            const auto r = this->getLocalBounds().toFloat().reduced(1);
            g.setColour(red.withAlpha(hover ? .22f : .05f)); g.fillRoundedRectangle(r, 6);
            g.setColour(red.withAlpha(hover ? 1.f : .45f)); g.drawRoundedRectangle(r, 6, hover ? 2.f : 1.f);
        }
        if constexpr (std::is_same_v<Base, Slider>) {
            if (depth == 0) return;
            const float w = (float) this->getWidth(), h = (float) this->getHeight() - 15;
            const float radius = jmin(w, h) * .5f - 1, pos = (float) this->valueToProportionOfLength(this->getValue());
            const auto rp = this->getRotaryParameters();
            auto angle = [&](float p) { return rp.startAngleRadians + jlimit(0.f, 1.f, p) * (rp.endAngleRadians - rp.startAngleRadians); };
            Path arc; arc.addCentredArc(w * .5f, h * .5f, radius, radius, 0, angle(pos - std::abs(depth)), angle(pos + std::abs(depth)), true);
            g.setColour(depth > 0 ? ink.withAlpha(.8f) : grey); g.strokePath(arc, PathStrokeType(1.5f));
        }
    }
};
struct DragHandle : TextButton {
    int lfo = 1;
    DragHandle() { setMouseCursor(MouseCursor::DraggingHandCursor); }
    void mouseDrag(const MouseEvent&) override {
        auto* c = DragAndDropContainer::findParentDragContainerFor(this);
        if (c == nullptr || c->isDragAndDropActive()) return;
        Image tag(Image::ARGB, 68, 26, true);
        {
            Graphics g(tag);
            g.setColour(red); g.fillRoundedRectangle(0, 0, 68, 26, 13);
            g.setColour(white); g.setFont(13.f);
            const String name = lfo <= 4 ? "LFO " + String(lfo) : lfo <= 8 ? "Macro " + String(lfo - 4) : "Env " + String(lfo == 9 ? 2 : lfo - 10);
            g.drawText(name, 0, 0, 68, 26, Justification::centred);
        }
        c->startDragging("lfo" + String(lfo), this, ScaledImage(tag), false);
    }
};

struct Editor : Component, Timer, DragAndDropContainer {
    struct Panel { String title; Rectangle<int> area; int first, count, page; int extra = -1, extra2 = -1; };
    Crimson& proc; Flat look; std::vector<Panel> panels; int page = 0; Array<Component*> onPage[4]; TextButton loadSmp; std::vector<std::function<void()>> refreshers;
    OwnedArray<Slider> knobs; OwnedArray<ComboBox> boxes; OwnedArray<Label> labels;
    OwnedArray<AudioProcessorValueTreeState::SliderAttachment> sa;
    OwnedArray<AudioProcessorValueTreeState::ComboBoxAttachment> ca;
    TextButton tab[4], load[3], fTab[3], draw[4], savePreset, openPreset, initButton; DragHandle handle[9]; CurveEditor curve;
    std::unique_ptr<FileChooser> chooser; MidiKeyboardComponent kb;

    Editor(Crimson& c) : proc(c), curve(c), kb(c.keys, MidiKeyboardComponent::horizontalKeyboard) {
        setLookAndFeel(&look);
        panels = { {"OSCILLATOR A",{12,64,308,232},0,8,0,RA}, {"OSCILLATOR B",{326,64,308,232},8,8,0,RB}, {"OSCILLATOR C",{640,64,308,232},OC,8,0,RC},
            {"FILTERS",{12,304,376,200},FTYPE,4,0,FDRIVE,F1OUT}, {"FILTERS",{12,304,376,200},F2TYPE,2,0,F2RES,F2OUT}, {"FILTERS",{12,304,376,200},F3TYPE,2,0,F3RES},
            {"ENVELOPES",{396,304,552,200},ENV,4,0},
            {"ENVELOPES",{396,304,552,200},ENV+4,4,0}, {"ENVELOPES",{396,304,552,200},E3,4,0}, {"ENVELOPES",{396,304,552,200},E3+4,4,0},
            {"DRIVE",{12,64,108,440},DRIVE,1,1,DTYPE}, {"CHORUS",{128,64,108,440},CHORUS,1,1}, {"PHASER",{244,64,108,440},PHASER,1,1},
            {"DELAY",{360,64,240,440},DMIX,3,1}, {"REVERB",{608,64,108,440},VERB,1,1}, {"COMP",{724,64,108,440},COMP,1,1},
            {"OUTPUT",{840,64,108,440},GAIN,1,1}, {"MACROS",{12,64,468,440},MACRO,4,2}, {"ARPEGGIATOR",{488,64,300,440},AMODE,4,2,ASYNC},
            {"GLIDE",{796,64,152,440},GLIDE,1,2},
            {"SAMPLE OSC",{12,64,228,440},SLVL,2,3,RSMP}, {"SUB / NOISE",{248,64,228,440},SUB,2,3,RSUB}, {"FLANGER",{484,64,108,440},FLANGE,1,3},
            {"LFO 1-4 TEMPO SYNC",{600,64,348,178},SYNC,4,3}, {"LFO 1-4 MODE",{600,252,348,178},LMODE,4,3} };
        for (int i = 0; i < 4; ++i) panels.push_back({ "LFO " + String(i + 1), { 12 + i * 236, 512, 228, 180 }, LFO + i * 4, 4, -1 });
        for (auto& pn : panels) {
            int nb = 0, nk = 0;
            std::vector<int> ids;
            for (int i = pn.first; i < pn.first + pn.count; ++i) ids.push_back(i);
            if (pn.extra >= 0) ids.push_back(pn.extra);
            if (pn.extra2 >= 0) ids.push_back(pn.extra2);
            for (int i : ids) defs()[(size_t) i].choices.isEmpty() ? ++nk : ++nb;
            int b = 0, k = 0; const auto a = pn.area;
            for (int i : ids) {
                const auto& d = defs()[(size_t) i];
                if (!d.choices.isEmpty()) {
                    auto* box = new Mod<ComboBox>(); boxes.add(box); box->addItemList(d.choices, 1); add(box, pn.page);
                    const int fk = pn.first == FTYPE ? 0 : pn.first == F2TYPE ? 1 : pn.first == F3TYPE ? 2 : -1;
                    if (fk >= 0) filtComps[fk].add(box);
                    ca.add(new AudioProcessorValueTreeState::ComboBoxAttachment(c.state, d.id, *box));
                    auto refresh = [this, box, i] { box->setColour(ComboBox::outlineColourId, proc.s.src[i] > 0 ? red : pale); box->repaint(); };
                    refresh(); refreshers.push_back(refresh);
                    box->menu = [this, box, refresh, i] { routeMenu(*box, refresh, i); };
                    box->drop = [this, refresh, i](int l) { proc.setRoute(i, l, .5f); refresh(); };
                    const int w = (a.getWidth() - 16) / nb;
                    box->setBounds(a.getX() + 10 + b++ * w, a.getY() + 28, w - 4, 22);
                } else {
                    auto* s = new Mod<Slider>(); knobs.add(s); s->setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
                    s->setTextBoxStyle(Slider::TextBoxBelow, false, 64, 15); add(s, pn.page);
                    sa.add(new AudioProcessorValueTreeState::SliderAttachment(c.state, d.id, *s));
                    auto* lab = new Label({}, d.name); labels.add(lab); lab->setJustificationType(Justification::centred);
                    lab->setFont(12.f); add(lab, pn.page);
                    const int env = pn.first == ENV ? 0 : pn.first == ENV + 4 ? 1 : pn.first == E3 ? 2 : pn.first == E3 + 4 ? 3 : -1;
                    if (env >= 0) { envComps[env].add(s); envComps[env].add(lab); }
                    const int fk = pn.first == FTYPE ? 0 : pn.first == F2TYPE ? 1 : pn.first == F3TYPE ? 2 : -1;
                    if (fk >= 0) { filtComps[fk].add(s); filtComps[fk].add(lab); }
                    auto refresh = [this, s, lab, i] { showRoute(*lab, i); s->depth = proc.s.src[i] > 0 ? proc.s.depth[i].load() : 0.f; s->repaint(); };
                    s->changeDepth = [this, s, i](float d) { proc.setRoute(i, proc.s.src[i], d); s->depth = d; s->repaint(); };
                    s->onValueChange = [s] { s->repaint(); };
                    refresh(); refreshers.push_back(refresh);
                    s->menu = [this, s, refresh, i] { routeMenu(*s, refresh, i); };
                    s->drop = [this, refresh, i](int l) { proc.setRoute(i, l, .5f); refresh(); };
                    const int w = (a.getWidth() - 8) / nk, x = a.getX() + 4 + k++ * w;
                    const bool big = pn.page >= 1;
                    const int y = big ? a.getCentreY() - 70 : pn.first == SUB ? a.getCentreY() - 40 : a.getBottom() - 74;
                    lab->setBounds(x, y, w, 14); s->setBounds(x, y + 14, w, big ? 124 : 60);
                }
            }
        }
        for (int o = 0; o < 3; ++o) {
            load[o].setButtonText("Load WAV"); add(&load[o], 0);
            load[o].setBounds(o * 314 + 232, 70, 78, 19);
            load[o].onClick = [this, o] {
                chooser = std::make_unique<FileChooser>("Choose a wavetable", File(), "*.wav;*.aif;*.aiff");
                chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, o](const FileChooser& fc) {
                    if (proc.loadTable(o, fc.getResult()))
                        proc.state.getParameter(o == 0 ? "aTab" : o == 1 ? "bTab" : "cTab")->setValueNotifyingHost(1.f);
                });
            };
        }
        for (int i = 0; i < 4; ++i) {
            const int x = 12 + i * 236;
            handle[i].lfo = i + 1; handle[i].setButtonText("DRAG"); add(&handle[i], -1); handle[i].setBounds(x + 92, 518, 62, 19);
            draw[i].setButtonText("Draw"); add(&draw[i], -1); draw[i].setBounds(x + 160, 518, 58, 19);
            draw[i].onClick = [this, i] { proc.state.getParameter("l" + String(i + 1) + "Shape")->setValueNotifyingHost(1.f); curve.open(i); };
        }
        for (int i = 4; i < 9; ++i) {
            handle[i].lfo = i + 1; handle[i].setButtonText("DRAG"); add(&handle[i], i < 8 ? 2 : 0);
            handle[i].setBounds(i < 8 ? 12 + 4 + (i - 4) * 115 + 28 : 878, i < 8 ? 340 : 309, 60, 19);
        }
        savePreset.setButtonText("Save"); openPreset.setButtonText("Open");
        add(&openPreset, -1); add(&savePreset, -1); openPreset.setBounds(576, 14, 38, 24); savePreset.setBounds(616, 14, 38, 24);
        initButton.setButtonText("Init"); add(&initButton, -1); initButton.setBounds(656, 14, 38, 24);
        initButton.onClick = [this] {
            if (initButton.getButtonText() == "Init") {
                initButton.setButtonText("Sure?");
                Component::SafePointer<Editor> safe(this);
                Timer::callAfterDelay(2500, [safe] { if (safe != nullptr) safe->initButton.setButtonText("Init"); });
                return;
            }
            initButton.setButtonText("Init");
            proc.initPatch(); for (auto& f : refreshers) f(); repaint();
        };
        savePreset.onClick = [this] { preset(true); }; openPreset.onClick = [this] { preset(false); };
        loadSmp.setButtonText("Load sample"); add(&loadSmp, 3); loadSmp.setBounds(130, 70, 100, 19);
        loadSmp.onClick = [this] {
            chooser = std::make_unique<FileChooser>("Choose a sample", File(), "*.wav;*.aif;*.aiff");
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                [this](const FileChooser& fc) { proc.loadSample(fc.getResult()); });
        };
        for (int t = 0; t < 4; ++t) {
            tab[t].setButtonText(t == 3 ? "ADVANCED" : t == 2 ? "PERFORM" : t ? "FX" : "SYNTH"); tab[t].setClickingTogglesState(true); tab[t].setRadioGroupId(1);
            tab[t].setColour(TextButton::buttonColourId, Colours::transparentBlack); tab[t].setColour(TextButton::buttonOnColourId, red);
            tab[t].setColour(TextButton::textColourOffId, grey); tab[t].setColour(TextButton::textColourOnId, white);
            add(&tab[t], -1); tab[t].setBounds(232 + t * 86, 13, 82, 26);
            tab[t].onClick = [this, t] { showPage(t); };
        }
        tab[0].setToggleState(true, dontSendNotification);
        kb.setColour(MidiKeyboardComponent::keyDownOverlayColourId, red);
        kb.setColour(MidiKeyboardComponent::whiteNoteColourId, white);
        kb.setColour(MidiKeyboardComponent::blackNoteColourId, Colours::black);
        add(&kb, -1); kb.setBounds(12, 698, 936, 48);
        addChildComponent(curve); curve.setBounds(80, 70, 800, 500);
        for (int i = 0; i < 4; ++i) {
            envTab[i].setButtonText(i == 0 ? "1 Amp" : i == 1 ? "2 Filter" : "Env " + String(i + 1));
            add(&envTab[i], 0); envTab[i].setBounds(504 + i * 88, 309, 82, 19);
            envTab[i].onClick = [this, i] { envSel = i; showPage(0); };
        }
        for (int i = 0; i < 3; ++i) {
            fTab[i].setButtonText("F" + String(i + 1)); add(&fTab[i], 0); fTab[i].setBounds(250 + i * 44, 309, 40, 19);
            fTab[i].onClick = [this, i] { filtSel = i; showPage(0); };
        }
        sendLookAndFeelChange(); showPage(0); setSize(960, 752); startTimerHz(30);
    }
    ~Editor() override { setLookAndFeel(nullptr); }
    void arm(bool on) {
        for (auto* k : knobs) { k->getProperties().set("armed", on); k->repaint(); }
        for (auto* b : boxes) { b->getProperties().set("armed", on); b->repaint(); }
    }
    void dragOperationStarted(const DragAndDropTarget::SourceDetails&) override { arm(true); }
    void dragOperationEnded(const DragAndDropTarget::SourceDetails&) override { arm(false); }
    void add(Component* comp, int p) { addAndMakeVisible(comp); if (p >= 0) onPage[p].add(comp); }
    void showPage(int p) {
        page = p;
        for (int i = 0; i < 4; ++i) for (auto* comp : onPage[i]) comp->setVisible(i == p);
        for (int i = 0; i < 4; ++i) {
            for (auto* comp : envComps[i]) comp->setVisible(p == 0 && i == envSel);
            envTab[i].setColour(TextButton::buttonColourId, i == envSel ? red : paper);
            envTab[i].setColour(TextButton::textColourOffId, i == envSel ? white : grey);
        }
        for (int i = 0; i < 3; ++i) {
            for (auto* comp : filtComps[i]) comp->setVisible(p == 0 && i == filtSel);
            fTab[i].setColour(TextButton::buttonColourId, i == filtSel ? red : paper);
            fTab[i].setColour(TextButton::textColourOffId, i == filtSel ? white : grey);
        }
        handle[8].setVisible(p == 0 && envSel > 0); handle[8].lfo = envSel == 1 ? 9 : 11 + envSel;
        repaint();
    }
    void preset(bool save) {
        chooser = std::make_unique<FileChooser>(save ? "Save preset" : "Open preset", File(), "*.crimson");
        const int flags = FileBrowserComponent::canSelectFiles | (save ? FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting : FileBrowserComponent::openMode);
        chooser->launchAsync(flags, [this, save](const FileChooser& fc) {
            const File file = fc.getResult();
            if (file == File()) return;
            if (save) { if (auto x = proc.state.copyState().createXml()) x->writeTo(file.withFileExtension("crimson")); }
            else if (auto x = XmlDocument::parse(file)) { proc.apply(*x); for (auto& f : refreshers) f(); repaint(); }
        });
    }
    static String source(int r, bool full) {
        if (r <= 4) return (full ? "LFO " : "L") + String(r);
        if (r <= 8) return (full ? "Macro " : "M") + String(r - 4);
        return StringArray { "Envelope 2", "Velocity", "Key", "Random", "Envelope 3", "Envelope 4" }[r - 9];
    }
    void showRoute(Label& lab, int i) {
        const int r = proc.s.src[i];
        lab.setText(defs()[(size_t) i].name + (r > 0 ? " [" + source(r, false) + "]" : String()), dontSendNotification);
        lab.setColour(Label::textColourId, r > 0 ? red : grey);
    }
    void routeMenu(Component& knob, std::function<void()> refresh, int i) {
        static const float amounts[6] = { 1.f, .5f, .25f, -.25f, -.5f, -1.f };
        PopupMenu m;
        for (int l = 0; l < 14; ++l) {
            PopupMenu sub;
            for (int k = 0; k < 6; ++k) sub.addItem(l * 10 + k + 1, String(roundToInt(amounts[k] * 100)) + "%");
            m.addSubMenu(source(l + 1, true), sub);
        }
        m.addItem(999, "Remove modulation", proc.s.src[i] > 0);
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(&knob), [safe = Component::SafePointer<Editor>(this), refresh, i](int id) {
            if (safe == nullptr || id == 0) return;
            if (id == 999) safe->proc.setRoute(i, 0, 0);
            else safe->proc.setRoute(i, (id - 1) / 10 + 1, amounts[(id - 1) % 10]);
            refresh();
        });
    }
    Array<Component*> envComps[4]; TextButton envTab[4]; int envSel = 0, drag = 0, filtSel = 0; Array<Component*> filtComps[3];
    int ftype() const { return (int) proc.s.v(filtSel == 0 ? FTYPE : filtSel == 1 ? F2TYPE : F3TYPE); }
    int fcut() const { return filtSel == 0 ? CUT : filtSel == 1 ? F2CUT : F3CUT; }
    int fres() const { return filtSel == 0 ? RES : filtSel == 1 ? F2RES : F3RES; }
    Image spectro { Image::RGB, 120, 40, true }; dsp::FFT fft { 10 };
    const Rectangle<float> fRect { 22, 356, 356, 70 }, eRect { 406, 334, 532, 90 };
    void timerCallback() override {
        float d[2048] {}; const int at = proc.ringPos;
        for (int i = 0; i < 1024; ++i) d[i] = proc.ring[(at + i) % 1024].load() * (.5f - .5f * std::cos(MathConstants<float>::twoPi * i / 1023.f));
        fft.performFrequencyOnlyForwardTransform(d);
        spectro.moveImageSection(0, 0, 1, 0, 119, 40);
        for (int y = 0; y < 40; ++y) {
            const int bin = jlimit(1, 511, (int) std::pow(512.f, (39 - y) / 39.f));
            const float v = jlimit(0.f, 1.f, std::log10(1 + d[bin]) * .5f);
            spectro.setPixelAt(119, y, Colours::black.interpolatedWith(red, jmin(1.f, v * 2)).interpolatedWith(white, jmax(0.f, v * 2 - 1)));
        }
        repaint();
    }
    void setP(int i, float v) { auto* q = proc.s.param[(size_t) i]; q->setValueNotifyingHost(q->convertTo0to1(v)); }
    int envBase() const { return envSel == 0 ? ENV : envSel == 1 ? ENV + 4 : E3 + (envSel - 2) * 4; }
    std::array<juce::Point<float>, 4> envPoints() const {
        const int b = envBase(); const float w = eRect.getWidth() / 3.3f;
        auto seg = [w](float t) { return std::sqrt(t / 8) * w; };
        const float x1 = eRect.getX() + seg(proc.s.v(b)), x2 = x1 + seg(proc.s.v(b + 1)), y = eRect.getBottom() - proc.s.v(b + 2) * eRect.getHeight();
        return { { { x1, eRect.getY() }, { x2, y }, { x2 + 40, y }, { x2 + 40 + seg(proc.s.v(b + 3)), eRect.getBottom() } } };
    }
    void mouseDown(const MouseEvent& e) override {
        drag = 0; if (page != 0) return;
        if (fRect.contains(e.position)) drag = 1;
        else if (eRect.expanded(6).contains(e.position)) {
            const auto p = envPoints(); float best = 1.0e9f;
            for (int i : { 0, 1, 3 }) { const float d = p[(size_t) i].getDistanceFrom(e.position); if (d < best) { best = d; drag = 2 + i; } }
        }
        mouseDrag(e);
    }
    void mouseDrag(const MouseEvent& e) override {
        if (drag == 1) {
            const float x = jlimit(0.f, 1.f, (e.position.x - fRect.getX()) / fRect.getWidth());
            const float y = jlimit(0.f, 1.f, (fRect.getBottom() - e.position.y) / fRect.getHeight());
            if (ftype() == 13) {
                const float hz = 20 * std::pow(1000.f, x), shift = proc.s.v(fcut()) / 6000;
                proc.setDrawn(jlimit(0, 11, roundToInt(std::log2(hz / (40 * shift)) / .75f)), y);
            } else { setP(fcut(), 20 * std::pow(1000.f, x)); setP(fres(), y); }
        } else if (drag > 1) {
            const int b = envBase(); const float w = eRect.getWidth() / 3.3f; const auto p = envPoints();
            auto time = [w](float dx) { const float n = jlimit(0.f, 1.f, dx / w); return jmax(.001f, n * n * 8); };
            if (drag == 2) setP(b, time(e.position.x - eRect.getX()));
            if (drag == 3) { setP(b + 1, time(e.position.x - p[0].x)); setP(b + 2, jlimit(0.f, 1.f, (eRect.getBottom() - e.position.y) / eRect.getHeight())); }
            if (drag == 5) setP(b + 3, time(e.position.x - p[2].x));
        }
    }
    void box(Graphics& g, Rectangle<float> r) { g.setColour(paper); g.fillRoundedRectangle(r.expanded(4), 6); }
    void extras(Graphics& g) {
        g.drawImageAt(spectro, 826, 6);
        g.setColour(paper); g.fillRect(698, 6, 122, 40);
        Path sc; const int at = proc.ringPos;
        for (int x = 0; x < 120; ++x) {
            const float y = 26 - jlimit(-1.f, 1.f, proc.ring[(at + x * 8) % 1024].load()) * 18;
            if (x == 0) sc.startNewSubPath(699, y); else sc.lineTo(699.f + x, y);
        }
        g.setColour(red); g.strokePath(sc, PathStrokeType(1.3f));
        for (int i = 0; i < 4; ++i) {
            const Rectangle<float> r(26.f + i * 236, 572, 200, 36); box(g, r);
            const int type = (int) proc.s.v(LFO + i * 4);
            auto val = [&](float ph) { return type == 5 ? proc.s.curve[i][jlimit(0, 255, int(ph * 255))].load()
                : type == 4 ? std::sin((std::floor(ph * 8) + 1) * 12.9f) : shape(type, ph); };
            Path path;
            for (int x = 0; x <= 200; ++x) { const float y = r.getCentreY() - val(x / 201.f) * 17; if (x == 0) path.startNewSubPath(r.getX(), y); else path.lineTo(r.getX() + x, y); }
            g.setColour(red); g.strokePath(path, PathStrokeType(1.5f));
            const float ph = proc.s.visPh[i];
            g.setColour(white); g.drawVerticalLine(int(r.getX() + ph * 200), r.getY(), r.getBottom());
            g.fillEllipse(r.getX() + ph * 200 - 3, r.getCentreY() - val(ph) * 17 - 3, 6, 6);
        }
        if (page != 0) return;
        box(g, fRect);
        for (int pass = 0; pass < 3; ++pass) {
            const int k = (filtSel + 1 + pass) % 3, type = (int) proc.s.v(k == 0 ? FTYPE : k == 1 ? F2TYPE : F3TYPE); Path path;
            const float cf = jmax(20.f, proc.s.visCut[k].load());
            for (int x = 0; x <= 356; ++x) {
                const float a = Multi::response(type, 20 * std::pow(1000.f, x / 356.f), cf, proc.s.visRes[k], proc.s.drawn);
                const float db = jlimit(-36.f, 24.f, 20 * std::log10(a + 1.0e-5f)), y = fRect.getBottom() - (db + 36) / 60 * fRect.getHeight();
                if (x == 0) path.startNewSubPath(fRect.getX(), y); else path.lineTo(fRect.getX() + x, y);
            }
            g.setColour(k == filtSel ? red : grey.withAlpha(.35f)); g.strokePath(path, PathStrokeType(k == filtSel ? 2.f : 1.f));
        }
        g.setColour(white);
        g.fillEllipse(fRect.getX() + std::log(proc.s.v(fcut()) / 20) / std::log(1000.f) * fRect.getWidth() - 4, fRect.getBottom() - proc.s.v(fres()) * fRect.getHeight() - 4, 8, 8);
        box(g, eRect);
        const auto p = envPoints(); Path env;
        env.startNewSubPath(eRect.getX(), eRect.getBottom()); for (auto& q : p) env.lineTo(q);
        g.setColour(red); g.strokePath(env, PathStrokeType(2));
        g.setColour(white); for (int i : { 0, 1, 3 }) g.fillEllipse(Rectangle<float>(9, 9).withCentre(p[(size_t) i]));
        const float level = proc.s.visEnv[envSel];
        g.setColour(white.withAlpha(.4f)); g.drawHorizontalLine(int(eRect.getBottom() - level * eRect.getHeight()), eRect.getX(), eRect.getRight());
    }
    void paint(Graphics& g) override {
        g.fillAll(paper);
        g.setColour(Colour(0xff0e121a)); g.fillRect(0, 0, getWidth(), 52); g.setColour(pale); g.fillRect(0, 51, getWidth(), 1);
        g.setColour(white); g.setFont(Font(FontOptions(22.f, Font::bold))); g.drawText("CRIMSON", 20, 0, 200, 52, Justification::centredLeft);
        g.setFont(Font(FontOptions(11.5f, Font::bold)));
        for (auto& pn : panels) {
            if (pn.page >= 0 && pn.page != page) continue;
            g.setColour(card); g.fillRoundedRectangle(pn.area.toFloat(), 6);
            g.setColour(pale); g.drawRoundedRectangle(pn.area.toFloat().reduced(.5f), 6, 1);
            g.setColour(red); g.fillRect(pn.area.getX() + 10, pn.area.getY() + 9, 3, 11);
            g.setColour(ink); g.drawText(pn.title.toUpperCase(), pn.area.getX() + 19, pn.area.getY() + 6, 180, 18, Justification::centredLeft);
        }
        extras(g);
        if (page != 0) return;
        for (int o = 0; o < 3; ++o) {
            const float x0 = 22.f + o * 314, mid = 161;
            g.setColour(paper); g.fillRoundedRectangle(x0, 120, 288, 82, 8);
            const Table& t = proc.s.table(o);
            const int type = (int) proc.s.v(oscBase(o) + 1);
            auto trace = [&](float pos, float warpAmt, float dx, float dy) {
                Path path;
                for (int x = 0; x <= 232; ++x) {
                    const float y = mid + dy - t.get(pos, 2, Voice::warp(type, warpAmt, x / 233.f)) * 24;
                    if (x == 0) path.startNewSubPath(x0 + 10 + dx, y); else path.lineTo(x0 + 10 + dx + x, y);
                }
                return path;
            };
            g.setColour(red.withAlpha(.18f));
            for (int k = 0; k < 6; ++k) g.strokePath(trace(k / 5.f, 0, k * 7.f, 10 - k * 4.f), PathStrokeType(1));
            const float pos = proc.s.visPos[o];
            const Path live = trace(pos, proc.s.visWarp[o], pos * 35, 10 - pos * 20);
            g.setColour(red.withAlpha(.3f)); g.strokePath(live, PathStrokeType(6));
            g.setColour(ink); g.strokePath(live, PathStrokeType(2));
        }
    }
};
// resizable window: scales the whole interface and remembers its size
struct MainView : AudioProcessorEditor {
    Crimson& proc; Editor ui;
    MainView(Crimson& c) : AudioProcessorEditor(c), proc(c), ui(c) {
        addAndMakeVisible(ui);
        setResizable(true, true);
        setResizeLimits(640, 501, 1920, 1504);
        getConstrainer()->setFixedAspectRatio(960.0 / 752.0);
        const int w = jlimit(640, 1920, (int) proc.state.state.getProperty("width", 960));
        setSize(w, roundToInt(w * 752.0 / 960.0));
    }
    void paint(Graphics& g) override { g.fillAll(paper); }
    void resized() override {
        ui.setTransform(AffineTransform::scale(getWidth() / 960.f, getHeight() / 752.f));
        proc.state.state.setProperty("width", getWidth(), nullptr);
    }
};
AudioProcessorEditor* Crimson::createEditor() { return new MainView(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Crimson(); }
