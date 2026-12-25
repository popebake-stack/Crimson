#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
using namespace juce;

// parameter indices: two oscillators of 8, then the rest
enum { OSC=0, SUB=16, NOISE, FTYPE, CUT, RES, FENV, ENV=22, LFO=30, DRIVE=46, CHORUS, DMIX, DTIME, DFB, VERB, GAIN, PHASER, COMP, FDRIVE, GLIDE, MACRO, AMODE=MACRO+4, ARATE, AOCT, AGATE, SYNC, LMODE=SYNC+4, ASYNC=LMODE+4, F2TYPE, F2CUT, DTYPE, FLANGE, SLVL, SSEMI, E3, OC=E3+8, F2RES=OC+8, F3TYPE, F3CUT, F3RES, F1OUT, F2OUT, RA, RB, RC, RSUB, RSMP, XMIX, XTONE, CRATE, CDEPTH, CFB, FRATE, FDEPTH, FFB, PRATE, PDEPTH, PFB, PFREQ, DSYNC, DMODE, DDAMP, VSIZE, VDAMP, VWIDTH, CRATIO, CATK, CREL, EQLO, EQHI, SWIDTH, OD, RD=OD+8, TYPE, SPM=TYPE+3, FKEY=SPM+3, FVEL=FKEY+3, SM2=FVEL+3, SA2=SM2+4, SSC=SA2+4, SNO=SSC+4, FINE=SNO+4, TMODE=FINE+4, RDEN=TMODE+4, RSRC=RDEN+4, DLO=RSRC+4, DHI, VTYPE, VLO, VHI, FE2, FE3, NUM };
static int oscBase(int o) { return o < 2 ? o * 8 : o == 2 ? OC : OD; }
struct Def { String id, name; float lo, hi, def, mid; StringArray choices; bool whole; };

static const std::vector<Def>& defs() {
    static const std::vector<Def> all = [] {
        std::vector<Def> d;
        auto k = [&](String id, String n, float lo, float hi, float def, float mid = 0, bool whole = false) { d.push_back({ id, n, lo, hi, def, mid, {}, whole }); };
        auto c = [&](String id, String n, StringArray items, int def) { d.push_back({ id, n, 0, float(items.size() - 1), float(def), 0, items, true }); };
        for (int o = 0; o < 2; ++o) {
            String x = o ? "b" : "a";
            c(x+"Tab", "Table", { "Basic Shapes", "Pulse Width", "Harmonics", "Saw Stack", "Square Sync", "Sine Sync", "Saw Sync", "FM Soft", "FM Bright", "FM Metal", "Phase Bend", "Wavefold", "Soft Clip", "Bit Crush", "Stair Steps", "Formant", "Vowel Sweep", "Organ", "Hollow", "Octaves", "Fifths", "Triangle Fold", "Half Sine", "Digital", "Comb", "User WAV", "Aurora", "Glass Choir", "Velvet Saw", "Cathedral", "Solar Wind", "Crystal Bloom", "Deep Ocean", "Silk Road", "Nebula", "Golden Hour", "Star Vowels", "Prism", "Harmonic Ladder", "Warm Tape", "Moonlight", "Cello Drift", "Brass Bloom", "Electric Keys", "Bell Tower", "Fifth Dimension", "Octave Garden", "Shimmer Pad", "Liquid Reed", "Infinite Rise", "Frozen Strings", "Phase Garden", "Ember", "Jade Flute", "Sunrise Organ", "Supernova" }, o);
            c(x+"Warp", "Warp", { "Warp Off", "Bend", "Sync", "Mirror", "PWM", "Quantize", "FM Other", "Ring Other" }, 0);
            k(x+"Pos", "Position", 0, 1, .66f); k(x+"WAmt", "Warp", 0, 1, 0); k(x+"Semi", "Semi", -24, 24, o ? -12.f : 0.f, 0, true);
            k(x+"Uni", "Unison", 1, 16, o ? 1.f : 3.f, 0, true); k(x+"Det", "Detune", 0, 1, .2f); k(x+"Lvl", "Level", 0, 1, o ? 0.f : .8f);
        }
        k("sub", "Sub", 0, 1, 0); k("noise", "Noise", 0, 1, 0);
        c("fType", "Type", { "Low 12", "Band 12", "High 12", "Low 24", "Notch", "High 24", "Band 24", "Low 48", "Peak", "All Pass", "Comb +", "Comb -", "Formant", "Draw" }, 0);
        k("cut", "Cutoff", 20, 20000, 6000, 1000); k("res", "Reso", 0, 1, .15f); k("fEnv", "Env > F1", -1, 1, .2f);
        for (String x : { "e", "m" }) {
            k(x+"A", "Attack", .001f, 8, .005f, .5f); k(x+"D", "Decay", .001f, 8, .4f, .5f);
            k(x+"S", "Sustain", 0, 1, x == "e" ? .8f : .2f); k(x+"R", "Release", .001f, 8, .25f, .5f);
        }
        for (int i = 1; i <= 4; ++i) {
            String x = "l" + String(i);
            c(x+"Shape", "Shape", { "Sine", "Triangle", "Saw", "Square", "Sample & Hold", "Custom" }, 0);
            c(x+"Dest", "Target", { "Off", "A Position", "B Position", "Cutoff", "Pitch", "A Warp", "B Warp", "Volume" }, 0);
            k(x+"Rate", "Rate", .02f, 30, 2, 2); k(x+"Amt", "Amount", 0, 1, 1);
        }
        k("drive", "Drive", 0, 1, 0); k("chorus", "Mix", 0, 1, 0); k("dMix", "Mix", 0, 1, 0);
        k("dTime", "Time", .02f, 1.5f, .35f, .3f); k("dFb", "Feedback", 0, .9f, .35f); k("verb", "Mix", 0, 1, .1f); k("gain", "Gain", 0, 1, .5f);
        k("phaser", "Mix", 0, 1, 0); k("comp", "Amount", 0, 1, 0); k("fDrive", "Drive", 0, 1, 0); k("glide", "Glide", 0, 1, 0);
        for (int i = 1; i <= 4; ++i) k("m" + String(i), "Macro " + String(i), 0, 1, 0);
        c("aMode", "Arp", { "Arp Off", "Up", "Down", "Up Down", "Random" }, 0);
        k("aRate", "Notes/sec", 1, 24, 8, 8); k("aOct", "Octaves", 1, 4, 1, 0, true); k("aGate", "Gate", .05f, .95f, .5f);
        const StringArray div { "Free", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/8T" };
        for (int i = 1; i <= 4; ++i) c("l" + String(i) + "Sync", "Sync", div, 0);
        for (int i = 1; i <= 4; ++i) c("l" + String(i) + "Mode", "Mode", { "Retrig", "One Shot", "Free" }, 0);
        c("aSync", "Arp Sync", div, 0); c("f2Type", "Filter 2", { "Low 12", "Band 12", "High 12", "Low 24", "Notch", "High 24", "Band 24", "Low 48", "Peak", "All Pass", "Comb +", "Comb -", "Formant", "Draw" }, 0);
        k("f2Cut", "Cutoff 2", 20, 20000, 2000, 1000); c("dType", "Drive Type", { "Soft", "Hard", "Fold", "Crush", "Tube", "Rectify" }, 0);
        k("flange", "Mix", 0, 1, 0); k("sLvl", "Level", 0, 1, 0); k("sSemi", "Tune", -24, 24, 0, 0, true);
        for (String x : { "g", "h" }) { k(x+"A", "Attack", .001f, 8, .2f, .5f); k(x+"D", "Decay", .001f, 8, .5f, .5f);
            k(x+"S", "Sustain", 0, 1, .5f); k(x+"R", "Release", .001f, 8, .4f, .5f); }
        c("cTab", "Table", { "Basic Shapes", "Pulse Width", "Harmonics", "Saw Stack", "Square Sync", "Sine Sync", "Saw Sync", "FM Soft", "FM Bright", "FM Metal", "Phase Bend", "Wavefold", "Soft Clip", "Bit Crush", "Stair Steps", "Formant", "Vowel Sweep", "Organ", "Hollow", "Octaves", "Fifths", "Triangle Fold", "Half Sine", "Digital", "Comb", "User WAV", "Aurora", "Glass Choir", "Velvet Saw", "Cathedral", "Solar Wind", "Crystal Bloom", "Deep Ocean", "Silk Road", "Nebula", "Golden Hour", "Star Vowels", "Prism", "Harmonic Ladder", "Warm Tape", "Moonlight", "Cello Drift", "Brass Bloom", "Electric Keys", "Bell Tower", "Fifth Dimension", "Octave Garden", "Shimmer Pad", "Liquid Reed", "Infinite Rise", "Frozen Strings", "Phase Garden", "Ember", "Jade Flute", "Sunrise Organ", "Supernova" }, 2); c("cWarp", "Warp", { "Warp Off", "Bend", "Sync", "Mirror", "PWM", "Quantize", "FM Other", "Ring Other" }, 0);
        k("cPos", "Position", 0, 1, .3f); k("cWAmt", "Warp", 0, 1, 0); k("cSemi", "Semi", -24, 24, 0, 0, true);
        k("cUni", "Unison", 1, 16, 1, 0, true); k("cDet", "Detune", 0, 1, .2f); k("cLvl", "Level", 0, 1, 0);
        k("f2Res", "Reso", 0, 1, .15f); c("f3Type", "Filter 3", { "Low 12", "Band 12", "High 12", "Low 24", "Notch", "High 24", "Band 24", "Low 48", "Peak", "All Pass", "Comb +", "Comb -", "Formant", "Draw" }, 2); k("f3Cut", "Cutoff 3", 20, 20000, 500, 1000); k("f3Res", "Reso", 0, 1, .15f);
        c("f1Out", "Out 1", { "To Output", "To F2", "To F3" }, 0); c("f2Out", "Out 2", { "To Output", "To F3" }, 0);
        for (String x : { "rA", "rB", "rC", "rSub", "rSmp" }) c(x, "Route", { "To F1", "To F2", "To F3", "No Filter" }, 0);
        k("xMix", "Mix", 0, 1, 1); k("xTone", "Tone", 200, 20000, 20000, 3000);
        k("cRate", "Rate", .05f, 10, 1, 1); k("cDepth", "Depth", 0, 1, .25f); k("cFb", "Feedback", -.9f, .9f, 0);
        k("fRate", "Rate", .02f, 5, .3f, .5f); k("fDepth", "Depth", 0, 1, .5f); k("fFb", "Feedback", -.95f, .95f, .7f);
        k("pRate", "Rate", .02f, 8, .5f, 1); k("pDepth", "Depth", 0, 1, .5f); k("pFb", "Feedback", -.9f, .9f, .3f); k("pFreq", "Centre", 100, 8000, 1300, 1300);
        c("dSync", "Delay Sync", div, 0); c("dMode", "Delay Mode", { "Stereo", "Ping Pong", "Tape", "Analog", "Reverse", "Diffused" }, 0); k("dDamp", "Tone", 300, 20000, 20000, 3000);
        k("vSize", "Size", 0, 1, .7f); k("vDamp", "Damping", 0, 1, .5f); k("vWidth", "Width", 0, 1, 1);
        k("cRatio", "Ratio", 1, 20, 4, 5); k("cAtk", "Attack", .1f, 200, 5, 20); k("cRel", "Release", 5, 1000, 100, 150);
        k("eqLo", "Low dB", -18, 18, 0); k("eqHi", "High dB", -18, 18, 0); k("sWidth", "Width", 0, 2, 1);
        c("dTab", "Table", { "Basic Shapes", "Pulse Width", "Harmonics", "Saw Stack", "Square Sync", "Sine Sync", "Saw Sync", "FM Soft", "FM Bright", "FM Metal", "Phase Bend", "Wavefold", "Soft Clip", "Bit Crush", "Stair Steps", "Formant", "Vowel Sweep", "Organ", "Hollow", "Octaves", "Fifths", "Triangle Fold", "Half Sine", "Digital", "Comb", "User WAV", "Aurora", "Glass Choir", "Velvet Saw", "Cathedral", "Solar Wind", "Crystal Bloom", "Deep Ocean", "Silk Road", "Nebula", "Golden Hour", "Star Vowels", "Prism", "Harmonic Ladder", "Warm Tape", "Moonlight", "Cello Drift", "Brass Bloom", "Electric Keys", "Bell Tower", "Fifth Dimension", "Octave Garden", "Shimmer Pad", "Liquid Reed", "Infinite Rise", "Frozen Strings", "Phase Garden", "Ember", "Jade Flute", "Sunrise Organ", "Supernova" }, 2);
        c("dSpec", "Spectral", { "Stretch", "Shift", "Smear", "Low Pass", "High Pass", "Odd / Even", "Formant", "Disperse", "Random Amps", "Comb", "Gate", "Reverse", "Vocode" }, 0);
        k("dPos", "Position", 0, 1, .5f); k("dAmt", "Amount", 0, 1, .3f); k("dSemi", "Semi", -24, 24, 0, 0, true);
        k("dUni", "Unison", 1, 16, 1, 0, true); k("dDet", "Detune", 0, 1, .2f); k("dLvl", "Level", 0, 1, 0);
        c("rD", "Route", { "To F1", "To F2", "To F3", "No Filter" }, 0);
        for (String x : { "a", "b", "c" }) c(x + "Type", "Type", { "Wavetable", "Spectral", "Sample", "Granular" }, 0);
        const StringArray spectralModes = d[(size_t) OD + 1].choices;
        for (String x : { "a", "b", "c" }) c(x + "Spec", "Spectral", spectralModes, 0);
        for (int i = 1; i <= 3; ++i) k("f" + String(i) + "Key", "Key", 0, 1, 0);
        for (int i = 1; i <= 3; ++i) k("f" + String(i) + "Vel", "Velocity", -1, 1, 0);
        for (int i = 0; i < 4; ++i) c("sm2" + String(i), "Effect 2", spectralModes, 2);
        for (int i = 0; i < 4; ++i) k("sa2" + String(i), "Amount 2", 0, 1, 0);
        for (int i = 0; i < 4; ++i) k("ssc" + String(i), "Scan", -1, 1, 0);
        for (int i = 0; i < 4; ++i) k("sno" + String(i), "Breath", 0, 1, 0);
        for (int i = 0; i < 4; ++i) k("fine" + String(i), "Fine", -100, 100, 0, 0, true);
        for (int i = 0; i < 4; ++i) c("tune" + String(i), "Tuning", { "Semitones", "Harmonics", "Ratio" }, 0);
        for (int i = 0; i < 4; ++i) k("rden" + String(i), "Divide by", 1, 16, 1, 0, true);
        for (int i = 0; i < 4; ++i) c("rsrc" + String(i), "Ratio to", { "Played note", "Oscillator A", "Oscillator B", "Oscillator C" }, 0);
        k("dLo", "Low cut", 20, 2000, 20, 250); k("dHi", "High cut", 500, 20000, 20000, 4000);
        c("vType", "Reverb", { "Room", "Hall", "Plate", "Shimmer", "Spring" }, 0);
        k("vLo", "Low cut", 20, 2000, 20, 250); k("vHi", "High cut", 500, 20000, 20000, 4000);
        k("f2Env", "Env > F2", -1, 1, 0); k("f3Env", "Env > F3", -1, 1, 0);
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
// complex tables: strength of harmonic h at position a
static float harmonic(int w, int h, float a) {
    const float pi = MathConstants<float>::pi, n = (float) h, oct = std::log2(n), one = h == 1 ? 1.f : 0.f;
    auto P = [n](float p) { return std::pow(n, -p); };
    auto bell = [oct](float c, float wd) { const float d = (oct - c) / wd; return std::exp(-d * d); };
    auto sq = [](float x) { return x * x; };
    auto rank = [h](std::initializer_list<int> l) { int k = 0; for (int x : l) { if (x == h) return k; ++k; } return -1; };
    switch (w) {
        case 0: return P(1.2f) * (.15f + 2 * bell(a * 5, .7f)) + one * .4f;
        case 1: return P(1) * (bell(1 + a * 2, .5f) + 1.4f * bell(3 + a, .35f)) + one * .6f;
        case 2: return P(2.4f - a * 1.4f);
        case 3: { const int k = rank({ 1, 2, 3, 4, 6, 8, 12, 16, 24, 32 }); return k < 0 ? 0.f : P(.7f) * jlimit(0.f, 1.f, a * 9 - k + 1); }
        case 4: return P(1) * (.5f + .5f * std::cos(n * (.3f + a * 2.2f))) + one * .3f;
        case 5: return h % 2 ? P(.8f) * (.2f + 2 * bell(1 + a * 4, .6f)) + one * .4f : 0.f;
        case 6: return P(1.6f) * (1 + a * 4 * sq(std::sin(n * .9f + a * 6)));
        case 7: return P(1.1f) * std::abs(std::sin(n * (.25f + a * .9f))) + one * .3f;
        case 8: return P(.9f) * (.25f + .75f * sq(std::sin(n * 1.7f + a * pi * 2)));
        case 9: return P(1.6f - a * .6f) * (h % 2 ? 1.f : a);
        case 10: return P(.5f) * (bell(1.5f + 1.2f * std::sin(a * pi), .4f) + .8f * bell(3.4f + a * 1.4f, .25f)) + one * .5f;
        case 11: return P(1) * (.5f + .5f * std::cos(2 * pi * (a - h % 3 / 3.f))) + one * .35f;
        case 12: return P(.4f) * std::exp(-sq((n - 1 - a * 15) / 2.5f)) + one * .7f;
        case 13: return P(1.1f) / (1 + std::pow(n / (2 + a * 40), 4.f));
        case 14: return P(1.3f) * (.55f + .45f * std::cos(oct * 2 * pi * a * 1.5f));
        case 15: return P(1) * (.35f + bell(1.6f + .4f * std::sin(2 * pi * a), .3f) + 1.2f * bell(3 + .5f * std::cos(2 * pi * a), .35f));
        case 16: return P(.7f) * std::exp(-n / (1.2f + a * a * 22));
        case 17: return h == 1 ? 1 : h == 2 ? .15f + .5f * a : h == 3 ? .3f * (1 - a) : h == 4 ? .5f * a : h == 7 ? .3f * std::sin(pi * a) : h == 14 ? .22f * a : 0.f;
        case 18: { const int k = rank({ 1, 2, 3, 5, 8, 13, 21, 34 }); return k < 0 ? 0.f : P(.45f) * sq(std::cos(a * 1.5f - k * .4f)) + one * .4f; }
        case 19: return P(1) * (h % 3 == 0 ? .15f + 1.3f * a : 1 - a * .75f);
        case 20: return (h & (h - 1)) == 0 ? P(.5f) : P(1.1f) * a * (.4f + .6f * sq(std::sin(n + a * 4)));
        case 21: return P(1) * (h < 4 ? 1.f : a * (.5f + .5f * std::sin(n * 2.4f + a * 9)) * 1.6f);
        case 22: return P(.9f) * (h % 2 ? 1.f : .15f + .85f * a) * (.3f + 1.8f * bell(1.5f + 2.5f * a, .5f));
        case 23: return P(.6f) * std::pow(.5f + .5f * std::cos(2 * pi * (oct - a)), 3.f) * (h < 48 ? 1.f : .3f) + one * .3f;
        case 24: return P(1.1f) * (.55f + .45f * std::sin(n * n * .37f + a * 2 * pi));
        case 25: return P(1) * std::sqrt(std::abs(std::cos(n * a * .8f)));
        case 26: return P(1.8f - a) * (1 + .8f * std::cos(n * pi * a));
        case 27: return h == 1 ? 1 : h == 2 ? .08f + a * .6f : h == 3 ? .25f * (1 - a) + .1f : P(2.2f) * a * 1.5f;
        case 28: { const int k = rank({ 1, 2, 3, 4, 5, 6, 8, 10, 12, 16 }); return k < 0 ? 0.f : std::exp(-sq((k - a * 8) / 2.6f)) * P(.25f) + one * .5f; }
        default: return P(1.2f - a * .5f) * (.35f + .65f * sq(std::sin(n * .5f + a * 5))) * (1 + 2 * bell(a * 5, .5f));
    }
}
static std::shared_ptr<const Table> complexTable(int w) {
    static const std::vector<float> sine = [] { std::vector<float> v((size_t) Table::N); for (int i = 0; i < Table::N; ++i) v[(size_t) i] = std::sin(MathConstants<float>::twoPi * i / Table::N); return v; }();
    const int frames = 16, N = Table::N; std::vector<float> raw((size_t) (frames * N));
    for (int f = 0; f < frames; ++f) {
        float amp[97] {}, power = 1.0e-6f;
        for (int h = 1; h <= 96; ++h) { amp[h] = harmonic(w, h, f / float(frames - 1)); power += amp[h] * amp[h]; }
        for (int h = 1; h <= 96; ++h) {
            const float g = amp[h] / std::sqrt(power); if (std::abs(g) < .0005f) continue;
            for (int i = 0; i < N; ++i) raw[(size_t) (f * N + i)] += g * sine[(size_t) ((i * h + (h * h - 1) * (5 + w)) & (N - 1))];
        }
    }
    return std::make_shared<const Table>(raw);
}
static std::shared_ptr<const Table> builtIn(int which) {
    static const auto all = [] {
        std::array<std::shared_ptr<const Table>, 55> t;
        for (int w = 0; w < 30; ++w) t[(size_t) (25 + w)] = complexTable(w);
        for (int w = 0; w < 25; ++w) {
            const int frames = w == 0 ? 4 : 8;
            std::vector<float> r((size_t) frames * Table::N);
            for (int f = 0; f < frames; ++f) for (int i = 0; i < Table::N; ++i)
                r[(size_t) (f * Table::N + i)] = wave(w, f, float(i) / Table::N);
            t[(size_t) w] = std::make_shared<const Table>(r);
        }
        return t;
    }();
    return all[(size_t) jlimit(0, 54, which > 25 ? which - 1 : jmin(which, 24))];
}

struct Shared { std::vector<std::atomic<float>*> p; std::shared_ptr<const Table> user[4]; std::vector<Table> spec = std::vector<Table>(4, Table(std::vector<float>(2 * Table::N, 0.f)));
    int specAge[4] { 1 << 20, 1 << 20, 1 << 20, 1 << 20 };
    std::shared_ptr<const AudioBuffer<float>> clip[4]; std::shared_ptr<const Table> clipTable[4]; double clipSr[4] {}; float clipRoot[4] {};
    int kind(int o) const { return o == 3 ? 1 : (int) v(TYPE + o); }
    const Table& spectralSource(int o) const { return (int) v(oscBase(o)) == 25 && clipTable[o] ? *clipTable[o] : table(o); }
    std::atomic<float> curve[4][256];
    std::vector<RangedAudioParameter*> param; float lastNote = 60, bpm = 120;
    mutable std::atomic<float> visPos[4] {}, visWarp[4] {}, visCut[3] {}, visRes[3] {}, visPh[4] {}, visEnv[4] {};
    std::atomic<float> drawn[3][24] {}, harm[4][32] {}; std::atomic<bool> harmDirty[4] {}; int noteStamp = 0;
    std::shared_ptr<const AudioBuffer<float>> sample; double sampleSr = 44100;
    float rateHz(int div, float freeHz) const {
        static const float beats[8] = { 1, 4, 2, 1, .5f, .25f, .125f, 1.f / 3 };
        return div <= 0 ? freeHz : bpm / 60.f / beats[jmin(div, 7)];
    }
    std::atomic<int> src[NUM] {}; std::atomic<float> depth[NUM] {};
    mutable std::atomic<float> visSrc[14] {}, visFx[14] {};
    static bool isEffect(int i) { return (i >= DRIVE && i <= COMP) || i == FLANGE || (i >= XMIX && i <= SWIDTH) || (i >= DLO && i <= VHI); }
    std::atomic<bool> flip[NUM] {}; float freePh[4] {};
    static bool nativeBipolar(int r) { return r <= 4 || r == 11; }
    bool isBipolar(int i) const { return nativeBipolar(src[i].load()) != flip[i].load(); }
    float mv(int i, const float* lv) const {
        const int r = src[i].load(); if (r < 1 || r > 14) return v(i);
        auto* q = param[(size_t) i];
        float m = lv[r - 1];
        if (flip[i].load()) m = nativeBipolar(r) ? (m + (r <= 4 ? v(LFO + (r - 1) * 4 + 3) : 1.f)) * .5f : m * 2 - 1;
        return settle(q->convertFrom0to1(jlimit(0.f, 1.f, q->convertTo0to1(v(i)) + m * depth[i].load())));
    }
    // dropdown values can arrive as 0.99999, so settle them on the whole number
    static float settle(float x) { const float r = std::round(x); return std::abs(x - r) < .001f ? r : x; }
    float v(int i) const { return settle(p[(size_t) i]->load()); }
    const Table& table(int o, int t = -1) const { if (t < 0) t = (int) v(oscBase(o)); if (t == 25) return user[o] ? *user[o] : *builtIn(0); return *builtIn(t); }
};

struct Sound : SynthesiserSound { bool appliesToNote(int) override { return true; } bool appliesToChannel(int) override { return true; } };

static float bandHz(int i) { return 30 * std::pow(2.f, i * .4f); }
static float bandGain(float height) { return height < .01f ? 0.f : std::pow(10.f, (height * 60 - 48) / 20); }
struct Multi {
    float g[24] {};
    dsp::StateVariableTPTFilter<float> f[4], band[24]; std::vector<float> comb[2]; int type = 0, w = 0; float len = 100; float res = 0, fb = 0;
    void prepare(double sr) { for (auto& x : f) x.prepare({ sr, 512, 2 }); for (auto& x : band) { x.prepare({ sr, 512, 2 }); x.setType(dsp::StateVariableTPTFilterType::bandpass); x.setResonance(4); }
        for (auto& c : comb) c.assign(8192, 0.f); }
    void reset() { for (auto& x : f) x.reset(); for (auto& x : band) x.reset(); for (auto& c : comb) std::fill(c.begin(), c.end(), 0.f); }
    float q() const { return .707f + res * 8; }
    void set(int t, float cut, float r, double sr, const std::atomic<float>* heights) {
        type = t; res = r; const float top = float(sr * .45);
        const int kind = (t == 1 || t == 6 || t == 8 || t == 9 || t == 4 || t == 12) ? 1 : (t == 2 || t == 5) ? 2 : 0;
        static const float vowel[3] = { .7f, 1.2f, 2.6f };
        for (int i = 0; i < 4; ++i) {
            f[i].setType((dsp::StateVariableTPTFilterType) kind);
            f[i].setCutoffFrequency(jlimit(20.f, top, t == 12 ? cut * vowel[i % 3] : cut));
            f[i].setResonance(t == 12 ? 4 + r * 8 : i == 0 ? q() : .707f);
        }
        if (t == 13) for (int i = 0; i < 24; ++i) { const float hz = bandHz(i) * cut / 6000; g[i] = hz < top ? bandGain(heights[i].load()) / 6 : 0.f; band[i].setCutoffFrequency(jlimit(20.f, top, hz)); }
        len = jlimit(1.f, 8190.f, float(sr / cut)); fb = (t == 11 ? -1.f : 1.f) * (.3f + .65f * r);
    }
    float run(int ch, float x) {
        if (type == 10 || type == 11) {
            const int whole = (int) len; const float part = len - whole;
            const float back = comb[ch][(size_t) ((w - whole + 8192) % 8192)] * (1 - part) + comb[ch][(size_t) ((w - whole - 1 + 8192) % 8192)] * part;
            const float y = x + fb * back; comb[ch][(size_t) w] = y;
            return y * (1 - std::abs(fb) * .5f);
        }
        if (type == 12) { float y = 0; for (int i = 0; i < 3; ++i) y += f[i].processSample(ch, x) / (4 + res * 8); return y * 1.5f; }
        if (type == 13) { float y = 0; for (int i = 0; i < 24; ++i) { const float b = band[i].processSample(ch, x); y += b * g[i]; } return y; }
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
        if (t == 13) {
            float re = 0, im = 0;
            for (int i = 0; i < 24; ++i) {
                const float x = hz / (bandHz(i) * cut / 6000), b = x / 4, c = 1 - x * x, n = bandGain(gains[i].load()) / 1.5f / (c * c + b * b);
                re += b * b * n; im += b * c * n;
            }
            return std::sqrt(re * re + im * im);
        }
        float y = 0; const float q = 4 + res * 8;
        static const float vowel[3] = { .7f, 1.2f, 2.6f };
        for (int i = 0; i < 3; ++i) { const float x = hz / (cut * vowel[i]); y += x / D(x, q) / q * 1.5f; }
        return y;
    }
};

struct Voice : SynthesiserVoice {
    const Shared& s; ADSR amp, mod; Multi multi[3]; ADSR e3, e4; double smp = 0, clipPos[4][16] {};
    static float read(const AudioBuffer<float>& b, double p) {
        const int i = (int) p; if (p < 0 || i + 1 >= b.getNumSamples()) return 0;
        const float f = float(p - i); return b.getSample(0, i) * (1 - f) + b.getSample(0, i + 1) * f;
    }
    float playClip(int o, int u, float pos, float loop, double step) {
        const auto& b = *s.clip[o]; const double len = b.getNumSamples(); double& p = clipPos[o][u];
        if (p < 0) p = pos * len * .999;
        const float x = read(b, p); p += step;
        if (loop > .001f) { const double a = pos * len * .999, z = jmin(len - 1, a + jmax(64.0, loop * len)); if (p >= z) p = a + std::fmod(p - a, jmax(1.0, z - a)); }
        return x;
    }
    float grain(int o, int u, float pos, float size, float spray, double step, double sr) {
        const auto& b = *s.clip[o]; const double secs = .012 + size * size * .5; float& g = ph[o][u]; double& p = clipPos[o][u];
        auto fresh = [&] { return jlimit(0.0, .999, pos + (rng.nextFloat() - .5) * spray * .6) * b.getNumSamples(); };
        if (p < 0) p = fresh();
        const float w = std::sin(MathConstants<float>::pi * g), x = read(b, p + g * secs * sr * step) * w * w;
        g += float(1 / (secs * sr)); if (g >= 1) { g -= 1; p = fresh(); }
        return x * 1.4f;
    } Random rng;
    float ph[4][16] {}, subPh = 0, lfoPh[4] {}, held[4] {}, last[14] {}, other[4] {}, cur = 60, rnd = 0, envVal = 0, vel = 0, bend = 0; int note = 60;
    Voice(const Shared& sh) : s(sh) {}
    bool canPlaySound(SynthesiserSound*) override { return true; }
    void prepare(double sr) { amp.setSampleRate(sr); mod.setSampleRate(sr); for (auto& x : multi) x.prepare(sr); e3.setSampleRate(sr); e4.setSampleRate(sr);  }
    void startNote(int n, float velocity, SynthesiserSound*, int wheel) override {
        note = n; vel = velocity; cur = s.v(GLIDE) > 0 ? s.lastNote : (float) n;
        const_cast<Shared&>(s).lastNote = (float) n; ++const_cast<Shared&>(s).noteStamp; rnd = rng.nextFloat(); envVal = 0; pitchWheelMoved(wheel); subPh = 0;
        for (int i = 0; i < 4; ++i) lfoPh[i] = (int) s.v(LMODE + i) == 2 ? s.freePh[i] : 0.f;
        for (auto& x : held) x = rng.nextFloat() * 2 - 1;
        for (auto& o : ph) for (auto& x : o) x = rng.nextFloat();
        amp.reset(); mod.reset(); for (auto& x : multi) x.reset();
        for (auto& o : clipPos) for (auto& x : o) x = -1;
        e3.reset(); e4.reset(); e3.noteOn(); e4.noteOn(); smp = 0; amp.noteOn(); mod.noteOn();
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
    // semitones above the played note, following another oscillator in ratio mode
    float tuning(int o, int depth) const {
        const int b = oscBase(o), mode = (int) s.v(TMODE + o);
        float steps = std::round(s.mv(b + 4, last));
        if (mode > 0) steps = 12 * std::log2(steps >= 0 ? steps + 1 : 1 / (1 - steps));
        if (mode == 2) {
            steps -= 12 * std::log2(jmax(1.f, s.v(RDEN + o)));
            const int from = (int) s.v(RSRC + o) - 1;
            if (from >= 0 && from != o && depth < 3) steps += tuning(from, depth + 1);
        }
        return steps + s.mv(FINE + o, last) * .01f;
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
            for (int k = 4; k < 14; ++k) s.visSrc[k] = last[k];
            const float gl = s.v(GLIDE);
            cur += (note - cur) * (gl < .001f ? 1.f : 1 - std::exp(-chunk / float(sr * gl * .3)));
            for (int i = 0; i < 4; ++i) {
                const int b = LFO + i * 4;
                const int sh = (int) mv(b);
                const float val = sh == 4 ? held[i] : sh == 5 ? s.curve[i][jlimit(0, 255, int(lfoPh[i] * 256))].load() : shape(sh, lfoPh[i]);
                last[i] = val * mv(b+3);
                m[(int) mv(b+1)] += last[i];
                lfoPh[i] += float(s.rateHz((int) s.v(SYNC + i), mv(b+2)) * chunk / sr);
                if ((int) s.v(LMODE + i) == 1) lfoPh[i] = jmin(lfoPh[i], .9999f);
                s.visPh[i] = lfoPh[i]; s.visSrc[i] = last[i];
                if (lfoPh[i] >= 1) { lfoPh[i] -= std::floor(lfoPh[i]); held[i] = rng.nextFloat() * 2 - 1; }
            }
            auto hz = [](float x) { return 440.f * std::pow(2.f, (x - 69) / 12.f); };
            const float pitch = cur + bend + m[4] * 2;
            struct Osc { const Table* t; float pos, amt, lvl, inc[16], l[16], r[16]; int count, mip, type, kind; } os[4];
            for (int o = 0; o < 4; ++o) {
                const int b = oscBase(o); auto& q = os[o];
                q.t = &s.table(o, (int) mv(b)); q.type = (int) mv(b+1);
                q.pos = jlimit(0.f, 1.f, mv(b+2) + (o < 2 ? m[1+o] : 0.f)); q.amt = jlimit(0.f, 1.f, mv(b+3) + (o < 2 ? m[5+o] : 0.f));
                s.visPos[o] = q.pos; s.visWarp[o] = q.amt;
                q.kind = s.kind(o);
                if (q.kind == 1) { q.t = &s.spec[(size_t) o]; q.type = 0; q.amt = 0; q.pos = jmin(1.f, (s.specAge[o] + start + n) / 512.f); }
                q.count = (int) mv(b+5); q.lvl = mv(b+7) / std::sqrt((float) q.count);
                const float base = pitch + tuning(o, 0);
                q.mip = Table::level(hz(base + .5f) * (q.type == 2 ? 1 + q.amt * 7 : 1.f), sr);
                for (int u = 0; u < q.count; ++u) {
                    const float spread = q.count > 1 ? 2.f * u / (q.count - 1) - 1 : 0;
                    q.inc[u] = float(hz(base + spread * (q.kind == 3 ? 0.f : mv(b+6)) * .5f) / sr);
                    q.l[u] = std::sqrt(.5f * (1 - spread * .8f)); q.r[u] = std::sqrt(.5f * (1 + spread * .8f));
                }
            }
            const double sStep = std::pow(2.0, (pitch - 60 + mv(SSEMI)) / 12.0) * s.sampleSr / sr;
            const float subInc = float(hz(pitch - 12) / sr), vol = jlimit(0.f, 2.f, 1 + m[7]);
            for (int i = 0; i < chunk; ++i, ++n) {
                float bus[4][2] {};
                for (int o = 0; o < 4; ++o) {
                    auto& q = os[o]; float* to = bus[(int) mv(o < 3 ? RA + o : (int) RD)];
                    if (o > 1 && q.lvl < 1.0e-5f) continue;
                    for (int u = 0; u < q.count; ++u) {
                        if (q.kind >= 2) {
                            if (s.clip[o] == nullptr) break;
                            const double step = q.inc[u] * s.clipSr[o] / s.clipRoot[o];
                            const float x = (q.kind == 2 ? playClip(o, u, q.pos, q.amt, step) : grain(o, u, q.pos, q.amt, mv(oscBase(o) + 6), step, sr)) * q.lvl;
                            to[0] += x * q.l[u]; to[1] += x * q.r[u]; if (u == 0) other[o] = x;
                            continue;
                        }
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
                        const float cut = jlimit(20.f, float(sr * .45), base * std::pow(2.f, (cur + bend - 60) / 12 * mv(FKEY + k) + vel * mv(FVEL + k) * 4 + e * mv(k == 0 ? (int) FENV : FE2 + k - 1) * 6 + (k == 0 ? m[3] * 4 : 0.f)));
                        multi[k].set((int) mv(k == 0 ? FTYPE : k == 1 ? F2TYPE : F3TYPE), cut, res, sr, s.drawn[k]);
                        s.visCut[k] = cut; s.visRes[k] = res;
                    }
                }
                const float av = amp.getNextSample();
                if (i == 0) { s.visEnv[0] = av; s.visEnv[1] = e; s.visEnv[2] = last[12]; s.visEnv[3] = last[13]; }
                const float g = av * vel * vol * .35f, fd = mv(FDRIVE);
                if (fd > 0) for (int ch = 0; ch < 2; ++ch) bus[0][ch] = std::tanh(bus[0][ch] * (1 + fd * 8));
                const int o1 = (int) mv(F1OUT), o2 = (int) mv(F2OUT);
                for (int ch = 0; ch < 2; ++ch) {
                    const float a = multi[0].run(ch, bus[0][ch]);
                    bus[o1 == 0 ? 3 : o1][ch] += a;
                    const float b = multi[1].run(ch, bus[1][ch]);
                    bus[o2 == 0 ? 3 : 2][ch] += b;
                    bus[3][ch] += multi[2].run(ch, bus[2][ch]);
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
                AudioParameterFloatAttributes().withStringFromValueFunction([whole](float x, int) { return String(x, whole || std::abs(x) >= 100 ? 0 : std::abs(x) >= 10 ? 1 : 2); })));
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

static float distort(int type, float x, float amount) {
    const float dr = 1 + amount * 12;
    switch (type) {
        case 0: return std::tanh(x * dr) / std::tanh(dr);
        case 1: return jlimit(-1.f, 1.f, x * dr);
        case 2: return std::sin(x * dr * 1.5f);
        case 3: { const float q = std::pow(2.f, 12 - amount * 9); return std::round(x * q) / q; }
        case 4: return x >= 0 ? std::tanh(x * dr) : std::tanh(x * dr * .5f) * .7f;
        default: return x + amount * (std::abs(x) - x);
    }
}

struct BandCut { // low cut and high cut, 12 dB per octave
    float a[2] {}, b[2] {}, c[2] {}, d[2] {};
    float run(int ch, float x, float lc, float hc) {
        a[ch] += lc * (x - a[ch]); float y = x - a[ch]; b[ch] += lc * (y - b[ch]); y -= b[ch];
        c[ch] += hc * (y - c[ch]); d[ch] += hc * (c[ch] - d[ch]); return d[ch];
    }
};
struct Diffuser {
    std::vector<float> buf; size_t p = 0;
    void size(double samples) { buf.assign((size_t) jmax(1.0, samples), 0.f); p = 0; }
    float run(float x, float g) { const float z = buf[p], y = z - g * x; buf[p] = x + g * y; if (++p >= buf.size()) p = 0; return y; }
};
struct DelayRing {
    std::vector<float> buf; int w = 0;
    void size(int n) { buf.assign((size_t) n, 0.f); w = 0; }
    void push(float x) { buf[(size_t) w] = x; if (++w >= (int) buf.size()) w = 0; }
    float read(float back) const {
        const int n = (int) buf.size(); float p = w - 1 - jlimit(0.f, n - 3.f, back); if (p < 0) p += n;
        const int i = (int) p; const float f = p - i; return buf[(size_t) i] * (1 - f) + buf[(size_t) ((i + 1) % n)] * f;
    }
};
// spring tank: a feedback loop through a long chain of stretched all-passes, which delays
// high frequencies more than low ones and gives the chirping "boing" of a real spring
struct Spring {
    static constexpr int stages = 72; float z[stages][16] {}; int k = 5, q = 0; DelayRing line; float lp1 = 0, lp2 = 0, dc = 0;
    void prepare(double sr) { k = jlimit(2, 16, roundToInt(sr / 8600)); line.size(int(sr * .15)); for (auto& r : z) for (auto& x : r) x = 0; lp1 = lp2 = dc = 0; q = 0; }
    float run(float in, float back, float fb, float hc) {
        const float tail = line.read(back); float x = in - fb * tail;
        for (auto& r : z) { const float y = .62f * x + r[q]; r[q] = x - .62f * y; x = y; }
        q = (q + 1) % k;
        lp1 += hc * (x - lp1); lp2 += hc * (lp1 - lp2); dc += .002f * (lp2 - dc); line.push(lp2 - dc);
        return tail;
    }
};
struct Verb {
    double sr = 44100; DelayRing line[8], shift; Diffuser diff[2][4]; Spring spring[4]; float damp[8] {}, clock = 0, head = 0;
    void prepare(double rate) {
        sr = rate; for (auto& l : line) l.size(int(sr * .3)); shift.size(int(sr * .2)); for (auto& x : spring) x.prepare(sr);
        const double ms[4] = { 2.3, 4.1, 6.7, 9.7 };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 4; ++i) diff[c][i].size(sr * ms[i] * (c ? 1.09 : 1) / 1000);
        std::fill(std::begin(damp), std::end(damp), 0.f);
    }
    void run(int type, float& l, float& r, float size, float dampAmount) {
        clock += float(1 / sr); if (clock > 1000) clock = 0;
        const float tau = MathConstants<float>::twoPi, rate = (float) sr;
        if (type == 4) {
            const float hc = 1 - std::exp(-tau * (5200 - 3600 * dampAmount) / rate), fb = .5f + .34f * size, in = (l + r) * .5f; float o[4];
            static const float ms[4] = { 33.1f, 41.7f, 36.4f, 45.9f };
            for (int i = 0; i < 4; ++i) o[i] = spring[i].run(in, (ms[i] * (.7f + .6f * size) + .12f * std::sin(tau * clock * (.31f + i * .17f))) * rate / 1000, fb, hc);
            l = (o[0] + .8f * o[1]) * 1.3f; r = (o[2] + .8f * o[3]) * 1.3f; return;
        }
        static const float ms[8] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 61.7f, 71.9f, 79.3f };
        const float scale = type == 2 ? .3f + size * .5f : .9f + size * 1.8f, t60 = type == 1 ? 1.2f + size * 8 : type == 2 ? .5f + size * 4 : 3 + size * 9;
        const float dc = 1 - std::exp(-tau * (14000 * std::pow(.08f, dampAmount)) / rate), g = type == 2 ? .72f : .6f;
        for (int i = 0; i < 4; ++i) { l = diff[0][i].run(l, g); r = diff[1][i].run(r, g); }
        float up = 0;
        if (type == 3) { // two crossfading heads play the tail an octave higher
            const float win = rate * .08f; head += 1; if (head >= win) head = 0;
            for (int h = 0; h < 2; ++h) { float p = head / win + h * .5f; p -= std::floor(p); const float s = std::sin(MathConstants<float>::pi * p); up += shift.read((1 - p) * win) * s * s; }
        }
        float o[8], sum = 0;
        for (int i = 0; i < 8; ++i) {
            const float len = ms[i] * scale, wob = type == 2 ? 2.f : 7.f;
            o[i] = line[i].read(jmin(295.f, len) * rate / 1000 + wob * (1 + std::sin(tau * clock * (.23f + i * .071f))));
            damp[i] += dc * (o[i] - damp[i]); o[i] = damp[i] * std::pow(.001f, len / 1000 / t60); sum += o[i];
        }
        const float lift = type == 3 ? std::tanh(up) * .3f * (1 - std::pow(.001f, .06f * scale / t60)) : 0.f; // kept small so the tail can never build up
        for (int i = 0; i < 8; ++i) line[i].push((i % 2 ? r : l) * .5f + o[i] - sum * .25f + lift);
        l = (o[0] - o[2] + o[4] - o[6]) * .7f; r = (o[1] - o[3] + o[5] - o[7]) * .7f;
        shift.push((l + r) * .5f);
    }
};

struct Crimson : AudioProcessor {
    Verb verb; BandCut delayCut, verbCut; Diffuser echoDiff[2][3]; double wow = 0; int revPos = 0;
    float echo(int c, float back) const {
        const int n = delay.getNumSamples(); float p = writePos - jlimit(1.f, n - 2.f, back); if (p < 0) p += n;
        const int i = (int) p % n; const float f = p - std::floor(p); return delay.getSample(c, i) * (1 - f) + delay.getSample(c, (i + 1) % n) * f;
    }
    int uiWidth = 0;
    float tone[2] {}, damp[2] {}, eqL[2] {}, eqH[2] {}; std::atomic<float> compIn { -60 };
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
        synth.addSound(new Sound()); builtIn(0); loadDrawn(); loadHarm();
        for (int i = 0; i < 4; ++i) bake(i, getCurve(i));
    }
    void setRoute(int i, int source, float amount) {
        if (s.src[i].load() != source) s.flip[i] = false;
        s.depth[i] = amount; s.src[i] = source;
        String text;
        for (int k = 0; k < NUM; ++k) if (s.src[k] > 0) text << k << "," << s.src[k].load() << "," << s.depth[k].load() << "," << (s.flip[k].load() ? 1 : 0) << ";";
        state.state.setProperty("routes", text, nullptr);
    }
    void setPolarity(int i, bool bipolar) {
        s.flip[i] = Shared::nativeBipolar(s.src[i].load()) != bipolar;
        setRoute(i, s.src[i].load(), s.depth[i].load());
    }
    void loadRoutes() {
        for (auto& x : s.src) x = 0;
        for (auto& item : StringArray::fromTokens(state.state.getProperty("routes").toString(), ";", "")) {
            auto t = StringArray::fromTokens(item, ",", "");
            const int k = t[0].getIntValue();
            if (t.size() >= 3 && k >= 0 && k < NUM) { s.flip[k] = t.size() > 3 && t[3].getIntValue() == 1; s.depth[k] = t[2].getFloatValue(); s.src[k] = t[1].getIntValue(); }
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
        for (int k = 0; k < 3; ++k) {
            auto v = StringArray::fromTokens(state.state.getProperty("drawn" + String(k)).toString(), ",", "");
            for (int i = 0; i < 24; ++i) s.drawn[k][i] = i < v.size() && v[i].isNotEmpty() ? v[i].getFloatValue() : (i < 14 ? .8f : jmax(0.f, .8f - (i - 13) * .12f));
        }
    }
    void saveDrawn(int k) {
        String t; for (auto& x : s.drawn[k]) t << x.load() << ",";
        state.state.setProperty("drawn" + String(k), t, nullptr);
    }
    dsp::FFT sFft { 11 }; std::vector<float> sIn = std::vector<float>(4096), sOut = std::vector<float>(4096), sWork = std::vector<float>(4096);
    const Table* lastT[4] {}; float lastPos[4] {}, lastAmt[4] {}; int lastMode[4] { -1, -1, -1, -1 }; std::vector<float> sVoc = std::vector<float>(4096);
    float lastA2[4] {}, scanPos[4] {}; int lastMode2[4] {}, stamp[4] {};
    void morph(int o, int mode, float a) {
        const int N = Table::N; std::fill(sOut.begin(), sOut.end(), 0.f);
        float smear = 0, loud = 1.0e-4f;
        for (int h = 1; h < N / 2; ++h) loud = jmax(loud, std::abs(sIn[(size_t) h * 2]) + std::abs(sIn[(size_t) h * 2 + 1]));
        if (mode == 12) {
            const int q = o == 0 ? 1 : 0; std::fill(sVoc.begin(), sVoc.end(), 0.f);
            for (int i = 0; i < N; ++i) sVoc[(size_t) i] = s.table(q).get(s.visPos[q], 0, float(i) / N);
            sFft.performRealOnlyForwardTransform(sVoc.data());
        }
        for (int h = 1; h < N / 2; ++h) {
            float re = sIn[(size_t) h * 2], im = sIn[(size_t) h * 2 + 1], g = 1; int to = h;
            const float oct = std::log2((float) h);
            if (mode == 0) to = 1 + roundToInt((h - 1) * (1 + a * 3));
            if (mode == 1) to = h + roundToInt(a * 32);
            if (mode == 2) { const float mag = std::sqrt(re * re + im * im), k = a * .97f; smear = smear * k + mag * (1 - k); g = (smear + mag * (1 - a)) / jmax(1.0e-4f, mag); if (mag < 1.0e-4f) { re = 0; im = -smear; g = 1; } }
            if (mode == 3) g = jlimit(0.f, 1.f, (1 - a) * 10 + 1 - oct);
            if (mode == 4) g = jlimit(0.f, 1.f, oct - a * 9 + 1);
            if (mode == 5) g = h % 2 == 0 ? 1 - a : 1;
            if (mode == 6) { const float d = oct - a * 7; g = .1f + 2 * std::exp(-d * d * 2); }
            if (mode == 7) { const float w = a * oct * oct * 3, c = std::cos(w), n = std::sin(w), r = re; re = r * c - im * n; im = r * n + im * c; }
            if (mode == 8) { const float r = std::sin(h * 127.1f) * 43758.5f; g = 1 - a + a * 2 * (r - std::floor(r)); }
            if (mode == 9) g = 1 - a * (.5f - .5f * std::cos(MathConstants<float>::twoPi * h / (2 + a * 14)));
            if (mode == 10) g = std::abs(re) + std::abs(im) > loud * a * a ? 1.f : 0.f;
            if (mode == 11) { const int top = 4 + int(a * 60); if (h <= top) to = top + 1 - h; }
            if (mode == 12) g = 1 - a + a * (std::abs(sVoc[(size_t) h * 2]) + std::abs(sVoc[(size_t) h * 2 + 1])) / 150;
            if (to < N / 2) { sOut[(size_t) to * 2] += re * g; sOut[(size_t) to * 2 + 1] += im * g; }
        }
    }
    void loadHarm() {
        for (int o = 0; o < 4; ++o) {
            auto v = StringArray::fromTokens(state.state.getProperty(slot("harm", o)).toString(), ",", "");
            for (int i = 0; i < 32; ++i) s.harm[o][i] = i < v.size() && v[i].isNotEmpty() ? v[i].getFloatValue() : .8f;
            s.harmDirty[o] = true;
        }
    }
    void saveHarm(int o) { String t; for (auto& x : s.harm[o]) t << x.load() << ","; state.state.setProperty(slot("harm", o), t, nullptr); }
    void spectral(int o) {
        if (s.specAge[o] < 512) return;
        const Table& t = s.spectralSource(o); float src[14]; for (int k = 0; k < 14; ++k) src[k] = s.visSrc[k];
        const float a = s.visWarp[o], a2 = s.mv(SA2 + o, src), scan = s.mv(SSC + o, src), noise = s.mv(SNO + o, src);
        const int mode = (int) s.mv(o == 3 ? (int) OD + 1 : SPM + o, src), mode2 = (int) s.mv(SM2 + o, src);
        if (stamp[o] != s.noteStamp) { stamp[o] = s.noteStamp; scanPos[o] = 0; }
        scanPos[o] += scan * scan * scan * 2 * float(jmin(s.specAge[o], 4096) / getSampleRate());
        float pos = std::fmod(std::abs(s.visPos[o] + scanPos[o]), 2.f); if (pos > 1) pos = 2 - pos;
        const bool dirty = s.harmDirty[o].exchange(false) || noise > 0 || a2 != lastA2[o] || mode2 != lastMode2[o] || (a2 > .001f && mode2 == 12);
        lastA2[o] = a2; lastMode2[o] = mode2;
        if (&t == lastT[o] && pos == lastPos[o] && a == lastAmt[o] && mode == lastMode[o] && mode != 12 && ! dirty) return;
        lastT[o] = &t; lastPos[o] = pos; lastAmt[o] = a; lastMode[o] = mode;
        const int N = Table::N;
        std::fill(sIn.begin(), sIn.end(), 0.f);
        for (int i = 0; i < N; ++i) sIn[(size_t) i] = t.get(pos, 0, float(i) / N);
        sFft.performRealOnlyForwardTransform(sIn.data());
        morph(o, mode, a);
        if (a2 > .001f) { std::swap(sIn, sOut); morph(o, mode2, a2); }
        for (int h = 1; h < N / 2; ++h) {
            const float at = jmin(30.999f, std::log2((float) h) * 3.2f), m = at - std::floor(at); const int i = (int) at;
            const float g = bandGain(s.harm[o][i].load() * (1 - m) + s.harm[o][i + 1].load() * m);
            const float turn = noise > 0 ? (rng.nextFloat() * 2 - 1) * MathConstants<float>::pi * noise * jmin(1.f, .25f + h * .04f) : 0.f, c = std::cos(turn), n = std::sin(turn);
            const float re = sOut[(size_t) h * 2], im = sOut[(size_t) h * 2 + 1];
            sOut[(size_t) h * 2] = (re * c - im * n) * g; sOut[(size_t) h * 2 + 1] = (re * n + im * c) * g;
        }
        float peak = .5f;
        for (int l = 0; l < Table::L; ++l) {
            std::copy(sOut.begin(), sOut.end(), sWork.begin());
            for (int h = (1024 >> l) + 1; h <= N / 2; ++h) sWork[(size_t) h * 2] = sWork[(size_t) h * 2 + 1] = 0;
            sFft.performRealOnlyInverseTransform(sWork.data());
            if (l == 0) for (int i = 0; i < N; ++i) peak = jmax(peak, std::abs(sWork[(size_t) i]));
            std::copy_n(s.spec[(size_t) o].at(1, l), N + 1, s.spec[(size_t) o].at(0, l));
            for (int i = 0; i <= N; ++i) s.spec[(size_t) o].at(1, l)[i] = sWork[(size_t) (i % N)] / peak;
        }
        s.specAge[o] = 0;
    }
    static String slot(const char* name, int o) { return String(name) + String::charToString((juce_wchar) ('A' + o)); }
    void setEdited(int o, const std::vector<float>& d) { // 8 frames of 256 points
        std::vector<float> raw((size_t) 8 * Table::N);
        for (int f = 0; f < 8; ++f) for (int i = 0; i < Table::N; ++i) {
            const int a = f * 256 + i / 8, b = f * 256 + (i / 8 + 1) % 256; const float m = (i % 8) / 8.f;
            raw[(size_t) (f * Table::N + i)] = d[(size_t) a] * (1 - m) + d[(size_t) b] * m;
        }
        auto t = std::make_shared<const Table>(raw);
        { const ScopedLock lock(getCallbackLock()); s.user[o] = t; }
        state.state.removeProperty(slot("user", o), nullptr);
        state.state.setProperty(slot("edit", o), MemoryBlock(d.data(), d.size() * sizeof(float)).toBase64Encoding(), nullptr);
    }
    void loadEdited() {
        for (int o = 0; o < 4; ++o) {
            const String text = state.state.getProperty(slot("edit", o)).toString(); MemoryBlock m;
            if (text.isEmpty() || ! m.fromBase64Encoding(text) || m.getSize() != 2048 * sizeof(float)) continue;
            std::vector<float> d(2048); std::memcpy(d.data(), m.getData(), m.getSize()); setEdited(o, d);
        }
    }
    void loadClip(int o, const File& file) {
        AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> in(fm.createReaderFor(file));
        if (in == nullptr || in->lengthInSamples < 64) return;
        const double sr = in->sampleRate; const int len = (int) jmin<int64>(in->lengthInSamples, int64(sr * 30));
        auto b = std::make_shared<AudioBuffer<float>>(1, len); in->read(b.get(), 0, len, 0, true, false);
        auto at = [&](int i) { return i >= 0 && i < len ? b->getSample(0, i) : 0.f; };
        // find the pitch, or assume middle C when there isn't a clear one
        float root = 261.63f, best = .8f; const int mid = jmax(0, len / 3 - 2048);
        for (int lag = int(sr / 1000); lag < int(sr / 50); ++lag) {
            float xy = 0, xx = 1.0e-6f, yy = 1.0e-6f;
            for (int i = 0; i < 3000; i += 2) { const float x = at(mid + i), y = at(mid + i + lag); xy += x * y; xx += x * x; yy += y * y; }
            const float c = xy / std::sqrt(xx * yy); if (c > best + .02f) { best = c; root = float(sr / lag); }
        }
        const int N = Table::N, W = 8192, frames = 64; dsp::FFT f13(13); std::vector<float> raw((size_t) (N * frames)), w((size_t) W * 2), sine((size_t) N);
        for (int i = 0; i < N; ++i) sine[(size_t) i] = std::sin(MathConstants<float>::twoPi * i / N);
        for (int f = 0; f < frames; ++f) {
            std::fill(w.begin(), w.end(), 0.f); const int from = int(jmax(0, len - W) * (f / float(frames - 1)));
            for (int i = 0; i < W; ++i) w[(size_t) i] = at(from + i) * (.5f - .5f * std::cos(MathConstants<float>::twoPi * i / W));
            f13.performFrequencyOnlyForwardTransform(w.data());
            for (int h = 1; h <= 512; ++h) {
                const int bin = int(h * root * W / sr + .5); if (bin + 1 >= W / 2) break;
                const float mag = jmax(w[(size_t) bin - 1], w[(size_t) bin], w[(size_t) bin + 1]); if (mag < .05f) continue;
                for (int i = 0; i < N; ++i) raw[(size_t) (f * N + i)] += mag * sine[(size_t) ((i * h + h * h * 37) & (N - 1))];
            }
        }
        auto t = std::make_shared<const Table>(raw);
        { const ScopedLock lock(getCallbackLock()); s.clip[o] = b; s.clipTable[o] = t; s.clipSr[o] = sr; s.clipRoot[o] = root; }
        state.state.setProperty(slot("clip", o), file.getFullPathName(), nullptr);
    }
    void initPatch() {
        for (auto* q : s.param) q->setValueNotifyingHost(q->getDefaultValue());
        auto set = [this](int i, float v) { auto* q = s.param[(size_t) i]; q->setValueNotifyingHost(q->convertTo0to1(v)); };
        set(OSC + 5, 1); set(CUT, 20000); set(RES, 0); set(FENV, 0); set(VERB, 0);
        for (auto& x : s.src) x = 0;
        for (auto id : { "routes", "drawn0", "drawn1", "drawn2", "userA", "userB", "userC", "userD", "clipA", "clipB", "clipC", "clipD", "harmA", "harmB", "harmC", "harmD", "editA", "editB", "editC", "editD", "sample", "curve0", "curve1", "curve2", "curve3" })
            state.state.removeProperty(id, nullptr);
        for (int i = 0; i < 4; ++i) bake(i, getCurve(i));
        loadHarm(); loadDrawn();
        const ScopedLock lock(getCallbackLock());
        for (auto& t : s.user) t = nullptr;
        s.sample = nullptr;
        for (int o = 0; o < 4; ++o) { s.clip[o] = nullptr; s.clipTable[o] = nullptr; }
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
    static File library() { auto f = File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("Crimson").getChildFile("Wavetables"); f.createDirectory(); return f; }
    static std::shared_ptr<const Table> readTable(const File& file) {
        AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> in(fm.createReaderFor(file));
        if (in == nullptr || in->lengthInSamples < 2) return nullptr;
        const int len = (int) jmin<int64>(in->lengthInSamples, 256 * Table::N);
        AudioBuffer<float> b(1, len); in->read(&b, 0, len, 0, true, false);
        std::vector<float> raw((size_t) jmax(1, len / Table::N) * Table::N);
        for (size_t i = 0; i < raw.size(); ++i) raw[i] = b.getSample(0, len >= Table::N ? (int) i : (int) (i * (size_t) len / Table::N));
        return std::make_shared<const Table>(raw);
    }
    bool loadTable(int o, const File& file) {
        auto t = readTable(file); if (t == nullptr) return false;
        { const ScopedLock lock(getCallbackLock()); s.user[o] = t; }
        state.state.setProperty(slot("user", o), file.getFullPathName(), nullptr);
        state.state.removeProperty(slot("edit", o), nullptr);
        return true;
    }
    void prepareToPlay(double sr, int block) override {
        synth.setCurrentPlaybackSampleRate(sr); reverb.setSampleRate(sr);
        chorus.prepare({ sr, (uint32) block, 2 }); phaser.prepare({ sr, (uint32) block, 2 }); comp.prepare({ sr, (uint32) block, 2 }); flanger.prepare({ sr, (uint32) block, 2 });
        flanger.setCentreDelay(1.5f); flanger.setFeedback(.7f); flanger.setRate(.3f); flanger.setDepth(.5f);
        for (int i = 0; i < synth.getNumVoices(); ++i) static_cast<Voice*>(synth.getVoice(i))->prepare(sr);
        delay.setSize(2, int(sr * 2)); delay.clear(); writePos = 0; verb.prepare(sr);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 3; ++i) echoDiff[c][i].size(sr * (7.1 + i * 6.3 + c * 1.7) / 1000);
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override { return b.getMainOutputChannelSet() == AudioChannelSet::stereo(); }
    void processBlock(AudioBuffer<float>& buf, MidiBuffer& midi) override {
        ScopedNoDenormals nd; buf.clear();
        keys.processNextMidiBuffer(midi, 0, buf.getNumSamples(), true);
        if (auto* head = getPlayHead()) if (auto info = head->getPosition()) if (auto t = info->getBpm()) s.bpm = (float) *t;
        for (int o = 0; o < 4; ++o) if (s.kind(o) == 1) spectral(o);
        arpeggiate(midi, buf.getNumSamples());
        synth.renderNextBlock(buf, midi, 0, buf.getNumSamples());
        for (auto& age : s.specAge) age = jmin(age + buf.getNumSamples(), 1 << 20);
        float lv[14] {};
        for (int k = 0; k < 4; ++k) lv[4 + k] = s.v(MACRO + k);
        for (int i = 0; i < 4; ++i) {
            const int o = LFO + i * 4, sh = (int) s.v(o);
            const float val = sh == 4 ? gHeld[i] : sh == 5 ? s.curve[i][jlimit(0, 255, int(gPh[i] * 256))].load() : shape(sh, gPh[i]);
            lv[i] = val * s.v(o + 3);
            gPh[i] += float(s.rateHz((int) s.v(SYNC + i), s.v(o + 2)) * buf.getNumSamples() / getSampleRate());
            if (gPh[i] >= 1) { gPh[i] -= std::floor(gPh[i]); gHeld[i] = rng.nextFloat() * 2 - 1; }
            s.freePh[i] = gPh[i];
        }
        auto fx = [&](int i) { return s.mv(i, lv); };
        for (int k = 0; k < 14; ++k) s.visFx[k] = lv[k];
        bool playing = false;
        for (int i = 0; i < synth.getNumVoices(); ++i) playing = playing || synth.getVoice(i)->isVoiceActive();
        if (! playing) {
            for (int k = 0; k < 14; ++k) s.visSrc[k] = lv[k];
            float c = 0; for (int i = 0; i < 4; ++i) { if ((int) s.v(LFO + i * 4 + 1) == 3) c += lv[i]; s.visPh[i] = gPh[i]; s.visEnv[i] = 0; }
            s.visCut[0] = jlimit(20.f, 20000.f, fx(CUT) * std::pow(2.f, c * 4)); s.visRes[0] = fx(RES);
            s.visCut[1] = fx(F2CUT); s.visRes[1] = fx(F2RES); s.visCut[2] = fx(F3CUT); s.visRes[2] = fx(F3RES);
        }
        if (! playing) for (int o = 0; o < 4; ++o) {
            float p = fx(oscBase(o) + 2), w = fx(oscBase(o) + 3);
            for (int i = 0; i < 4; ++i) {
                const int dest = (int) s.v(LFO + i * 4 + 1);
                if (o < 2 && dest == 1 + o) p += lv[i];
                if (o < 2 && dest == 5 + o) w += lv[i];
            }
            s.visPos[o] = jlimit(0.f, 1.f, p); s.visWarp[o] = jlimit(0.f, 1.f, w);
        }
        const float amount = fx(DRIVE), xm = fx(XMIX), mix = fx(DMIX), fb = fx(DFB), sr = (float) getSampleRate();
        auto pole = [sr](float hz) { return 1 - std::exp(-MathConstants<float>::twoPi * hz / sr); };
        const float tc = pole(fx(XTONE)), dc = pole(fx(DDAMP));
        const int dt = (int) fx(DTYPE), div = (int) fx(DSYNC), size = delay.getNumSamples();
        const int dm = (int) fx(DMODE); const float dlc = pole(fx(DLO)), dhc = pole(fx(DHI)), warm = pole(3200);
        const float secs = div > 0 ? 1 / s.rateHz(div, 1) : fx(DTIME);
        const int time = jlimit(1, size - 1, int(secs * sr));
        const int revLen = jlimit(64, size / 2 - 4, time);
        for (int i = 0; i < buf.getNumSamples(); ++i) {
            float x[2], d[2], send[2];
            wow += 1 / (double) sr; if (wow > 100) wow = 0; revPos = (revPos + 1) % revLen;
            const float drift = dm == 2 ? sr * (.0011f * (1 + (float) std::sin(wow * 3.9)) + .00011f * (float) std::sin(wow * 39)) : dm == 3 ? sr * .0004f * (1 + (float) std::sin(wow * 5)) : 0.f;
            for (int c = 0; c < 2; ++c) {
                x[c] = buf.getSample(c, i);
                if (amount > .001f) { tone[c] += tc * (distort(dt, x[c], amount) - tone[c]); x[c] += xm * (tone[c] - x[c]); }
                send[c] = delayCut.run(c, x[c], dlc, dhc);
                float e = 0;
                if (dm == 4) for (int h = 0; h < 2; ++h) {
                    const float p = std::fmod(revPos / (float) revLen + h * .5f, 1.f), w = std::sin(MathConstants<float>::pi * p); e += echo(c, 1 + 2 * p * revLen) * w * w;
                }
                else e = echo(c, time + drift);
                if (dm == 5) for (auto& f : echoDiff[c]) e = f.run(e, .6f);
                damp[c] += (dm == 3 ? jmin(dc, warm) : dc) * (e - damp[c]);
                d[c] = dm == 2 || dm == 3 ? std::tanh(damp[c] * 1.4f) / 1.4f : damp[c];
            }
            for (int c = 0; c < 2; ++c) {
                delay.setSample(c, writePos, dm == 1 ? (c == 0 ? (send[0] + send[1]) * .5f : 0.f) + d[1 - c] * fb : send[c] + d[c] * fb);
                buf.setSample(c, i, x[c] + d[c] * mix);
            }
            writePos = (writePos + 1) % size;
        }
        chorus.setRate(fx(CRATE)); chorus.setDepth(fx(CDEPTH)); chorus.setFeedback(fx(CFB));
        flanger.setRate(fx(FRATE)); flanger.setDepth(fx(FDEPTH)); flanger.setFeedback(fx(FFB));
        phaser.setRate(fx(PRATE)); phaser.setDepth(fx(PDEPTH)); phaser.setFeedback(fx(PFB)); phaser.setCentreFrequency(fx(PFREQ));
        chorus.setMix(fx(CHORUS) * .5f);
        dsp::AudioBlock<float> block(buf); dsp::ProcessContextReplacing<float> ctx(block);
        chorus.process(ctx);
        flanger.setMix(fx(FLANGE) * .5f); flanger.process(ctx);
        phaser.setMix(fx(PHASER) * .5f); phaser.process(ctx);
        const float cm = fx(COMP);
        compIn = Decibels::gainToDecibels(buf.getMagnitude(0, buf.getNumSamples()), -60.f);
        comp.setThreshold(-30 * cm); comp.setRatio(cm > .001f ? fx(CRATIO) : 1.f); comp.setAttack(fx(CATK)); comp.setRelease(fx(CREL));
        comp.process(ctx); buf.applyGain(1 + cm);
        Reverb::Parameters rp; rp.wetLevel = fx(VERB) * .5f; rp.dryLevel = 0;
        rp.roomSize = fx(VSIZE); rp.damping = fx(VDAMP); rp.width = fx(VWIDTH);
        reverb.setParameters(rp);
        const int vt = (int) fx(VTYPE); const float vlc = pole(fx(VLO)), vhc = pole(fx(VHI)), vm = fx(VERB), vs = fx(VSIZE), vd = fx(VDAMP), vw = fx(VWIDTH);
        for (int i = 0; i < buf.getNumSamples(); ++i) {
            const float dl = buf.getSample(0, i), dr = buf.getSample(1, i); float l = verbCut.run(0, dl, vlc, vhc), r = verbCut.run(1, dr, vlc, vhc);
            if (vt == 0) reverb.processStereo(&l, &r, 1);
            else {
                verb.run(vt, l, r, vs, vd); const float mid = (l + r) * .5f, side = (l - r) * .5f * vw;
                l = (mid + side) * vm * 1.6f; r = (mid - side) * vm * 1.6f;
            }
            buf.setSample(0, i, dl * 1.6f + l); buf.setSample(1, i, dr * 1.6f + r);
        }
        const float lo = Decibels::decibelsToGain(fx(EQLO)) - 1, hi = Decibels::decibelsToGain(fx(EQHI)) - 1, wide = fx(SWIDTH);
        const float lc = pole(250), hc = pole(4000);
        for (int i = 0; i < buf.getNumSamples(); ++i) {
            float y[2];
            for (int c = 0; c < 2; ++c) {
                const float x = buf.getSample(c, i);
                eqL[c] += lc * (x - eqL[c]); eqH[c] += hc * (x - eqH[c]);
                y[c] = x + lo * eqL[c] + hi * (x - eqH[c]);
            }
            const float mid = (y[0] + y[1]) * .5f, side = (y[0] - y[1]) * .5f * wide;
            buf.setSample(0, i, mid + side); buf.setSample(1, i, mid - side);
        }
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
        loadEdited();
        loadHarm();
        for (int o = 0; o < 4; ++o) { const String path = state.state.getProperty(slot("clip", o)).toString(); if (path.isNotEmpty()) loadClip(o, File(path)); }
        for (int o = 0; o < 4; ++o) {
            const String path = state.state.getProperty(slot("user", o)).toString();
            if (path.isNotEmpty()) loadTable(o, File(path));
        }
    }
};

static const Colour red(0xff2f8cff), white(0xffffffff), paper(0xff080a0f), pale(0xff2a3342), ink(0xffeef4ff), grey(0xff8a97ab), card(0xff131824), cyan(0xff45e0ff);
static void glow(Graphics& g, const Path& p, float w = 2) {
    const auto round = [](float x) { return PathStrokeType(x, PathStrokeType::curved, PathStrokeType::rounded); };
    g.setColour(red.withAlpha(.07f)); g.strokePath(p, round(w * 6));
    g.setColour(red.withAlpha(.14f)); g.strokePath(p, round(w * 3.5f));
    g.setColour(red.withAlpha(.35f)); g.strokePath(p, round(w * 2));
    const auto b = p.getBounds();
    g.setGradientFill(ColourGradient(red, b.getX(), b.getBottom(), cyan, b.getRight(), b.getY(), false)); g.strokePath(p, round(w));
}
static void under(Graphics& g, Path p, float x0, float x1, float top, float base) {
    p.lineTo(x1, base); p.lineTo(x0, base); p.closeSubPath();
    g.setGradientFill(ColourGradient(red.withAlpha(.32f), 0, top, red.withAlpha(0.f), 0, base, false)); g.fillPath(p);
}
static void dot(Graphics& g, float x, float y, float r) {
    g.setColour(cyan.withAlpha(.12f)); g.fillEllipse(x - r * 3, y - r * 3, r * 6, r * 6);
    g.setColour(cyan.withAlpha(.3f)); g.fillEllipse(x - r * 1.8f, y - r * 1.8f, r * 3.6f, r * 3.6f);
    g.setColour(white); g.fillEllipse(x - r, y - r, r * 2, r * 2);
}

static const Identifier hovId("hov"), posId("pos"), flashId("flash");
static float prop(const Component& c, const Identifier& id) { return (float) (double) c.getProperties().getWithDefault(id, 0.0); }
static void appear(Component& c) { Desktop::getInstance().getAnimator().fadeIn(&c, 170); }
static void animate(Component& parent) { // eases hover, knob position and drop flashes for every control
    for (auto* c : parent.getChildren()) {
        if (! c->isVisible()) continue;
        auto* slider = dynamic_cast<Slider*>(c);
        if (slider != nullptr || dynamic_cast<Button*>(c) != nullptr || dynamic_cast<ComboBox*>(c) != nullptr) {
            const float h = prop(*c, hovId), target = c->isEnabled() && (c->isMouseOver(true) || c->isMouseButtonDown(true)) ? 1.f : 0.f;
            c->getProperties().set(hovId, h + (target - h) * .3f);
            if (slider != nullptr) for (auto* child : slider->getChildren()) if (dynamic_cast<Label*>(child) != nullptr) child->setAlpha(.5f + .5f * prop(*c, hovId));
            const float f = prop(*c, flashId); if (f > 0) c->getProperties().set(flashId, f < .02f ? 0.f : f * .87f);
            if (slider != nullptr) {
                const float want = (float) slider->valueToProportionOfLength(slider->getValue()), now = prop(*c, posId);
                c->getProperties().set(posId, ! c->getProperties().contains(posId) || slider->isMouseButtonDown(true) || std::abs(want - now) < .002f ? want : now + (want - now) * .38f);
            }
        }
        else animate(*c);
    }
}

struct Flat : LookAndFeel_V4 {
    Flat() {
        setColour(Label::textColourId, grey); setColour(TextEditor::textColourId, ink);
        setColour(Slider::textBoxTextColourId, ink); setColour(Slider::textBoxBackgroundColourId, Colours::transparentWhite);
        setColour(Slider::textBoxOutlineColourId, Colours::transparentWhite);
        setColour(ComboBox::backgroundColourId, paper); setColour(ComboBox::textColourId, ink);
        setColour(ComboBox::outlineColourId, pale); setColour(ComboBox::arrowColourId, red);
        setColour(PopupMenu::backgroundColourId, card); setColour(PopupMenu::textColourId, ink);
        setColour(PopupMenu::highlightedBackgroundColourId, red); setColour(PopupMenu::highlightedTextColourId, white);
        setColour(TooltipWindow::backgroundColourId, Colour(0xff0b0f18)); setColour(TooltipWindow::textColourId, ink); setColour(TooltipWindow::outlineColourId, red.withAlpha(.5f));
        setColour(TextButton::buttonColourId, paper); setColour(TextButton::textColourOffId, red);
    }
    void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& sl) override {
        if (sl.getProperties().contains(posId)) pos = prop(sl, posId);
        const float hv = prop(sl, hovId);
        const float r = jmin(w, h) * .5f - 5, cx = x + w * .5f, cy = y + h * .5f, a = a0 + pos * (a1 - a0), in = r - 5;
        Path back, value;
        back.addCentredArc(cx, cy, r, r, 0, a0, a1, true); value.addCentredArc(cx, cy, r, r, 0, a0, a, true);
        g.setColour(pale); g.strokePath(back, PathStrokeType(2.5f, PathStrokeType::curved, PathStrokeType::rounded));
        if (hv > .01f) {
            g.setGradientFill(ColourGradient(red.withAlpha(.28f * hv), cx, cy, red.withAlpha(0.f), cx, cy + r * 1.35f, true));
            g.fillEllipse(cx - r * 1.35f, cy - r * 1.35f, r * 2.7f, r * 2.7f);
        }
        if (pos > .002f) glow(g, value, 2.4f + hv * .7f);
        g.setGradientFill(ColourGradient(Colour(0xff2b3548).brighter(hv * .25f), cx, cy - in, Colour(0xff121722), cx, cy + in, false));
        g.fillEllipse(cx - in, cy - in, in * 2, in * 2);
        g.setColour(white.withAlpha(.08f)); g.drawEllipse(cx - in, cy - in, in * 2, in * 2, 1);
        g.setColour(white);
        g.drawLine(cx + std::sin(a) * in * .4f, cy - std::cos(a) * in * .4f, cx + std::sin(a) * (in - 2), cy - std::cos(a) * (in - 2), 2);
    }
    void drawComboBox(Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box) override {
        const float hv = prop(box, hovId); const auto r = Rectangle<float>((float) w, (float) h).reduced(.5f);
        g.setGradientFill(ColourGradient(Colour(0xff1b2230).brighter(hv * .12f), 0, 0, Colour(0xff10151f), 0, (float) h, false)); g.fillRoundedRectangle(r, 6);
        g.setColour(box.findColour(ComboBox::outlineColourId).interpolatedWith(red, hv * .75f)); g.drawRoundedRectangle(r, 6, 1);
        Path p; const float x = w - 12.f, y = h * .5f + hv;
        p.startNewSubPath(x - 3.5f, y - 1.8f); p.lineTo(x, y + 1.8f); p.lineTo(x + 3.5f, y - 1.8f);
        g.setColour(red.interpolatedWith(cyan, hv)); g.strokePath(p, PathStrokeType(1.5f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    Font getComboBoxFont(ComboBox&) override { return Font(FontOptions(13.f)); }
    Font getTextButtonFont(TextButton&, int h) override { return Font(FontOptions(jmin(12.f, h * .62f), Font::bold)); }
    Font getPopupMenuFont() override { return Font(FontOptions(14.f)); }
    void drawPopupMenuBackground(Graphics& g, int w, int h) override {
        g.fillAll(Colour(0xff10151f)); g.setColour(red.withAlpha(.5f)); g.drawRect(0, 0, w, h, 1);
    }
    void drawButtonBackground(Graphics& g, Button& b, const Colour& c, bool, bool down) override {
        const float hv = prop(b, hovId); if (c.isTransparent()) { if (hv > .01f) { g.setColour(white.withAlpha(hv * .07f)); g.fillRoundedRectangle(b.getLocalBounds().toFloat(), 6); } return; }
        const auto r = b.getLocalBounds().toFloat().reduced(down ? 1.5f : .5f); const bool lit = c == red;
        const Colour base = lit ? red : Colour(0xff1c2433);
        g.setGradientFill(ColourGradient(base.brighter(.12f + hv * .2f), 0, 0, base.darker(lit ? .15f : .3f), 0, r.getBottom(), false)); g.fillRoundedRectangle(r, 5);
        g.setColour((lit ? cyan : pale).interpolatedWith(cyan, hv).withAlpha(lit ? .6f : .5f + hv * .5f)); g.drawRoundedRectangle(r, 5, 1);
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
    void open(int i) { lfo = i; n = proc.getCurve(i); appear(*this); toFront(false); repaint(); }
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
        glow(g, path, 2.5f); g.setColour(white);
        for (auto& p : n) g.fillEllipse(Rectangle<float>(11, 11).withCentre(screen(p.x, p.y)));
    }
};

static void stack(Graphics& g, const Table& t, Rectangle<float> r, int layers) {
    for (int k = 0; k < layers; ++k) {
        const float z = layers > 1 ? k / float(layers - 1) : 0.f, w = r.getWidth() * (layers > 1 ? .8f : 1.f), h = r.getHeight() * (layers > 1 ? .22f : .45f);
        const float x0 = r.getX() + z * (r.getWidth() - w), y0 = layers > 1 ? r.getBottom() - h - z * (r.getHeight() - 2 * h) : r.getCentreY();
        Path p;
        for (int i = 0; i <= 120; ++i) { const float y = y0 - t.get(z, 2, i / 121.f) * h, x = x0 + w * i / 120.f; if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y); }
        g.setColour(red.interpolatedWith(cyan, z).withAlpha(layers > 1 ? .35f + .5f * z : 1.f)); g.strokePath(p, PathStrokeType(1.4f));
    }
}
struct Overlay : Component {
    Crimson& proc; int osc = 0; TextButton close { "Close" };
    Overlay(Crimson& c) : proc(c) { addAndMakeVisible(close); close.onClick = [this] { setVisible(false); }; }
    void pick(int i) { param()->setValueNotifyingHost(param()->convertTo0to1((float) i)); }
    void show(int o) { osc = o; appear(*this); toFront(false); repaint(); }
    RangedAudioParameter* param() const { return proc.s.param[(size_t) oscBase(osc)]; }
    void frame(Graphics& g, const String& title) {
        g.setColour(Colour(0xf60c111b)); g.fillRoundedRectangle(getLocalBounds().toFloat(), 12);
        g.setColour(red.withAlpha(.6f)); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 12, 1.5f);
        g.setColour(white); g.setFont(Font(FontOptions(17.f, Font::bold)));
        g.drawText(title + (osc == 3 ? String("Spectral") : "Oscillator " + String::charToString((juce_wchar) ('A' + osc))), 22, 14, 400, 26, Justification::centredLeft);
    }
};
struct Browser : Overlay {
    struct Item { String name; int index; File file; };
    TextButton importer { "Import" }, edit { "Edit table" }, folder { "Open folder" }, tab[3]; int bank = 0, hover = -1, scroll = 0;
    std::vector<Item> items; std::map<String, std::shared_ptr<const Table>> cache;
    std::function<void(int)> onEdit; std::unique_ptr<FileChooser> chooser;
    Browser(Crimson& c) : Overlay(c) {
        const char* titles[3] = { "Simple Shapes", "Complex Tables", "User" };
        for (int i = 0; i < 3; ++i) { tab[i].setButtonText(titles[i]); addAndMakeVisible(tab[i]); tab[i].onClick = [this, i] { setBank(i); }; }
        addAndMakeVisible(edit); addChildComponent(importer); addChildComponent(folder);
        edit.onClick = [this] { setVisible(false); onEdit(osc); };
        folder.onClick = [] { Crimson::library().revealToUser(); };
        importer.onClick = [this] {
            chooser = std::make_unique<FileChooser>("Import wavetables", File(), "*.wav;*.aif;*.aiff");
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems, [this](const FileChooser& fc) {
                for (auto& f : fc.getResults()) {
                    const File to = Crimson::library().getChildFile(f.getFileName());
                    if (f != to && Crimson::readTable(f) != nullptr) { f.copyFileTo(to); cache.erase(to.getFullPathName()); }
                }
                setBank(2);
            });
        };
    }
    void open(int o) { osc = o; const int c = current(); setBank(c == 25 ? 2 : c > 25 ? 1 : 0); show(o); }
    void setBank(int b) {
        bank = b; hover = -1; scroll = 0; items.clear(); const auto& names = defs()[0].choices;
        if (b == 0) for (int i = 0; i < 25; ++i) items.push_back({ names[i], i, {} });
        if (b == 1) for (int i = 26; i < 56; ++i) items.push_back({ names[i], i, {} });
        if (b == 2) {
            if (proc.state.state.hasProperty(Crimson::slot("edit", osc))) items.push_back({ "Drawn table", 25, {} });
            auto files = Crimson::library().findChildFiles(File::findFiles, false, "*.wav;*.aif;*.aiff"); files.sort();
            for (auto& f : files) items.push_back({ f.getFileNameWithoutExtension(), 25, f });
        }
        importer.setVisible(b == 2); folder.setVisible(b == 2);
        for (int i = 0; i < 3; ++i) { tab[i].setColour(TextButton::buttonColourId, i == b ? red : paper); tab[i].setColour(TextButton::textColourOffId, i == b ? white : grey); }
        repaint();
    }
    const Table* tableFor(const Item& it) {
        if (it.file == File()) return &proc.s.table(osc, it.index);
        auto& t = cache[it.file.getFullPathName()]; if (t == nullptr) t = Crimson::readTable(it.file);
        return t.get();
    }
    void resized() override {
        close.setBounds(getWidth() - 86, 15, 66, 24); edit.setBounds(getWidth() - 184, 15, 90, 24);
        for (int i = 0; i < 3; ++i) tab[i].setBounds(18 + i * 126, 52, 120, 26);
        importer.setBounds(getWidth() - 282, 15, 90, 24); folder.setBounds(getWidth() - 380, 15, 90, 24);
    }
    Rectangle<int> cell(int i) const { const int k = i - scroll * 2; return { 18 + k % 2 * 188, 90 + k / 2 * 33, 182, 30 }; }
    bool visible(int i) const { return i >= scroll * 2 && i < scroll * 2 + 30; }
    int current() const { return (int) proc.s.v(oscBase(osc)); }
    bool isCurrent(const Item& it) const { return it.index == current() && (it.file == File() || proc.state.state.getProperty(Crimson::slot("user", osc)).toString() == it.file.getFullPathName()); }
    int hit(juce::Point<int> p) const { for (int i = 0; i < (int) items.size(); ++i) if (visible(i) && cell(i).contains(p)) return i; return -1; }
    void mouseMove(const MouseEvent& e) override { const int h = hit(e.getPosition()); if (h != hover) { hover = h; repaint(); } }
    void mouseWheelMove(const MouseEvent&, const MouseWheelDetails& w) override { scroll = jlimit(0, jmax(0, ((int) items.size() + 1) / 2 - 15), scroll + (w.deltaY < 0 ? 1 : -1)); repaint(); }
    void mouseUp(const MouseEvent& e) override {
        const int i = hit(e.getPosition()); if (i < 0) return;
        const Item it = items[(size_t) i]; if (it.file == File() || proc.loadTable(osc, it.file)) pick(it.index);
        repaint();
    }
    void mouseDoubleClick(const MouseEvent& e) override { if (hit(e.getPosition()) >= 0) setVisible(false); }
    void paint(Graphics& g) override {
        frame(g, "Wavetables: "); int show = hover;
        for (int i = 0; i < (int) items.size(); ++i) {
            const auto& it = items[(size_t) i]; const bool on = isCurrent(it); if (on && show < 0) show = i;
            if (! visible(i)) continue;
            const auto r = cell(i).toFloat();
            g.setColour(on ? red.withAlpha(.35f) : i == hover ? white.withAlpha(.09f) : white.withAlpha(.03f)); g.fillRoundedRectangle(r, 6);
            if (auto* t = tableFor(it)) stack(g, *t, r.withWidth(42).reduced(6, 3), 1);
            g.setFont(13.f); g.setColour(on || i == hover ? white : grey); g.drawText(it.name, r.withTrimmedLeft(50), Justification::centredLeft);
        }
        const Rectangle<float> r(410, 52, (float) getWidth() - 430, 531); g.setColour(paper); g.fillRoundedRectangle(r, 8);
        if (items.empty()) { g.setColour(grey); g.setFont(14.f); g.drawText("No tables yet. Click Import to add some.", Rectangle<float>(18, 100, 370, 40), Justification::centred); return; }
        if (show < 0) show = 0;
        if (auto* t = tableFor(items[(size_t) show])) stack(g, *t, r.reduced(24, 60), 16);
        g.setColour(white); g.setFont(20.f); g.drawText(items[(size_t) show].name, r.reduced(20, 14), Justification::topLeft);
        g.setColour(grey); g.setFont(12.f); g.drawText("Click to use, double-click to use and close", r.reduced(20, 14), Justification::bottomLeft);
    }
};
struct WaveEditor : Overlay {
    std::vector<float> d = std::vector<float>(2048); int fr = 0, lastI = -1; bool harm = false; float lastY = 0; TextButton tool[6];
    const Rectangle<float> area { 22, 54, 796, 380 };
    WaveEditor(Crimson& c) : Overlay(c) {
        const char* names[6] = { "Harmonics", "Smooth", "Normalise", "Morph 1-8", "Copy to all", "Clear" };
        for (int i = 0; i < 6; ++i) { tool[i].setButtonText(names[i]); addAndMakeVisible(tool[i]); tool[i].onClick = [this, i] { run(i); }; }
    }
    float& at(int f, int i) { return d[(size_t) (f * 256 + (i & 255))]; }
    void open(int o) { const Table& t = proc.s.table(o); for (int f = 0; f < 8; ++f) for (int i = 0; i < 256; ++i) at(f, i) = t.get(f / 7.f, 3, i / 256.f); fr = 0; show(o); }
    void commit() { proc.setEdited(osc, d); pick(25); repaint(); }
    void run(int i) {
        if (i == 0) { harm = ! harm; tool[0].setButtonText(harm ? "Draw wave" : "Harmonics"); repaint(); return; }
        if (i == 1) { std::vector<float> c(256); for (int k = 0; k < 256; ++k) c[(size_t) k] = (at(fr, k + 255) + 2 * at(fr, k) + at(fr, k + 1)) * .25f; for (int k = 0; k < 256; ++k) at(fr, k) = c[(size_t) k]; }
        if (i == 2) { float p = 1.0e-4f; for (int k = 0; k < 256; ++k) p = jmax(p, std::abs(at(fr, k))); for (int k = 0; k < 256; ++k) at(fr, k) /= p; }
        if (i == 3) for (int f = 1; f < 7; ++f) for (int k = 0; k < 256; ++k) at(f, k) = at(0, k) + (at(7, k) - at(0, k)) * f / 7.f;
        if (i == 4) for (int f = 0; f < 8; ++f) for (int k = 0; k < 256; ++k) at(f, k) = at(fr, k);
        if (i == 5) for (int k = 0; k < 256; ++k) at(fr, k) = 0;
        commit();
    }
    void resized() override { close.setBounds(getWidth() - 86, 15, 66, 24); for (int i = 0; i < 6; ++i) tool[i].setBounds(22 + i * 134, 444, 126, 26); }
    std::pair<float, float> part(int h) { float a = 0, b = 0; for (int k = 0; k < 256; ++k) { const float w = MathConstants<float>::twoPi * h * k / 256; a += at(fr, k) * std::sin(w); b += at(fr, k) * std::cos(w); } return { a / 128, b / 128 }; }
    Rectangle<float> thumb(int i) const { return { 22.f + i * 100, 482, 92, 100 }; }
    void mouseDown(const MouseEvent& e) override { lastI = -1; for (int i = 0; i < 8; ++i) if (thumb(i).contains(e.position)) fr = i; mouseDrag(e); repaint(); }
    void mouseDrag(const MouseEvent& e) override {
        if (! area.expanded(8).contains(e.getMouseDownPosition().toFloat())) return;
        const float x = jlimit(0.f, .999f, (e.position.x - area.getX()) / area.getWidth()), y = jlimit(0.f, 1.f, (area.getBottom() - e.position.y) / area.getHeight());
        if (harm) {
            const int h = 1 + int(x * 32); const auto p = part(h); const float mag = std::sqrt(p.first * p.first + p.second * p.second);
            for (int k = 0; k < 256; ++k) {
                const float w = MathConstants<float>::twoPi * h * k / 256;
                at(fr, k) += mag > .001f ? (p.first * std::sin(w) + p.second * std::cos(w)) * (y / mag - 1) : y * std::sin(w);
            }
        } else {
            const int i = int(x * 256); const float v = y * 2 - 1; if (lastI < 0) { lastI = i; lastY = v; }
            const int n = jmax(1, std::abs(i - lastI));
            for (int k = 0; k <= n; ++k) at(fr, lastI + (i - lastI) * k / n) = lastY + (v - lastY) * k / n;
            lastI = i; lastY = v;
        }
        repaint();
    }
    void mouseUp(const MouseEvent& e) override { if (area.expanded(8).contains(e.getMouseDownPosition().toFloat())) commit(); }
    Path wave(int f, Rectangle<float> r) { Path p; for (int i = 0; i < 256; ++i) { const float x = r.getX() + r.getWidth() * i / 255.f, y = r.getCentreY() - jlimit(-1.f, 1.f, at(f, i)) * r.getHeight() * .46f; if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y); } return p; }
    void paint(Graphics& g) override {
        frame(g, "Wavetable editor: "); g.setColour(paper); g.fillRoundedRectangle(area, 8);
        g.setColour(pale); g.drawHorizontalLine((int) area.getCentreY(), area.getX(), area.getRight());
        if (harm) for (int h = 1; h <= 32; ++h) {
            const auto p = part(h); const float m = jlimit(.004f, 1.f, std::sqrt(p.first * p.first + p.second * p.second)) * area.getHeight(), w = area.getWidth() / 32;
            g.setColour(red.interpolatedWith(cyan, h / 32.f)); g.fillRoundedRectangle(area.getX() + (h - 1) * w + 3, area.getBottom() - m, w - 6, m, 3);
        }
        else glow(g, wave(fr, area));
        for (int i = 0; i < 8; ++i) {
            const auto r = thumb(i); g.setColour(i == fr ? red.withAlpha(.3f) : white.withAlpha(.04f)); g.fillRoundedRectangle(r, 6);
            g.setColour(i == fr ? white : grey); g.strokePath(wave(i, r.reduced(8, 20)), PathStrokeType(1.3f));
            g.setFont(11.f); g.drawText(String(i + 1), r.reduced(6, 3), Justification::topLeft);
        }
    }
};

struct FilterEditor : Component {
    Crimson& proc; int k = 0, last = -1; float lastY = 0; TextButton close { "Close" }, tool[9];
    const Rectangle<float> area { 56, 58, 762, 440 };
    FilterEditor(Crimson& c) : proc(c) {
        const char* names[9] = { "Flat", "Low Pass", "High Pass", "Band", "Notches", "Comb", "Vowel", "Random", "Smooth" };
        for (int i = 0; i < 9; ++i) { tool[i].setButtonText(names[i]); addAndMakeVisible(tool[i]); tool[i].onClick = [this, i] { shapeIt(i); }; }
        addAndMakeVisible(close); close.onClick = [this] { setVisible(false); };
    }
    void open(int filter) { k = filter; appear(*this); toFront(false); repaint(); }
    void resized() override { close.setBounds(getWidth() - 86, 15, 66, 24); for (int i = 0; i < 9; ++i) tool[i].setBounds(22 + i * 89, 548, 84, 28); }
    void shapeIt(int t) {
        auto& h = proc.s.drawn[k]; float old[24]; for (int i = 0; i < 24; ++i) old[i] = h[i].load();
        for (int i = 0; i < 24; ++i) {
            float v = .8f;
            if (t == 1) v = i < 12 ? .8f : .8f - (i - 11) * .12f;
            if (t == 2) v = i > 11 ? .8f : .8f - (12 - i) * .12f;
            if (t == 3) v = .95f - std::abs(i - 12) * .1f;
            if (t == 4) v = i % 6 == 3 ? 0.f : .8f;
            if (t == 5) v = i % 2 == 0 ? .85f : .15f;
            if (t == 6) v = i == 11 || i == 13 || i == 16 ? 1.f : .3f;
            if (t == 7) v = Random::getSystemRandom().nextFloat();
            if (t == 8) v = (old[jmax(0, i - 1)] + 2 * old[i] + old[jmin(23, i + 1)]) * .25f;
            h[i] = jlimit(0.f, 1.f, v);
        }
        proc.saveDrawn(k); repaint();
    }
    float px(int i) const { return area.getX() + (i + .5f) * area.getWidth() / 24; }
    void mouseDown(const MouseEvent& e) override { last = -1; mouseDrag(e); }
    void mouseDrag(const MouseEvent& e) override {
        if (! area.expanded(10).contains(e.getMouseDownPosition().toFloat())) return;
        const int i = jlimit(0, 23, int((e.position.x - area.getX()) / area.getWidth() * 24));
        const float y = jlimit(0.f, 1.f, (area.getBottom() - e.position.y) / area.getHeight());
        if (last < 0) { last = i; lastY = y; }
        const int n = std::abs(i - last), dir = i >= last ? 1 : -1;
        for (int j = 0; j <= n; ++j) proc.s.drawn[k][last + dir * j] = n == 0 ? y : lastY + (y - lastY) * j / n;
        last = i; lastY = y; repaint();
    }
    void mouseUp(const MouseEvent&) override { proc.saveDrawn(k); }
    void paint(Graphics& g) override {
        g.setColour(Colour(0xf60c111b)); g.fillRoundedRectangle(getLocalBounds().toFloat(), 12);
        g.setColour(red.withAlpha(.6f)); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 12, 1.5f);
        g.setColour(white); g.setFont(Font(FontOptions(17.f, Font::bold)));
        g.drawText("Draw filter " + String(k + 1), 22, 14, 400, 26, Justification::centredLeft);
        g.setColour(paper); g.fillRoundedRectangle(area, 8); g.setFont(11.f);
        for (int db : { 12, 0, -12, -24, -36 }) {
            const float y = area.getBottom() - (db + 48) / 60.f * area.getHeight();
            g.setColour(db == 0 ? grey.withAlpha(.6f) : pale); g.drawHorizontalLine((int) y, area.getX(), area.getRight());
            g.setColour(grey); g.drawText(String(db), 18, (int) y - 7, 32, 14, Justification::centredRight);
        }
        const float shift = proc.s.v(k == 0 ? CUT : k == 1 ? F2CUT : F3CUT) / 6000;
        Path p;
        for (int i = 0; i < 24; ++i) {
            const float y = area.getBottom() - proc.s.drawn[k][i].load() * area.getHeight();
            if (i == 0) p.startNewSubPath(area.getX(), y); p.lineTo(px(i), y); if (i == 23) p.lineTo(area.getRight(), y);
            if (i % 3 == 1) { const float hz = bandHz(i) * shift; g.setColour(grey); g.drawText(hz < 1000 ? String(roundToInt(hz)) : String(hz / 1000, 1) + "k", (int) px(i) - 24, (int) area.getBottom() + 6, 48, 14, Justification::centred); }
        }
        under(g, p, area.getX(), area.getRight(), area.getY(), area.getBottom()); glow(g, p, 2.5f);
        for (int i = 0; i < 24; ++i) dot(g, px(i), area.getBottom() - proc.s.drawn[k][i].load() * area.getHeight(), 3.5f);
    }
};

template <class Base> struct Mod : Base, DragAndDropTarget {
    std::function<void()> menu; std::function<void(int)> drop; std::function<void(float)> changeDepth; std::function<void()> open;
    float depth = 0, startDepth = 0, reach = 0, live = -1; int index = -1; bool hover = false, editing = false, bi = true, ringHover = false;
    bool onRing(juce::Point<float> p) const {
        if constexpr (std::is_same_v<Base, Slider>) {
            const float w = (float) this->getWidth(), h = (float) this->getHeight() - (this->getTextBoxPosition() == Slider::NoTextBox ? 0.f : 15.f);
            const float dist = p.getDistanceFrom({ w * .5f, h * .5f }), r = jmin(w, h) * .5f;
            return depth != 0 && dist > r - 7 && dist < r + 6;
        }
        else { ignoreUnused(p); return false; }
    }
    void mouseMove(const MouseEvent& e) override {
        const bool now = onRing(e.position);
        if (now != ringHover) { ringHover = now; this->setMouseCursor(now ? MouseCursor::UpDownLeftRightResizeCursor : MouseCursor::NormalCursor); this->repaint(); }
        Base::mouseMove(e);
    }
    void mouseExit(const MouseEvent& e) override { ringHover = false; Base::mouseExit(e); }
    void mouseDoubleClick(const MouseEvent& e) override { if (! onRing(e.position)) Base::mouseDoubleClick(e); }
    void mouseDown(const MouseEvent& e) override {
        editing = ! e.mods.isPopupMenu() && depth != 0 && (e.mods.isAltDown() || onRing(e.position));
        if (e.mods.isPopupMenu()) menu(); else if (editing) startDepth = depth; else if (open) open(); else Base::mouseDown(e);
    }
    void mouseDrag(const MouseEvent& e) override {
        if (! editing) { Base::mouseDrag(e); return; }
        const float travel = float(e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY());
        float d = jlimit(-1.f, 1.f, startDepth + travel / (e.mods.isShiftDown() ? 700.f : 140.f));
        if (std::abs(d) < .01f) d = d < 0 ? -.01f : .01f;
        changeDepth(d);
    }
    void mouseUp(const MouseEvent& e) override { if (! editing) Base::mouseUp(e);
        else if (e.mods.isAltDown() && ! e.mouseWasDraggedSinceMouseDown()) changeDepth(-depth); // Alt-click flips the direction
        editing = false; }
    bool isInterestedInDragSource(const SourceDetails& d) override { return d.description.toString().startsWith("lfo"); }
    void itemDragEnter(const SourceDetails&) override { hover = true; this->repaint(); }
    void itemDragExit(const SourceDetails&) override { hover = false; this->repaint(); }
    void itemDropped(const SourceDetails& d) override { hover = false; this->getProperties().set(flashId, 1.0); drop(d.description.toString().getTrailingIntValue()); this->repaint(); }
    void paintOverChildren(Graphics& g) override {
        Base::paintOverChildren(g);
        if (const float f = prop(*this, flashId); f > 0) {
            g.setColour(cyan.withAlpha(f * .35f)); g.fillRoundedRectangle(this->getLocalBounds().toFloat().reduced(f * 5), 8);
            g.setColour(cyan.withAlpha(f)); g.drawRoundedRectangle(this->getLocalBounds().toFloat().reduced(1 + f * 5), 8, 1.8f);
        }
        if (hover || (bool) this->getProperties()["armed"]) {
            const auto r = this->getLocalBounds().toFloat().reduced(1);
            g.setColour(red.withAlpha(hover ? .22f : .05f)); g.fillRoundedRectangle(r, 6);
            g.setColour(red.withAlpha(hover ? 1.f : .38f + .2f * std::sin(Time::getMillisecondCounter() * .007f))); g.drawRoundedRectangle(r, 6, hover ? 2.f : 1.f);
        }
        if constexpr (std::is_same_v<Base, Slider>) {
            if (depth == 0) return;
            const float w = (float) this->getWidth(), h = (float) this->getHeight() - (this->getTextBoxPosition() == Slider::NoTextBox ? 0.f : 15.f);
            const float radius = jmin(w, h) * .5f - 1, pos = (float) this->valueToProportionOfLength(this->getValue());
            const auto rp = this->getRotaryParameters();
            auto angle = [&](float p) { return rp.startAngleRadians + jlimit(0.f, 1.f, p) * (rp.endAngleRadians - rp.startAngleRadians); };
            const float r0 = bi ? pos - std::abs(reach) : jmin(pos, pos + reach), r1 = bi ? pos + std::abs(reach) : jmax(pos, pos + reach);
            const PathStrokeType stroke(ringHover || editing ? 4.f : 2.4f, PathStrokeType::curved, PathStrokeType::rounded);
            Path arc; arc.addCentredArc(w * .5f, h * .5f, radius, radius, 0, angle(r0), angle(r1), true);
            g.setColour(cyan.withAlpha(.32f)); g.strokePath(arc, stroke);
            if (live >= 0) {
                Path moving; moving.addCentredArc(w * .5f, h * .5f, radius, radius, 0, angle(jmin(pos, live)), angle(jmax(pos, live)), true);
                g.setColour(cyan); g.strokePath(moving, stroke);
                const float a = angle(live); dot(g, w * .5f + std::sin(a) * radius, h * .5f - std::cos(a) * radius, 2);
            }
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

struct SpectralEditor : Overlay {
    using SA = AudioProcessorValueTreeState::SliderAttachment; using CA = AudioProcessorValueTreeState::ComboBoxAttachment;
    Mod<Slider> knob[5]; Mod<ComboBox> mode[2]; int ids[5] {}, modeIds[2] {}; std::function<void()> onOpen; std::function<String(int)> tag; TextButton load { "Load sample" }, tool[5]; int last = -1; float lastY = 0;
    std::unique_ptr<SA> sa[5]; std::unique_ptr<CA> ca[2]; std::unique_ptr<FileChooser> chooser; dsp::FFT fft { 10 };
    const Rectangle<float> area { 22, 50, 892, 216 };
    SpectralEditor(Crimson& c) : Overlay(c) {
        for (auto& k : knob) { k.setSliderStyle(Slider::RotaryHorizontalVerticalDrag); k.setTextBoxStyle(Slider::TextBoxBelow, false, 64, 15); addAndMakeVisible(k); }
        for (auto& m : mode) { m.addItemList(defs()[(size_t) OD + 1].choices, 1); addAndMakeVisible(m); }
        const char* names[5] = { "Flat", "Tilt dark", "Tilt bright", "Odd bumps", "Smooth" };
        for (int i = 0; i < 5; ++i) { tool[i].setButtonText(names[i]); addAndMakeVisible(tool[i]); tool[i].onClick = [this, i] { shapeIt(i); }; }
        addAndMakeVisible(load);
        load.onClick = [this] {
            chooser = std::make_unique<FileChooser>("Choose a sample", File(), "*.wav;*.aif;*.aiff;*.flac");
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this](const FileChooser& fc) {
                if (fc.getResult() != File()) { proc.loadClip(osc, fc.getResult()); pick(25); } });
        };
    }
    void open(int o) {
        const int k[5] = { oscBase(o) + 2, oscBase(o) + 3, SA2 + o, SSC + o, SNO + o }, m[2] = { o == 3 ? (int) OD + 1 : SPM + o, SM2 + o };
        std::copy(k, k + 5, ids); std::copy(m, m + 2, modeIds);
        for (int i = 0; i < 5; ++i) { sa[i].reset(); knob[i].index = ids[i]; knob[i].getProperties().remove(posId); sa[i] = std::make_unique<SA>(proc.state, defs()[(size_t) ids[i]].id, knob[i]); }
        for (int i = 0; i < 2; ++i) { ca[i].reset(); ca[i] = std::make_unique<CA>(proc.state, defs()[(size_t) modeIds[i]].id, mode[i]); }
        onOpen(); show(o);
    }
    void resized() override {
        close.setBounds(getWidth() - 86, 15, 66, 24); load.setBounds(getWidth() - 194, 15, 100, 24);
        for (int i = 0; i < 5; ++i) tool[i].setBounds(22 + i * 92, 274, 86, 22);
        mode[0].setBounds(350, 362, 150, 24); mode[1].setBounds(646, 362, 150, 24);
        const int x[5] = { 34, 520, 816, 130, 226 }; for (int i = 0; i < 5; ++i) knob[i].setBounds(x[i], 344, 84, 80);
    }
    void done() { proc.s.harmDirty[osc] = true; proc.saveHarm(osc); repaint(); }
    void shapeIt(int t) {
        auto& h = proc.s.harm[osc]; float old[32]; for (int i = 0; i < 32; ++i) old[i] = h[i].load();
        for (int i = 0; i < 32; ++i) {
            const float v = t == 0 ? .8f : t == 1 ? .95f - i * .025f : t == 2 ? .35f + i * .02f : t == 3 ? .5f + .4f * std::sin(i * 1.1f) : (old[jmax(0, i - 1)] + 2 * old[i] + old[jmin(31, i + 1)]) * .25f;
            h[i] = jlimit(0.f, 1.f, v);
        }
        done();
    }
    void mouseDown(const MouseEvent& e) override { last = -1; mouseDrag(e); }
    void mouseDrag(const MouseEvent& e) override {
        if (! area.expanded(8).contains(e.getMouseDownPosition().toFloat())) return;
        const int i = jlimit(0, 31, int((e.position.x - area.getX()) / area.getWidth() * 32)); const float y = jlimit(0.f, 1.f, (area.getBottom() - e.position.y) / area.getHeight());
        if (last < 0) { last = i; lastY = y; }
        const int n = std::abs(i - last), dir = i >= last ? 1 : -1;
        for (int j = 0; j <= n; ++j) proc.s.harm[osc][last + dir * j] = n == 0 ? y : lastY + (y - lastY) * j / n;
        last = i; lastY = y; proc.s.harmDirty[osc] = true; repaint();
    }
    void mouseUp(const MouseEvent&) override { done(); }
    void paint(Graphics& g) override {
        frame(g, "Spectral: "); g.setColour(paper); g.fillRoundedRectangle(area, 8);
        float f[2048] {}; for (int i = 0; i < 1024; ++i) f[i] = proc.s.spec[(size_t) osc].at(1, 0)[i * 2];
        fft.performFrequencyOnlyForwardTransform(f);
        for (int i = 0; i < 128; ++i) {
            const float lo = std::pow(2.f, i / 12.8f); float m = 0; for (int h = (int) lo; h <= jmin(511, (int) std::pow(2.f, (i + 1) / 12.8f)); ++h) m = jmax(m, f[h]);
            const float tall = jlimit(.004f, 1.f, (20 * std::log10(m / 500 + 1.0e-5f) + 70) / 70) * area.getHeight();
            g.setColour(red.interpolatedWith(cyan, i / 128.f).withAlpha(.55f)); g.fillRoundedRectangle(area.getX() + i * area.getWidth() / 128 + 1, area.getBottom() - tall, 5, tall, 2);
        }
        Path p; for (int i = 0; i < 32; ++i) { const float x = area.getX() + (i + .5f) * area.getWidth() / 32, y = area.getBottom() - proc.s.harm[osc][i].load() * area.getHeight(); if (i == 0) p.startNewSubPath(area.getX(), y); p.lineTo(x, y); if (i == 31) p.lineTo(area.getRight(), y); }
        glow(g, p, 2); g.setColour(grey); g.setFont(12.f);
        g.drawText("Draw across the display to filter harmonics. Low ones are on the left.", 490, 274, 424, 22, Justification::centredRight);
        const char* groups[3] = { "SOURCE", "EFFECT 1", "EFFECT 2" };
        for (int i = 0; i < 3; ++i) {
            const Rectangle<float> r(i == 0 ? 22.f : 38 + i * 296.f, 304, i == 0 ? 300.f : 284.f, 126);
            g.setColour(white.withAlpha(.03f)); g.fillRoundedRectangle(r, 8); g.setColour(pale); g.drawRoundedRectangle(r, 8, 1);
            g.setColour(grey); g.setFont(Font(FontOptions(11.f, Font::bold))); g.drawText(groups[i], (int) r.getX() + 12, 309, 120, 14, Justification::centredLeft);
        }
        const char* names[5] = { "Position", "Amount", "Amount", "Scan", "Breath" }; g.setFont(12.f);
        for (int i = 0; i < 5; ++i) { const String t = tag(ids[i]); g.setColour(t.isEmpty() ? grey : cyan); g.drawText(names[i] + t, knob[i].getX() - 6, 328, 96, 15, Justification::centred); }
    }
};
struct Matrix : Component {
    Crimson& proc; std::function<String(int)> name; std::function<String(int, bool)> source; std::function<void()> changed;
    TextButton addNew { "+ Add connection" }; int scroll = 0, dragRow = -1; float dragFrom = 0;
    Matrix(Crimson& c) : proc(c) { addAndMakeVisible(addNew); addNew.setBounds(778, 10, 142, 22); addNew.onClick = [this] { addMenu(); }; }
    // a row is a parameter with a route, or -1 to -4 for an LFO's Target dropdown
    std::vector<int> rows() const {
        std::vector<int> r; for (int l = 0; l < 4; ++l) if (proc.s.v(LFO + l * 4 + 1) > .5f) r.push_back(-1 - l);
        for (int i = 0; i < NUM; ++i) if (proc.s.src[i].load() > 0) r.push_back(i); return r;
    }
    void setParam(int i, float v) { auto* q = proc.s.param[(size_t) i]; q->setValueNotifyingHost(q->convertTo0to1(v)); }
    float amount(int row) const { return row < 0 ? proc.s.v(LFO + (-1 - row) * 4 + 3) : proc.s.depth[row].load(); }
    void setAmount(int row, float v) {
        if (row < 0) setParam(LFO + (-1 - row) * 4 + 3, jmax(0.f, v)); else proc.setRoute(row, proc.s.src[row].load(), std::abs(v) < .01f ? .01f : v);
        changed();
    }
    void addMenu() {
        PopupMenu m; std::map<String, PopupMenu> groups;
        for (int i = 0; i < NUM; ++i) if (proc.s.src[i].load() == 0) { const String n = name(i); if (n.isNotEmpty()) groups[n.upToFirstOccurrenceOf(": ", false, false)].addItem(i + 1, n.fromFirstOccurrenceOf(": ", false, false)); }
        for (auto& g : groups) m.addSubMenu(g.first, g.second);
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(&addNew), [safe = Component::SafePointer<Matrix>(this)](int id) { if (safe != nullptr && id > 0) { safe->proc.setRoute(id - 1, 1, .5f); safe->proc.setPolarity(id - 1, false); safe->changed(); } });
    }
    void sourceMenu(int row) {
        PopupMenu m; for (int k = 1; k <= 14; ++k) m.addItem(k, source(k, true), true, k == proc.s.src[row].load());
        m.showMenuAsync(PopupMenu::Options(), [safe = Component::SafePointer<Matrix>(this), row](int id) { if (safe != nullptr && id > 0) { safe->proc.setRoute(row, id, safe->proc.s.depth[row].load()); safe->changed(); } });
    }
    void mouseDown(const MouseEvent& e) override {
        dragRow = -1; const auto r = rows(); const int k = (e.y - 70) / 30 + scroll; if (e.y < 70 || k >= (int) r.size()) return; const int row = r[(size_t) k];
        if (e.x < 170 && row >= 0) sourceMenu(row);
        else if (e.x > 270 && e.x < 380 && row >= 0) {
            const float d = std::abs(amount(row)); const bool bi = proc.s.isBipolar(row), up = amount(row) > 0;
            if (bi) { setAmount(row, d); proc.setPolarity(row, false); } else if (up) setAmount(row, -d); else { setAmount(row, d); proc.setPolarity(row, true); }
            changed();
        }
        else if (e.x > 390 && e.x < 650) { dragRow = k; dragFrom = amount(row); }
        else if (e.x > 890) { if (row < 0) setParam(LFO + (-1 - row) * 4 + 1, 0); else proc.setRoute(row, 0, 0); changed(); }
        repaint();
    }
    void mouseDrag(const MouseEvent& e) override { const auto r = rows(); if (dragRow >= 0 && dragRow < (int) r.size()) setAmount(r[(size_t) dragRow], jlimit(-1.f, 1.f, dragFrom + e.getDistanceFromDragStartX() / 110.f)); }
    void mouseWheelMove(const MouseEvent&, const MouseWheelDetails& w) override { scroll = jlimit(0, jmax(0, (int) rows().size() - 12), scroll + (w.deltaY < 0 ? 1 : -1)); }
    void paint(Graphics& g) override {
        const auto r = rows(); const auto mouse = getMouseXYRelative(); g.setFont(Font(FontOptions(11.f, Font::bold))); g.setColour(grey);
        const char* titles[6] = { "SOURCE", "LIVE", "DIRECTION", "AMOUNT", "DESTINATION", "" }; const int xs[6] = { 20, 180, 280, 394, 664, 890 };
        for (int i = 0; i < 6; ++i) g.drawText(titles[i], xs[i], 44, 140, 18, Justification::centredLeft);
        if (r.empty()) { g.setFont(14.f); g.drawText("No connections yet. Drag an LFO, envelope or macro onto a knob, or add one here.", 0, 200, getWidth(), 30, Justification::centred); }
        scroll = jlimit(0, jmax(0, (int) r.size() - 12), scroll); g.setFont(13.f);
        for (int k = scroll; k < jmin((int) r.size(), scroll + 12); ++k) {
            const int row = r[(size_t) k], y = 70 + (k - scroll) * 30, src = row < 0 ? -row : proc.s.src[row].load(); const bool over = mouse.y >= y && mouse.y < y + 30 && mouse.x >= 0 && mouse.x < getWidth();
            g.setColour(white.withAlpha(over ? .08f : k % 2 ? .035f : .015f)); g.fillRoundedRectangle(12, (float) y + 1, (float) getWidth() - 24, 28, 6);
            g.setColour(cyan); g.drawText(source(src, true), 20, y, 150, 30, Justification::centredLeft);
            const float live = jlimit(-1.f, 1.f, proc.s.visSrc[src - 1].load()); g.setColour(pale); g.fillRoundedRectangle(180, y + 13.f, 80, 4, 2);
            g.setColour(red); g.fillRoundedRectangle(live < 0 ? 220 + live * 40 : 220, y + 13.f, std::abs(live) * 40, 4, 2); dot(g, 220 + live * 40, y + 15.f, 3);
            const float amt = amount(row); const bool bi = row < 0 || proc.s.isBipolar(row);
            g.setColour(ink); g.drawText(bi ? (amt < 0 ? "Bipolar (flipped)" : "Bipolar") : amt >= 0 ? "Unipolar up" : "Unipolar down", 280, y, 108, 30, Justification::centredLeft);
            g.setColour(paper); g.fillRoundedRectangle(394, y + 9.f, 210, 12, 6); g.setColour(red);
            g.fillRoundedRectangle(amt < 0 ? 499 + amt * 105 : 499, y + 9.f, jmax(2.f, std::abs(amt) * 105), 12, 5); g.setColour(white); g.fillRect(498, y + 7, 1, 16);
            g.drawText(String(roundToInt(amt * 100)) + "%", 608, y, 46, 30, Justification::centredRight);
            g.drawText(row < 0 ? "Target: " + defs()[(size_t) (LFO + 1)].choices[(int) proc.s.v(LFO + (-1 - row) * 4 + 1)] : name(row), 664, y, 220, 30, Justification::centredLeft);
            g.setColour(over && mouse.x > 890 ? white : grey); g.drawText("x", 896, y, 20, 28, Justification::centred);
        }
    }
};
struct Manual : Component {
    struct Page : Component {
        std::vector<TextLayout> text; std::vector<int> tops;
        void paint(Graphics& g) override {
            for (size_t i = 0; i < text.size(); ++i) {
                const Rectangle<float> r(0, (float) tops[i], (float) getWidth() - 16, text[i].getHeight() + 28);
                g.setColour(white.withAlpha(.03f)); g.fillRoundedRectangle(r, 8); text[i].draw(g, r.reduced(18, 14));
            }
        }
    };
    Page content; Viewport view; OwnedArray<TextButton> links;
    Manual() {
        const std::pair<const char*, const char*> sections[] = {
        { "Quick start", "Play the keyboard at the bottom, or MIDI from your music software.\nClick Init twice for a clean saw wave to build from. Open and Save load and store presets.\nDrag knobs up or down. Hover over a macro or the Gain knob to see its value.\nDrag the bottom-right corner to resize the window." },
        { "Oscillators", "A, B and C sit on the SYNTH tab. Turn up Level to hear one. The dropdown beside its name picks the type:\nWavetable: click the table name to browse, or Edit to draw your own. Position moves through the table and Warp bends it.\nSpectral: reshapes the harmonics of a table or sample. Click the display for the full editor. Its knobs can be modulated too: drag an LFO up onto them.\nSample: plays a sample across the keys. Granular: plays it as many tiny overlapping pieces.\nSemi tunes in semitones and Fine in cents. Right-click Semi for Harmonics and Ratio tuning.\nUnison stacks copies and Detune spreads them. The last dropdown chooses which filter it goes to." },
        { "Wavetable banks", "Simple Shapes holds the basics, Complex Tables holds evolving harmonic sounds, and User holds your own.\nHover to preview, click to use, double-click to use and close. Import adds WAV or AIFF files." },
        { "Filters", "F1, F2 and F3 switch between the three filters. Drag on the graph to set cutoff and resonance.\nDraw opens an editor where you draw the filter's shape. Reset puts cutoff and resonance back.\nOn comb filters, Reset becomes Tune, which matches the comb to the notes you play.\nKey makes the cutoff follow the notes you play. Velocity makes it follow how hard you play.\nEnv > F1, F2 and F3 set how far envelope 2 moves each filter. F1 can feed F2 or F3, and F2 can feed F3." },
        { "Envelopes and LFOs", "Envelope 1 shapes the volume and 2 shapes the filters. 3 and 4 are free to assign. Drag the points to shape them.\nEach LFO has a shape, a target, tempo sync and a mode. Draw opens the curve editor.\nRetrig restarts with each note, One Shot runs once, and Free keeps running between notes.\nIn the curve editor, double-click to add or remove a point and drag a line to bend it." },
        { "Modulation", "Drag a DRAG button, or M1 to M4 for macros, onto any knob or dropdown.\nDrag the outer ring of the knob to set the amount. Up or right is positive, down or left is negative. Hold Shift for fine control.\nRight-click for bipolar (both ways), unipolar up, unipolar down, a different source, or to remove it.\nThe bright dot on the ring shows where the control is right now. Each control takes one source." },
        { "Matrix", "Lists every connection. Click the source to change it, click the direction to switch it, drag the bar to set the amount, and click x to remove it." },
        { "Effects", "Distortion, chorus, flanger, phaser, delay, reverb, compressor and EQ. Turn up Mix to hear most of them; the compressor uses Amount and distortion uses Drive.\nLow cut and High cut on the delay and reverb choose which part of the sound goes into them. The dry sound is not changed.\nTry the Spring reverb with short, sharp sounds." },
        { "Arp and extras", "ARP holds the arpeggiator and glide. Pick a direction, then set the speed or a tempo sync.\nEXTRA holds a fourth, spectral oscillator, a simple sample layer, and the sub and noise." },
        { "Tips", "If a sound crackles, lower Unison, use fewer Draw filters, or raise the buffer size in your music software.\nIf a modulated knob will not move, it may already be at the end of its range.\nIf there is no sound, check that an oscillator's Level, the Cutoff and Gain are up." } };
        int y = 0, k = 0;
        for (auto& p : sections) {
            AttributedString a; a.setLineSpacing(5);
            a.append(String(p.first) + "\n", Font(FontOptions(18.f, Font::bold)), white); a.append(p.second, Font(FontOptions(14.f)), Colour(0xffb9c4d8));
            TextLayout t; t.createLayout(a, 700); content.text.push_back(t); content.tops.push_back(y);
            auto* link = links.add(new TextButton(p.first)); addAndMakeVisible(link); link->setBounds(12, 40 + k * 34, 150, 27);
            link->onClick = [this, y] { view.setViewPosition(0, y); };
            y += (int) t.getHeight() + 38; ++k;
        }
        content.setSize(740, y); view.setViewedComponent(&content, false); view.setScrollBarsShown(true, false); view.setScrollBarThickness(9);
        view.getVerticalScrollBar().setColour(ScrollBar::thumbColourId, red);
        addAndMakeVisible(view); view.setBounds(176, 34, 750, 396);
    }
};
struct Shade : Component {
    std::function<void()> onClick;
    void paint(Graphics& g) override { g.fillAll(Colour(0xff04060a)); }
    void mouseDown(const MouseEvent&) override { onClick(); }
};
struct Editor : Component, Timer, DragAndDropContainer {
    String tip; float tipLife = 0; juce::Point<int> tipAt;
    void paintOverChildren(Graphics& g) override {
        if (tipLife <= 0) return;
        const float a = jmin(1.f, tipLife * 2); const Rectangle<float> r(jlimit(4.f, 826.f, tipAt.x - 65.f), jmax(4.f, tipAt.y - 32.f), 130, 24);
        g.setColour(Colour(0xff0b0f18).withAlpha(a)); g.fillRoundedRectangle(r, 6); g.setColour(cyan.withAlpha(a * .8f)); g.drawRoundedRectangle(r, 6, 1);
        g.setColour(white.withAlpha(a)); g.setFont(13.f); g.drawText(tip, r, Justification::centred);
    }
    TooltipWindow tooltips { this, 650 }; Manual manual; float tabW = 44;
    static Rectangle<int> tabRect(int t) { const int w[6] = { 44, 26, 32, 42, 48, 38 }; int x = 302; for (int i = 0; i < t; ++i) x += w[i] + 1; return { x, 13, w[t], 26 }; }
    Shade shade; Matrix matrix; String groupOf[NUM]; float shadeLevel = 0, fade = 1, tabX = 302, level = 0; std::vector<float> cardGlow;
    struct Panel { String title; Rectangle<int> area; int first, count, page; int extra = -1, extra2 = -1; std::vector<int> list {}; };
    Crimson& proc; Flat look; std::vector<Panel> panels; int page = 0, shown[3] { -1, -1, -1 }; Component* comps[NUM] {}; Array<Component*> onPage[6]; TextButton loadSmp; std::vector<std::function<void()>> refreshers;
    OwnedArray<Slider> knobs; OwnedArray<ComboBox> boxes; OwnedArray<Label> labels;
    OwnedArray<AudioProcessorValueTreeState::SliderAttachment> sa;
    OwnedArray<AudioProcessorValueTreeState::ComboBoxAttachment> ca;
    TextButton tab[6], load[3], fTab[3], draw[4], savePreset, openPreset, initButton; DragHandle handle[9]; CurveEditor curve; Browser browser; WaveEditor wtEdit; FilterEditor filtEdit; SpectralEditor specEdit; Slider gainKnob; TextButton drawFilt, resetFilt;
    std::unique_ptr<FileChooser> chooser; MidiKeyboardComponent kb;

    Editor(Crimson& c) : matrix(c), proc(c), curve(c), browser(c), wtEdit(c), filtEdit(c), specEdit(c), kb(c.keys, MidiKeyboardComponent::horizontalKeyboard) {
        setLookAndFeel(&look);
        panels = { {"OSCILLATOR A",{12,64,308,232},0,8,0,RA,TYPE,{SPM}}, {"OSCILLATOR B",{326,64,308,232},8,8,0,RB,TYPE+1,{SPM+1}}, {"OSCILLATOR C",{640,64,308,232},OC,8,0,RC,TYPE+2,{SPM+2}},
            {"FILTERS",{12,304,376,200},FTYPE,4,0,FDRIVE,F1OUT,{FKEY,FVEL}}, {"FILTERS",{12,304,376,200},F2TYPE,2,0,-1,F2OUT,{F2RES,FE2,FKEY+1,FVEL+1}}, {"FILTERS",{12,304,376,200},F3TYPE,2,0,-1,-1,{F3RES,FE3,FKEY+2,FVEL+2}},
            {"ENVELOPES",{396,304,552,200},ENV,4,0},
            {"ENVELOPES",{396,304,552,200},ENV+4,4,0,-1,-1,{FENV,FE2,FE3}}, {"ENVELOPES",{396,304,552,200},E3,4,0}, {"ENVELOPES",{396,304,552,200},E3+4,4,0},
            {"DISTORTION",{12,64,228,216},-100,0,1,-1,-1,{DTYPE,DRIVE,XTONE,XMIX}},
            {"CHORUS",{248,64,228,216},-100,0,1,-1,-1,{CRATE,CDEPTH,CFB,CHORUS}},
            {"FLANGER",{484,64,228,216},-100,0,1,-1,-1,{FRATE,FDEPTH,FFB,FLANGE}},
            {"PHASER",{720,64,228,216},-100,0,1,-1,-1,{PRATE,PFREQ,PFB,PHASER}},
            {"DELAY",{12,288,268,216},-100,0,1,-1,-1,{DMODE,DSYNC,DTIME,DFB,DDAMP,DLO,DHI,DMIX}}, {"REVERB",{288,288,268,216},-100,0,1,-1,-1,{VTYPE,VSIZE,VDAMP,VLO,VHI,VWIDTH,VERB}},
            {"COMPRESSOR",{564,288,188,216},-100,0,1,-1,-1,{COMP,CRATIO,CATK,CREL}}, {"EQ / OUTPUT",{760,288,188,216},-100,0,1,-1,-1,{EQLO,EQHI,SWIDTH,GAIN}},
            {"",{0,0,10,10},MACRO,4,-1}, {"MANUAL",{12,64,936,440},-100,0,5}, {"MODULATION MATRIX",{12,64,936,440},-100,0,4}, {"ARPEGGIATOR",{12,64,620,440},AMODE,4,2,ASYNC},
            {"GLIDE",{640,64,308,440},GLIDE,1,2},
            {"SPECTRAL OSCILLATOR",{12,64,464,440},OD,8,3,RD}, {"SAMPLE OSC",{484,64,464,216},SLVL,2,3,RSMP}, {"SUB / NOISE",{484,288,464,216},SUB,2,3,RSUB} };
        for (int i = 0; i < 4; ++i) panels.push_back({ "LFO " + String(i + 1), { 12 + i * 236, 512, 228, 200 }, LFO + i * 4, 4, -1, SYNC + i, LMODE + i });
        for (auto& pn : panels) {
            int nb = 0, nk = 0;
            std::vector<int> ids; String group = pn.title.isEmpty() ? String("Macros") : pn.title.toLowerCase();
            const int firsts[7] = { FTYPE, F2TYPE, F3TYPE, ENV, ENV + 4, E3, E3 + 4 };
            for (int k = 0; k < 7; ++k) if (pn.first == firsts[k]) group = (k < 3 ? "Filter " : "Envelope ") + String(k < 3 ? k + 1 : k - 2);
            group = group.substring(0, 1).toUpperCase() + group.substring(1);
            for (int i = pn.first; i < pn.first + pn.count; ++i) ids.push_back(i);
            for (int i : pn.list) ids.push_back(i);
            if (pn.extra >= 0) ids.push_back(pn.extra);
            if (pn.extra2 >= 0) ids.push_back(pn.extra2);
            for (int o = 0; o < 4; ++o) {
                const auto semi = std::find(ids.begin(), ids.end(), oscBase(o) + 4);
                if (semi != ids.end()) ids.insert(semi + 1, FINE + o);
            }
            for (int i : ids) groupOf[i] = group;
            for (int i : ids) { if (defs()[(size_t) i].choices.isEmpty()) ++nk; else if (i < TYPE || i >= SPM + 3) ++nb; }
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
                    for (int o = 0; o < 4; ++o) if (i == oscBase(o)) box->open = [this, o] { browser.open(o); };
                    box->menu = [this, box, refresh, i] { routeMenu(*box, refresh, i); };
                    box->drop = [this, refresh, i](int l) { proc.setRoute(i, l, .5f); proc.setPolarity(i, false); refresh(); };
                    const int cols = pn.page < 0 ? 2 : nb, w = (a.getWidth() - 16) / cols;
                    comps[i] = box;
                    if (i >= SPM && i < SPM + 3) box->setBounds(a.getX() + 10 + w, a.getY() + 28, w - 4, 22);
                    else if (i >= TYPE && i < TYPE + 3) box->setBounds(a.getX() + 122, a.getY() + 4, 94, 21);
                    else box->setBounds(a.getX() + 10 + (b % cols) * w, a.getY() + 28 + (b / cols) * 26, w - 4, 22);
                    if (i < TYPE || i >= SPM + 3) ++b;
                } else {
                    auto* s = new Mod<Slider>(); knobs.add(s); s->index = i; s->setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
                    s->setTextBoxStyle(Slider::TextBoxBelow, false, 64, 15); add(s, pn.page);
                    sa.add(new AudioProcessorValueTreeState::SliderAttachment(c.state, d.id, *s));
                    auto* lab = new Label({}, d.name); labels.add(lab); lab->setJustificationType(Justification::centred);
                    lab->setFont(12.f); add(lab, pn.page);
                    const int env = pn.first == ENV ? 0 : pn.first == ENV + 4 ? 1 : pn.first == E3 ? 2 : pn.first == E3 + 4 ? 3 : -1;
                    if (env >= 0) { envComps[env].add(s); envComps[env].add(lab); }
                    const int fk = pn.first == FTYPE ? 0 : pn.first == F2TYPE ? 1 : pn.first == F3TYPE ? 2 : -1;
                    if (fk >= 0) { filtComps[fk].add(s); filtComps[fk].add(lab); }
                    for (int o = 0; o < 4; ++o) if (i == oscBase(o) + 4)
                        s->textFromValueFunction = [this, o](double v) {
                            const int n = roundToInt(v);
                            if (proc.s.v(TMODE + o) < .5f) return String(n);
                            if (proc.s.v(TMODE + o) > 1.5f) {
                                const int den = roundToInt(proc.s.v(RDEN + o));
                                return n >= 0 ? String(n + 1) + ":" + String(den) : "1:" + String((1 - n) * den);
                            }
                            return n >= 0 ? "x" + String(n + 1) : "1/" + String(1 - n);
                        };
                    auto refresh = [this, s, lab, i] { s->updateText(); showRoute(*lab, i); s->depth = proc.s.src[i] > 0 ? proc.s.depth[i].load() : 0.f; s->bi = proc.s.isBipolar(i); s->repaint(); };
                    s->changeDepth = [this, s, i](float d) { proc.setRoute(i, proc.s.src[i], d); s->depth = d; s->repaint();
                        tip = source(proc.s.src[i].load(), true) + "  " + (d > 0 ? "+" : "") + String(roundToInt(d * 100)) + "%"; tipLife = 1.6f;
                        tipAt = getLocalPoint(s, juce::Point<int>(s->getWidth() / 2, 0)); };
                    s->onValueChange = [s] { s->repaint(); };
                    refresh(); refreshers.push_back(refresh);
                    s->menu = [this, s, refresh, i] { routeMenu(*s, refresh, i); };
                    s->drop = [this, refresh, i](int l) { proc.setRoute(i, l, .5f); proc.setPolarity(i, false); refresh(); };
                    const int w = (a.getWidth() - 8) / nk, x = a.getX() + 4 + k++ * w;
                    const bool big = pn.page >= 2;
                    const int y = big ? a.getCentreY() - (a.getHeight() < 300 ? 50 : 70) : pn.first == SUB ? a.getCentreY() - 40 : a.getBottom() - 78;
                    lab->setBounds(x, y, w, 14); s->setBounds(x, y + 14, w, big ? 124 : 60);
                    if (pn.title.isEmpty()) {
                        lab->setVisible(false); s->setTextBoxStyle(Slider::NoTextBox, false, 0, 0);
                        s->setPopupDisplayEnabled(true, true, this); s->setBounds(140 + (i - MACRO) * 41, 2, 38, 34);
                    }
                }
            }
        }
        for (int o = 0; o < 3; ++o) {
            load[o].setButtonText("Edit"); add(&load[o], 0);
            load[o].setBounds(o * 314 + 232, 70, 78, 19);
            load[o].onClick = [this, o] {
                if (proc.s.kind(o) == 0) { wtEdit.open(o); return; }
                chooser = std::make_unique<FileChooser>("Choose a sample", File(), "*.wav;*.aif;*.aiff;*.flac");
                chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, o](const FileChooser& fc) {
                    if (fc.getResult() == File()) return;
                    proc.loadClip(o, fc.getResult());
                    if (proc.s.kind(o) == 1) { auto* q = proc.s.param[(size_t) oscBase(o)]; q->setValueNotifyingHost(q->convertTo0to1(25.f)); }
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
            handle[i].lfo = i + 1; handle[i].setButtonText(i < 8 ? "M" + String(i - 3) : String("DRAG")); add(&handle[i], i < 8 ? -1 : 0);
            if (i < 8) handle[i].setBounds(142 + (i - 4) * 41, 36, 34, 13); else handle[i].setBounds(878, 309, 60, 19);
        }
        savePreset.setButtonText("Save"); openPreset.setButtonText("Open");
        add(&openPreset, -1); add(&savePreset, -1); openPreset.setBounds(542, 14, 38, 24); savePreset.setBounds(581, 14, 38, 24);
        initButton.setButtonText("Init"); add(&initButton, -1); initButton.setBounds(620, 14, 38, 24);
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
        loadSmp.setButtonText("Load sample"); add(&loadSmp, 3); loadSmp.setBounds(838, 70, 100, 19);
        loadSmp.onClick = [this] {
            chooser = std::make_unique<FileChooser>("Choose a sample", File(), "*.wav;*.aif;*.aiff");
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                [this](const FileChooser& fc) { proc.loadSample(fc.getResult()); });
        };
        for (int t = 0; t < 6; ++t) {
            tab[t].setButtonText(t == 5 ? "HELP" : t == 4 ? "MATRIX" : t == 3 ? "EXTRA" : t == 2 ? "ARP" : t ? "FX" : "SYNTH"); tab[t].setClickingTogglesState(true); tab[t].setRadioGroupId(1);
            tab[t].setColour(TextButton::buttonColourId, Colours::transparentBlack); tab[t].setColour(TextButton::buttonOnColourId, Colours::transparentBlack);
            tab[t].setColour(TextButton::textColourOffId, grey); tab[t].setColour(TextButton::textColourOnId, white);
            add(&tab[t], -1); tab[t].setBounds(tabRect(t));
            tab[t].onClick = [this, t] { showPage(t); };
        }
        tab[0].setToggleState(true, dontSendNotification);
        kb.setColour(MidiKeyboardComponent::keyDownOverlayColourId, red);
        kb.setColour(MidiKeyboardComponent::whiteNoteColourId, Colour(0xffdde4f0));
        kb.setColour(MidiKeyboardComponent::mouseOverKeyOverlayColourId, red.withAlpha(.35f)); kb.setColour(MidiKeyboardComponent::keySeparatorLineColourId, Colour(0xff8d97a8));
        kb.setColour(MidiKeyboardComponent::shadowColourId, Colours::transparentBlack);
        kb.setColour(MidiKeyboardComponent::blackNoteColourId, Colours::black);
        add(&kb, -1); kb.setBounds(12, 718, 936, 48);
        addChildComponent(browser); browser.setBounds(60, 66, 840, 600); addChildComponent(wtEdit); wtEdit.setBounds(60, 66, 840, 600);
        browser.onEdit = [this](int o) { wtEdit.open(o); };
        addChildComponent(specEdit); specEdit.setBounds(12, 64, 936, 440);
        auto sync = [this] {
            for (int n = 0; n < 5; ++n) { auto& k = specEdit.knob[n]; const int i = specEdit.ids[n]; k.depth = proc.s.src[i].load() > 0 ? proc.s.depth[i].load() : 0.f; k.bi = proc.s.isBipolar(i); }
            for (int i = 0; i < 2; ++i) specEdit.mode[i].setColour(ComboBox::outlineColourId, proc.s.src[specEdit.modeIds[i]].load() > 0 ? red : pale);
        };
        specEdit.onOpen = sync; refreshers.push_back(sync);
        specEdit.tag = [this](int i) { const int r = proc.s.src[i].load(); return r > 0 ? " [" + source(r, false) + "]" : String(); };
        auto assign = [this](int i, int l) { proc.setRoute(i, l, .5f); proc.setPolarity(i, false); for (auto& f : refreshers) f(); };
        auto openMenu = [this](Component& c2, int i) { routeMenu(c2, [this] { for (auto& f : refreshers) f(); }, i); };
        for (int n = 0; n < 5; ++n) {
            auto& k = specEdit.knob[n]; k.index = specEdit.ids[n]; // a safe default until the editor is first opened
            k.menu = [this, n, openMenu] { openMenu(specEdit.knob[n], specEdit.ids[n]); };
            k.drop = [this, n, assign](int l) { assign(specEdit.ids[n], l); };
            k.changeDepth = [this, n](float d) {
                auto& me = specEdit.knob[n]; const int i = specEdit.ids[n]; proc.setRoute(i, proc.s.src[i].load(), d); me.depth = d;
                tip = source(proc.s.src[i].load(), true) + "  " + (d > 0 ? "+" : "") + String(roundToInt(d * 100)) + "%"; tipLife = 1.6f;
                tipAt = getLocalPoint(&me, juce::Point<int>(me.getWidth() / 2, 0));
                for (auto& f : refreshers) f();
            };
        }
        for (int n = 0; n < 2; ++n) {
            specEdit.mode[n].menu = [this, n, openMenu] { openMenu(specEdit.mode[n], specEdit.modeIds[n]); };
            specEdit.mode[n].drop = [this, n, assign](int l) { assign(specEdit.modeIds[n], l); };
        }
        for (int o = 0; o < 4; ++o) for (int i : { SM2 + o, SA2 + o, SSC + o, SNO + o }) groupOf[i] = "Spectral " + String::charToString((juce_wchar) ('A' + o));
        gainKnob.setSliderStyle(Slider::RotaryHorizontalVerticalDrag); gainKnob.setTextBoxStyle(Slider::NoTextBox, false, 0, 0);
        gainKnob.setPopupDisplayEnabled(true, true, this); add(&gainKnob, -1); gainKnob.setBounds(658, 2, 38, 34);
        sa.add(new AudioProcessorValueTreeState::SliderAttachment(c.state, defs()[GAIN].id, gainKnob));
        addChildComponent(filtEdit); filtEdit.setBounds(60, 66, 840, 600);
        resetFilt.setButtonText("Reset"); add(&resetFilt, 0); resetFilt.setBounds(124, 309, 56, 19); resetFilt.onClick = [this] { resetFilter(); };
        resetFilt.setTooltip("Put the filter back to its starting position. On comb filters, tunes it to the notes you play.");
        drawFilt.setButtonText("Draw"); add(&drawFilt, 0); drawFilt.setBounds(186, 309, 56, 19);
        drawFilt.onClick = [this] {
            proc.s.param[(size_t) (filtSel == 0 ? FTYPE : filtSel == 1 ? F2TYPE : F3TYPE)]->setValueNotifyingHost(1.f);
            filtEdit.open(filtSel);
        };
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
        add(&manual, 5); manual.setBounds(12, 64, 936, 440); add(&matrix, 4); matrix.setBounds(12, 64, 936, 440);
        matrix.name = [this](int i) { return groupOf[i].isEmpty() ? String() : groupOf[i] + ": " + knobName(i); };
        matrix.source = [](int r, bool full) { return source(r, full); }; matrix.changed = [this] { for (auto& f : refreshers) f(); };
        for (auto* k : knobs) { const int i = static_cast<Mod<Slider>*>(k)->index; k->setTooltip(groupOf[i] + ": " + defs()[(size_t) i].name + ". Right-click for modulation options."); }
        for (int i = 0; i < 4; ++i) { handle[i].setTooltip("Drag onto any control to move it with this LFO"); draw[i].setTooltip("Draw your own LFO shape"); handle[4 + i].setTooltip("Drag onto any control to link it to this macro"); }
        handle[8].setTooltip("Drag onto any control to move it with this envelope"); drawFilt.setTooltip("Draw your own filter shape");
        for (int o = 0; o < 3; ++o) { comps[TYPE + o]->setName("type"); static_cast<ComboBox*>(comps[TYPE + o])->setTooltip("Oscillator type"); static_cast<ComboBox*>(comps[RA + o])->setTooltip("Which filter this oscillator goes through"); static_cast<ComboBox*>(comps[oscBase(o)])->setTooltip("Click to browse wavetables"); }
        openPreset.setTooltip("Open a preset"); savePreset.setTooltip("Save this sound as a preset"); initButton.setTooltip("Start again from a plain sound"); gainKnob.setTooltip("Main volume");
        addChildComponent(shade); shade.setBounds(0, 0, 960, 772);
        shade.onClick = [this] { for (auto* o : overlays()) o->setVisible(false); };
        sendLookAndFeelChange(); showPage(0); setSize(960, 772); startTimerHz(30);
    }
    ~Editor() override { setLookAndFeel(nullptr); }
    void arm(bool on) {
        for (auto* k : knobs) { k->getProperties().set("armed", on); k->repaint(); }
        for (auto* b : boxes) { b->getProperties().set("armed", on); b->repaint(); }
        for (auto& k : specEdit.knob) k.getProperties().set("armed", on);
        for (auto& b : specEdit.mode) b.getProperties().set("armed", on);
    }
    void dragOperationStarted(const DragAndDropTarget::SourceDetails&) override { arm(true); }
    void dragOperationEnded(const DragAndDropTarget::SourceDetails&) override { arm(false); }
    void add(Component* comp, int p) { addAndMakeVisible(comp); if (p >= 0) onPage[p].add(comp); }
    void showPage(int p) {
        if (p != page) { fade = 0; for (auto* comp : onPage[p]) comp->setAlpha(0.f); }
        page = p;
        for (int i = 0; i < 6; ++i) for (auto* comp : onPage[i]) comp->setVisible(i == p);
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
        updateTypes(true);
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
    String knobName(int i) const {
        for (int o = 0; o < 4; ++o) if (i == oscBase(o) + 4 && proc.s.v(TMODE + o) > .5f) return proc.s.v(TMODE + o) > 1.5f ? "Ratio" : "Harm";
        for (int o = 0; o < 3; ++o) {
            const int k = i - oscBase(o), kind = proc.s.kind(o); if (k < 2 || k > 7) continue;
            static const char* sampleNames[6] = { "Start", "Loop", "Semi", "Unison", "Detune", "Level" };
            static const char* grainNames[6] = { "Position", "Size", "Semi", "Grains", "Spray", "Level" };
            if (kind == 1 && k == 3) return "Amount";
            if (kind >= 2) return kind == 2 ? sampleNames[k - 2] : grainNames[k - 2];
        }
        return defs()[(size_t) i].name;
    }
    void updateTypes(bool force) {
        for (int o = 0; o < 3; ++o) {
            const int k = proc.s.kind(o); if (k == shown[o] && ! force) continue;
            shown[o] = k; const int b = oscBase(o);
            comps[b]->setVisible(page == 0 && k < 2); comps[b + 1]->setVisible(page == 0 && k == 0); comps[SPM + o]->setVisible(page == 0 && k == 1);
            load[o].setButtonText(k == 0 ? "Edit" : "Load sample");
            for (auto& f : refreshers) f();
        }
    }
    void showRoute(Label& lab, int i) {
        const int r = proc.s.src[i];
        lab.setText(knobName(i) + (r > 0 ? " [" + source(r, false) + "]" : String()), dontSendNotification);
        lab.setColour(Label::textColourId, r > 0 ? red : grey);
    }
    void routeMenu(Component& knob, std::function<void()> refresh, int i) {
        PopupMenu m, with;
        for (int l = 1; l <= 14; ++l) with.addItem(l, source(l, true), true, proc.s.src[i].load() == l);
        m.addSubMenu("Modulate with", with);
        if (proc.s.src[i] > 0) {
            m.addSeparator();
            m.addItem(900, "Bipolar (moves both ways)", true, proc.s.isBipolar(i));
            const bool one = ! proc.s.isBipolar(i), up = proc.s.depth[i].load() >= 0;
            m.addItem(901, "Unipolar up (rises from your setting)", true, one && up);
            m.addItem(902, "Unipolar down (falls from your setting)", true, one && ! up);
        }
        for (int o = 0; o < 4; ++o) if (i == oscBase(o) + 4) {
            const int tune = (int) proc.s.v(TMODE + o);
            m.addSeparator(); m.addSectionHeader("Tuning");
            m.addItem(950, "Semitones", true, tune == 0); m.addItem(951, "Harmonics", true, tune == 1); m.addItem(952, "Ratio", true, tune == 2);
            if (tune == 2) {
                PopupMenu den, from; const auto& names = defs()[(size_t) (RSRC + o)].choices;
                for (int k = 1; k <= 16; ++k) den.addItem(960 + k, String(k), true, k == roundToInt(proc.s.v(RDEN + o)));
                for (int k = 0; k < 4; ++k) from.addItem(980 + k, names[k], k != o + 1, k == (int) proc.s.v(RSRC + o));
                m.addSubMenu("Ratio: second number", den); m.addSubMenu("Ratio: relative to", from);
            }
        }
        m.addItem(999, "Remove modulation", proc.s.src[i] > 0);
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(&knob), [safe = Component::SafePointer<Editor>(this), refresh, i](int id) {
            if (safe == nullptr || id == 0) return;
            if (id >= 950 && id < 990) {
                auto set = [&](int param, int value) { auto* q = safe->proc.s.param[(size_t) param]; q->setValueNotifyingHost(q->convertTo0to1((float) value)); };
                for (int o = 0; o < 4; ++o) if (i == oscBase(o) + 4) { if (id < 960) set(TMODE + o, id - 950); else if (id < 980) set(RDEN + o, id - 960); else set(RSRC + o, id - 980); }
            }
            else if (id >= 900 && id <= 902) {
                const float d = std::abs(safe->proc.s.depth[i].load());
                if (id != 900) safe->proc.setRoute(i, safe->proc.s.src[i].load(), id == 901 ? d : -d);
                safe->proc.setPolarity(i, id == 900);
            }
            else if (id == 999) safe->proc.setRoute(i, 0, 0);
            else {
                const bool fresh = safe->proc.s.src[i].load() == 0;
                safe->proc.setRoute(i, id, fresh ? .5f : safe->proc.s.depth[i].load());
                if (fresh) safe->proc.setPolarity(i, false);
            }
            refresh();
        });
    }
    Array<Component*> envComps[4]; TextButton envTab[4]; int envSel = 0, drag = 0, filtSel = 0; Array<Component*> filtComps[3];
    int ftype() const { return (int) proc.s.v(filtSel == 0 ? FTYPE : filtSel == 1 ? F2TYPE : F3TYPE); }
    int fcut() const { return filtSel == 0 ? CUT : filtSel == 1 ? F2CUT : F3CUT; }
    int fres() const { return filtSel == 0 ? RES : filtSel == 1 ? F2RES : F3RES; }
    Image spectro { Image::RGB, 120, 40, true }; dsp::FFT fft { 10 };
    const Rectangle<float> fRect { 22, 360, 356, 61 }, eRect { 406, 339, 532, 82 };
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
        float src[14], fxs[14];
        for (int k = 0; k < 14; ++k) { src[k] = proc.s.visSrc[k]; fxs[k] = proc.s.visFx[k]; }
        Array<Slider*> live; for (auto* k : knobs) live.add(k); for (auto& k : specEdit.knob) live.add(&k);
        for (auto* slider : live) {
            auto* m = static_cast<Mod<Slider>*>(slider);
            if (m->depth == 0) { m->live = -1; continue; }
            const int from = proc.s.src[m->index];
            m->reach = m->depth * (from >= 1 && from <= 4 ? proc.s.v(LFO + (from - 1) * 4 + 3) : 1.f);
            const auto* q = proc.s.param[(size_t) m->index];
            m->live = q->convertTo0to1(proc.s.mv(m->index, Shared::isEffect(m->index) ? fxs : src));
        }
        resetFilt.setButtonText(isComb() ? "Tune" : "Reset"); animate(*this); tipLife = jmax(0.f, tipLife - 1.f / 30);
        tabX += (tabRect(page).getX() - tabX) * .32f; tabW += (tabRect(page).getWidth() - tabW) * .32f;
        if (fade < 1) { fade = jmin(1.f, fade + .13f); for (auto* comp : onPage[page]) comp->setAlpha(fade); }
        bool open = false; for (auto* o : overlays()) open = open || o->isVisible();
        shadeLevel += ((open ? .62f : 0.f) - shadeLevel) * .3f;
        if (open && ! shade.isVisible()) { shade.toFront(false); for (auto* o : overlays()) if (o->isVisible()) o->toFront(false); }
        shade.setBounds(0, 0, 960, specEdit.isVisible() ? 508 : 772); shade.setAlpha(shadeLevel); shade.setVisible(open || shadeLevel > .02f); shade.setInterceptsMouseClicks(open, false);
        float peak = 0; for (auto& x : proc.ring) peak = jmax(peak, std::abs(x.load())); level = jmax(peak, level * .9f);
        cardGlow.resize(panels.size(), 0.f); const auto mouse = getMouseXYRelative();
        for (size_t i = 0; i < panels.size(); ++i) cardGlow[i] += ((! open && panels[i].area.contains(mouse) ? 1.f : 0.f) - cardGlow[i]) * .2f;
        updateTypes(false); clock += 1.f / 30; repaint();
    }
    float clock = 0;
    bool isComb() const { return ftype() == 10 || ftype() == 11; }
    void resetFilter() {
        if (isComb()) { setP(fcut(), ftype() == 10 ? 261.626f : 523.251f); setP(FKEY + filtSel, 1); return; } // middle C, following the keys
        setP(fcut(), ftype() == 13 ? 6000.f : defs()[(size_t) fcut()].def); setP(fres(), defs()[(size_t) fres()].def);
    }
    void mouseDoubleClick(const MouseEvent& e) override { if (page == 0 && ftype() != 13 && fRect.contains(e.position)) resetFilter(); }
    void setP(int i, float v) { auto* q = proc.s.param[(size_t) i]; q->setValueNotifyingHost(q->convertTo0to1(v)); }
    int envBase() const { return envSel == 0 ? ENV : envSel == 1 ? ENV + 4 : E3 + (envSel - 2) * 4; }
    std::array<juce::Point<float>, 4> envPoints() const {
        const int b = envBase(); const float w = eRect.getWidth() / 3.3f;
        auto seg = [w](float t) { return std::sqrt(t / 8) * w; };
        const float x1 = eRect.getX() + seg(proc.s.v(b)), x2 = x1 + seg(proc.s.v(b + 1)), y = eRect.getBottom() - proc.s.v(b + 2) * eRect.getHeight();
        return { { { x1, eRect.getY() }, { x2, y }, { x2 + 40, y }, { x2 + 40 + seg(proc.s.v(b + 3)), eRect.getBottom() } } };
    }
    void mouseDown(const MouseEvent& e) override {
        drag = 0;
        if (page == 3 && Rectangle<float>(24, 120, 440, 86).contains(e.position)) { specEdit.open(3); return; }
        if (page == 0) for (int o = 0; o < 3; ++o)
            if (proc.s.kind(o) == 1 && Rectangle<float>(22.f + o * 314, 120, 288, 82).contains(e.position)) { specEdit.open(o); return; }
        if (page != 0) return;
        if (fRect.contains(e.position)) { if (ftype() == 13) { filtEdit.open(filtSel); return; } drag = 1; }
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
            setP(fcut(), 20 * std::pow(1000.f, x)); setP(fres(), y);
        } else if (drag > 1) {
            const int b = envBase(); const float w = eRect.getWidth() / 3.3f; const auto p = envPoints();
            auto time = [w](float dx) { const float n = jlimit(0.f, 1.f, dx / w); return jmax(.001f, n * n * 8); };
            if (drag == 2) setP(b, time(e.position.x - eRect.getX()));
            if (drag == 3) { setP(b + 1, time(e.position.x - p[0].x)); setP(b + 2, jlimit(0.f, 1.f, (eRect.getBottom() - e.position.y) / eRect.getHeight())); }
            if (drag == 5) setP(b + 3, time(e.position.x - p[2].x));
        }
    }
    void box(Graphics& g, Rectangle<float> r) { g.setColour(paper); g.fillRoundedRectangle(r.expanded(4), 6); }
    template <class F> void plot(Graphics& g, Rectangle<float> r, F f, bool main = true) {
        Path p;
        for (int x = 0; x <= 100; ++x) {
            const float y = r.getCentreY() - jlimit(-1.f, 1.f, (float) f(x / 100.f)) * r.getHeight() * .5f, px = r.getX() + r.getWidth() * x / 100.f;
            if (x == 0) p.startNewSubPath(px, y); else p.lineTo(px, y);
        }
        if (main) { under(g, p, r.getX(), r.getRight(), r.getY(), r.getBottom()); glow(g, p, 1.7f); }
        else { g.setColour(cyan.withAlpha(.35f)); g.strokePath(p, PathStrokeType(1.2f)); }
    }
    void bar(Graphics& g, float x, float mid, float up, float down, float w, float alpha) {
        g.setColour(red.withAlpha(alpha * .25f)); g.fillRoundedRectangle(x - w, mid - up - 2, w * 3, up + down + 4, w);
        g.setColour(red.interpolatedWith(cyan, alpha).withAlpha(jmax(.15f, alpha))); g.fillRoundedRectangle(x, mid - up, w, up + down, w * .5f);
    }
    void fxGraphics(Graphics& g) {
        const float tau = MathConstants<float>::twoPi;
        auto v = [this](int i) { return proc.s.v(i); };
        Rectangle<float> r[8];
        for (int i = 0; i < 8; ++i) {
            const float top = i == 0 || i == 4 || i == 5 ? 60.f : 34.f; const float xs[4] = { 26, 302, 578, 774 }, ws[4] = { 240, 240, 160, 160 };
            r[i] = { i < 4 ? 26.f + i * 236 : xs[i - 4], 64 + i / 4 * 224 + top, i < 4 ? 200.f : ws[i - 4], 216 - 88 - top };
            box(g, r[i]);
        }
        plot(g, r[0], [](float x) { return (x * 2 - 1) * .9f; }, false);
        plot(g, r[0], [&](float x) { const float in = x * 2 - 1; return (in + v(XMIX) * (distort((int) v(DTYPE), in, v(DRIVE)) - in)) * .9f; });
        for (int k = 2; k >= 0; --k)
            plot(g, r[1], [&](float x) { return .55f * std::sin(tau * (x * 2 + k * .12f * v(CDEPTH) * 2 * std::sin(tau * clock * v(CRATE) * .5f + k))) * (1 - k * .15f); }, k == 0);
        const float sweep = 3 + 2.5f * v(FDEPTH) * std::sin(tau * clock * v(FRATE));
        plot(g, r[2], [&](float x) { const float f = v(FFB); return .85f * std::cos(tau * x * sweep) / (1 + std::abs(f) * .6f * (1 - std::cos(tau * x * sweep * .5f))) * jmax(.12f, v(FLANGE)); });
        const float centre = std::log(v(PFREQ) / 100) / std::log(80.f) * .6f + .2f + .15f * v(PDEPTH) * std::sin(tau * clock * v(PRATE));
        plot(g, r[3], [&](float x) {
            float y = .6f; for (int k = -1; k <= 1; ++k) { const float d = (x - centre - k * .17f) * (22 + 14 * std::abs(v(PFB))); y -= 1.3f * jmax(.1f, v(PHASER)) * std::exp(-d * d); }
            return y;
        });
        {
            const int div = (int) v(DSYNC); const float secs = div > 0 ? 1 / proc.s.rateHz(div, 1) : v(DTIME);
            const float gap = jlimit(10.f, 90.f, secs * 90), half = r[4].getHeight() * .46f; float level = jmax(.15f, v(DMIX));
            const bool pong = (int) v(DMODE) == 1;
            bar(g, r[4].getX() + 4, r[4].getCentreY(), half, half, 4, 1);
            int k = 0;
            for (float x = r[4].getX() + 4 + gap; x < r[4].getRight() - 4 && level > .02f; x += gap, level *= jmax(.05f, v(DFB)), ++k)
                bar(g, x, r[4].getCentreY(), pong && k % 2 ? 1 : half * level, pong && k % 2 == 0 ? 1 : half * level, 4, level);
        }
        if ((int) v(VTYPE) == 4) for (int k = 0; k < 2; ++k)
            plot(g, r[5], [&](float x) { return (.75f - k * .2f) * std::sin(tau * (x * (15 - 5 * v(VSIZE)) + k * .25f + (.08f + jmin(.5f, level)) * std::sin(tau * (x * 1.5f - clock * 1.6f)))); }, k == 0);
        else for (int k = 0; k < 40; ++k) {
            const float decay = std::exp(-k / (3 + v(VSIZE) * 30)) * (.55f + .45f * std::abs(std::sin(k * 12.9f + clock * 1.5f)));
            const float h = r[5].getHeight() * .46f * decay * jmax(.2f, std::sqrt(v(VERB)));
            bar(g, r[5].getX() + 2 + k * 6, r[5].getCentreY(), h, h * (.3f + .7f * v(VWIDTH)), 2, decay * (1 - v(VDAMP) * k / 60.f));
        }
        const float th = -30 * v(COMP), ratio = v(COMP) > .001f ? v(CRATIO) : 1.f;
        auto curveY = [&](float x) { const float in = -60 + 60 * x, out = in > th ? th + (in - th) / ratio : in; return (out + 60) / 30 - 1; };
        plot(g, r[6], [](float x) { return x * 2 - 1; }, false);
        plot(g, r[6], curveY);
        const float at = jlimit(0.f, 1.f, (proc.compIn.load() + 60) / 60);
        dot(g, r[6].getX() + at * r[6].getWidth(), r[6].getCentreY() - curveY(at) * r[6].getHeight() * .5f, 3);
        plot(g, r[7], [](float) { return 0.f; }, false);
        plot(g, r[7], [&](float x) {
            const float f = 20 * std::pow(1000.f, x), l = 1 / (1 + (f / 250) * (f / 250)), h = 1 - 1 / (1 + (f / 4000) * (f / 4000));
            return (v(EQLO) * l + v(EQHI) * h) / 20;
        });
    }
    std::array<Component*, 5> overlays() { return { &curve, &browser, &wtEdit, &filtEdit, &specEdit }; }
    void extras(Graphics& g) {
        g.setColour(grey); g.setFont(10.f); g.drawText("GAIN", 658, 36, 38, 12, Justification::centred);
        g.drawImageAt(spectro, 826, 6);
        g.setColour(paper); g.fillRect(698, 6, 122, 40);
        Path sc; const int at = proc.ringPos;
        for (int x = 0; x < 120; ++x) {
            const float y = 26 - jlimit(-1.f, 1.f, proc.ring[(at + x * 8) % 1024].load()) * 18;
            if (x == 0) sc.startNewSubPath(699, y); else sc.lineTo(699.f + x, y);
        }
        glow(g, sc, 1.2f);
        for (int i = 0; i < 4; ++i) {
            const Rectangle<float> r(26.f + i * 236, 598, 200, 32); box(g, r);
            const int type = (int) proc.s.v(LFO + i * 4);
            auto val = [&](float ph) { return type == 5 ? proc.s.curve[i][jlimit(0, 255, int(ph * 255))].load()
                : type == 4 ? std::sin((std::floor(ph * 8) + 1) * 12.9f) : shape(type, ph); };
            Path path;
            for (int x = 0; x <= 200; ++x) { const float y = r.getCentreY() - val(x / 201.f) * 14; if (x == 0) path.startNewSubPath(r.getX(), y); else path.lineTo(r.getX() + x, y); }
            under(g, path, r.getX(), r.getX() + 200, r.getY(), r.getBottom()); glow(g, path, 1.5f);
            const float ph = proc.s.visPh[i];
            for (int k = 10; k > 0; --k) {
                const float back = ph - k * .012f; if (back < 0) continue;
                g.setColour(cyan.withAlpha(.4f * (1 - k / 11.f))); g.fillEllipse(r.getX() + back * 200 - 2, r.getCentreY() - val(back) * 14 - 2, 4, 4);
            }
            dot(g, r.getX() + ph * 200, r.getCentreY() - val(ph) * 14, 3);
        }
        if (page == 1) fxGraphics(g);
        if (page == 3) {
            const Rectangle<float> top(28, 124, 432, 78), low(28, 378, 432, 110); box(g, top); box(g, low);
            float f[2048] {}; for (int i = 0; i < 1024; ++i) f[i] = proc.s.spec[3].at(1, 0)[i * 2];
            plot(g, low, [&](float x) { return f[jmin(1023, int(x * 1023))] * .9f; });
            fft.performFrequencyOnlyForwardTransform(f);
            for (int h = 1; h <= 72; ++h) { const float m = jlimit(.02f, 1.f, std::sqrt(f[h] / 400)) * 76; bar(g, top.getX() + (h - 1) * 6, top.getBottom() - m, 0, m, 3, h / 72.f); }
        }
        if (page != 0) return;
        box(g, fRect); g.setFont(9.f);
        for (float hz : { 100.f, 1000.f, 10000.f }) {
            const float x = fRect.getX() + std::log(hz / 20) / std::log(1000.f) * fRect.getWidth();
            g.setColour(white.withAlpha(.07f)); g.drawVerticalLine((int) x, fRect.getY(), fRect.getBottom());
            g.setColour(grey.withAlpha(.7f)); g.drawText(hz < 1000 ? "100" : hz < 5000 ? "1k" : "10k", (int) x + 3, (int) fRect.getY(), 26, 10, Justification::centredLeft);
        }
        g.setColour(white.withAlpha(.07f)); g.drawHorizontalLine(int(fRect.getBottom() - .6f * fRect.getHeight()), fRect.getX(), fRect.getRight());
        for (int pass = 0; pass < 3; ++pass) {
            const int k = (filtSel + 1 + pass) % 3, type = (int) proc.s.v(k == 0 ? FTYPE : k == 1 ? F2TYPE : F3TYPE); Path path;
            const float cf = jmax(20.f, proc.s.visCut[k].load());
            for (int x = 0; x <= 356; ++x) {
                const float a = Multi::response(type, 20 * std::pow(1000.f, x / 356.f), cf, proc.s.visRes[k], proc.s.drawn[k]);
                const float db = jlimit(-36.f, 24.f, 20 * std::log10(a + 1.0e-5f)), y = fRect.getBottom() - (db + 36) / 60 * fRect.getHeight();
                if (x == 0) path.startNewSubPath(fRect.getX(), y); else path.lineTo(fRect.getX() + x, y);
            }
            if (k == filtSel) { under(g, path, fRect.getX(), fRect.getRight(), fRect.getY(), fRect.getBottom()); glow(g, path); }
            else { g.setColour(grey.withAlpha(.35f)); g.strokePath(path, PathStrokeType(1)); }
        }
        g.setColour(white);
        g.fillEllipse(fRect.getX() + std::log(proc.s.v(fcut()) / 20) / std::log(1000.f) * fRect.getWidth() - 4, fRect.getBottom() - proc.s.v(fres()) * fRect.getHeight() - 4, 8, 8);
        box(g, eRect); g.setColour(white.withAlpha(.06f)); for (int i = 1; i < 4; ++i) g.drawHorizontalLine(int(eRect.getY() + eRect.getHeight() * i / 4), eRect.getX(), eRect.getRight());
        const auto p = envPoints(); Path env;
        env.startNewSubPath(eRect.getX(), eRect.getBottom()); for (auto& q : p) env.lineTo(q);
        under(g, env, eRect.getX(), p[3].x, eRect.getY(), eRect.getBottom()); glow(g, env);
        for (int i : { 0, 1, 3 }) dot(g, p[(size_t) i].x, p[(size_t) i].y, 4);
        const float level = proc.s.visEnv[envSel];
        g.setColour(white.withAlpha(.4f)); g.drawHorizontalLine(int(eRect.getBottom() - level * eRect.getHeight()), eRect.getX(), eRect.getRight());
    }
    void paint(Graphics& g) override {
        paintAll(g);
        if (fade < 1) { g.setColour(paper.withAlpha((1 - fade) * .8f)); g.fillRect(0, 56, 960, 452); }
    }
    void paintAll(Graphics& g) {
        g.setGradientFill(ColourGradient(Colour(0xff10203a), 480, 0, paper, 480, 620, true)); g.fillAll();
        g.setGradientFill(ColourGradient(Colour(0xff0b0f18), 0, 0, Colour(0xff121a29), 0, 52, false)); g.fillRect(0, 0, getWidth(), 52);
        ColourGradient line(red.withAlpha(0.f), 0, 51, red.withAlpha(0.f), 960, 51, false); line.addColour(.5 + .32 * std::sin(clock * .6f), cyan.withAlpha(jlimit(.35f, 1.f, .35f + level)));
        g.setGradientFill(line); g.fillRect(0, 51, getWidth(), 1);
        g.setColour(red.withAlpha(jmin(.35f, level * .5f))); g.fillRect(0, 48, getWidth(), 3);
        const Rectangle<float> pill(tabX, 13, tabW, 26);
        g.setColour(red.withAlpha(.18f)); g.fillRoundedRectangle(pill.expanded(3), 9);
        g.setGradientFill(ColourGradient(red.brighter(.15f), 0, 13, red.darker(.2f), 0, 39, false)); g.fillRoundedRectangle(pill, 6);
        g.setGradientFill(ColourGradient(white, 14, 0, cyan, 134, 0, false)); g.setFont(Font(FontOptions(22.f, Font::bold))); g.drawText("CRIMSON", 14, 0, 124, 52, Justification::centredLeft);
        g.setFont(Font(FontOptions(11.5f, Font::bold)));
        for (auto& pn : panels) {
            if (pn.title.isEmpty() || (pn.page >= 0 && pn.page != page)) continue;
            g.setGradientFill(ColourGradient(card.brighter(.07f), 0, (float) pn.area.getY(), card.darker(.25f), 0, (float) pn.area.getBottom(), false));
            g.fillRoundedRectangle(pn.area.toFloat(), 10);
            const size_t pi = (size_t) (&pn - panels.data()); const float lit = pi < cardGlow.size() ? cardGlow[pi] : 0.f;
            g.setColour(pale.interpolatedWith(red, lit * .6f)); g.drawRoundedRectangle(pn.area.toFloat().reduced(.5f), 10, 1);
            g.setGradientFill(ColourGradient(white.withAlpha(.1f + lit * .08f), (float) pn.area.getCentreX(), 0, white.withAlpha(0.f), (float) pn.area.getX() + 12, 0, true));
            g.fillRect(pn.area.getX() + 12, pn.area.getY() + 1, pn.area.getWidth() - 24, 1);
            dot(g, pn.area.getX() + 12.f, pn.area.getY() + 15.f, 2);
            g.setColour(grey.interpolatedWith(white, .45f + lit * .55f)); g.drawText(pn.title.toUpperCase(), pn.area.getX() + 19, pn.area.getY() + 6, 180, 18, Justification::centredLeft);
        }
        extras(g);
        if (page != 0) return;
        const auto offLabel = [&](int o) { // oscillators at zero level are dimmed so you can see what is making sound
            const float x0 = 22.f + o * 314; if (proc.s.v(oscBase(o) + 7) > .001f || proc.s.src[oscBase(o) + 7].load() > 0) return;
            g.setColour(card.withAlpha(.6f)); g.fillRoundedRectangle(x0, 120, 288, 82, 8);
            g.setColour(grey); g.setFont(10.f); g.drawText("OFF: turn up Level", (int) x0 + 150, 186, 132, 13, Justification::centredRight);
        };
        struct AtEnd { std::function<void()> f; ~AtEnd() { f(); } } finish { [&] { for (int o = 0; o < 3; ++o) offLabel(o); } };
        for (int o = 0; o < 3; ++o) {
            const float x0 = 22.f + o * 314, mid = 161;
            g.setColour(paper); g.fillRoundedRectangle(x0, 120, 288, 82, 8);
            const int kind = proc.s.kind(o);
            if (kind >= 2) {
                const auto clip = proc.s.clip[o]; g.setFont(12.f);
                if (clip == nullptr) { g.setColour(grey); g.drawText("Load a sample to start", (int) x0, 120, 288, 82, Justification::centred); continue; }
                const int len = clip->getNumSamples(); const float pos = proc.s.visPos[o], amt = proc.s.visWarp[o];
                const float wide = kind == 2 ? (amt > .001f ? amt : 1 - pos) : proc.s.v(oscBase(o) + 6) * .3f;
                g.setColour(red.withAlpha(.2f)); g.fillRect(jmax(x0, x0 + (kind == 2 ? pos : pos - wide) * 288), 120.f, jmin(288.f, (kind == 2 ? wide : wide * 2) * 288), 82.f);
                for (int x = 0; x < 288; x += 2) {
                    float peak = .01f; for (int j = 0; j < 12; ++j) peak = jmax(peak, std::abs(clip->getSample(0, jmin(len - 1, int((x + j / 6.f) / 288 * len)))));
                    g.setColour(red.interpolatedWith(cyan, x / 288.f)); g.fillRect(x0 + x, mid - peak * 36, 1.3f, peak * 72);
                }
                g.setColour(white); g.fillRect(x0 + pos * 287, 120.f, 1.5f, 82.f);
                continue;
            }
            const Table& t = kind == 1 ? proc.s.spectralSource(o) : proc.s.table(o);
            const int type = kind == 1 ? 0 : (int) proc.s.v(oscBase(o) + 1);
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
            Path live = trace(pos, proc.s.visWarp[o], pos * 35, 10 - pos * 20);
            if (kind == 1) {
                live.clear(); const float* f = proc.s.spec[(size_t) o].at(1, 2);
                for (int x = 0; x <= 232; ++x) { const float px = x0 + 10 + pos * 35 + x, y = mid + 10 - pos * 20 - f[x * 2047 / 232] * 24; if (x == 0) live.startNewSubPath(px, y); else live.lineTo(px, y); }
            }
            glow(g, live);
            if (kind == 1) { g.setColour(grey); g.setFont(10.f); g.drawText("Click for spectral editor", (int) x0 + 6, 122, 200, 13, Justification::centredLeft); }
        }
    }
};
// resizable window: scales the whole interface and remembers its size
struct MainView : AudioProcessorEditor {
    Crimson& proc; Editor ui; bool ready = false;
    static PropertiesFile::Options options() {
        PropertiesFile::Options o;
        o.applicationName = "Crimson"; o.folderName = "Crimson"; o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support";
        return o;
    }
    MainView(Crimson& c) : AudioProcessorEditor(c), proc(c), ui(c) {
        // read the saved size first: setting the limits below resizes the window
        int w = proc.uiWidth;
        if (w == 0) { PropertiesFile file(options()); w = file.getIntValue("width", 960); }
        w = jlimit(640, 1920, w);
        addAndMakeVisible(ui);
        setResizable(true, true);
        setResizeLimits(640, 515, 1920, 1544);
        getConstrainer()->setFixedAspectRatio(960.0 / 772.0);
        ready = true;
        setSize(w, roundToInt(w * 772.0 / 960.0));
    }
    ~MainView() override {
        PropertiesFile file(options());
        file.setValue("width", proc.uiWidth);
        file.saveIfNeeded();
    }
    void paint(Graphics& g) override { g.fillAll(paper); }
    void resized() override {
        ui.setTransform(AffineTransform::scale(getWidth() / 960.f, getHeight() / 772.f));
        if (ready) proc.uiWidth = getWidth();
    }
};
AudioProcessorEditor* Crimson::createEditor() { return new MainView(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Crimson(); }
