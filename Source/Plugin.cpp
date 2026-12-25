#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
using namespace juce;

// parameter indices: two oscillators of 8, then the rest
enum { OSC=0, SUB=16, NOISE, FTYPE, CUT, RES, FENV, ENV=22, LFO=30, DRIVE=46, CHORUS, DMIX, DTIME, DFB, VERB, GAIN, NUM };
struct Def { String id, name; float lo, hi, def, mid; StringArray choices; bool whole; };

static const std::vector<Def>& defs() {
    static const std::vector<Def> all = [] {
        std::vector<Def> d;
        auto k = [&](String id, String n, float lo, float hi, float def, float mid = 0, bool whole = false) { d.push_back({ id, n, lo, hi, def, mid, {}, whole }); };
        auto c = [&](String id, String n, StringArray items, int def) { d.push_back({ id, n, 0, float(items.size() - 1), float(def), 0, items, true }); };
        for (int o = 0; o < 2; ++o) {
            String x = o ? "b" : "a";
            c(x+"Tab", "Table", { "Basic Shapes", "Pulse Width", "Harmonics", "User WAV" }, o);
            c(x+"Warp", "Warp", { "Warp Off", "Bend", "Sync", "Mirror" }, 0);
            k(x+"Pos", "Position", 0, 1, .66f); k(x+"WAmt", "Warp", 0, 1, 0); k(x+"Semi", "Semi", -24, 24, o ? -12.f : 0.f, 0, true);
            k(x+"Uni", "Unison", 1, 7, o ? 1.f : 3.f, 0, true); k(x+"Det", "Detune", 0, 1, .2f); k(x+"Lvl", "Level", 0, 1, o ? 0.f : .8f);
        }
        k("sub", "Sub", 0, 1, 0); k("noise", "Noise", 0, 1, 0);
        c("fType", "Type", { "Low 12", "Band 12", "High 12", "Low 24" }, 0);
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
static std::shared_ptr<const Table> builtIn(int which) {
    static const auto make = [](int w) {
        const int frames = w == 0 ? 4 : 8;
        std::vector<float> r((size_t) frames * Table::N);
        for (int f = 0; f < frames; ++f) for (int i = 0; i < Table::N; ++i) {
            const float p = float(i) / Table::N;
            r[(size_t) (f * Table::N + i)] = w == 0 ? shape(f, p) : w == 1 ? (p < .5f - f * .064f ? 1.f : -1.f)
                                            : shape(0, p) + .7f * shape(0, std::fmod(p * (f + 1), 1.f));
        }
        return std::make_shared<const Table>(r);
    };
    static const std::shared_ptr<const Table> t[3] = { make(0), make(1), make(2) };
    return t[which];
}

struct Shared { std::vector<std::atomic<float>*> p; std::shared_ptr<const Table> user[2];
    std::atomic<float> curve[4][256];
    std::vector<RangedAudioParameter*> param;
    std::atomic<int> src[NUM] {}; std::atomic<float> depth[NUM] {};
    float mv(int i, const float* lv) const {
        const int r = src[i].load(); if (r < 1 || r > 4) return v(i);
        auto* q = param[(size_t) i];
        return q->convertFrom0to1(jlimit(0.f, 1.f, q->convertTo0to1(v(i)) + lv[r - 1] * depth[i].load()));
    }
    float v(int i) const { return p[(size_t) i]->load(); }
    const Table& table(int o) const { const int t = (int) v(o * 8); if (t == 3) return user[o] ? *user[o] : *builtIn(0); return *builtIn(t); }
};

struct Sound : SynthesiserSound { bool appliesToNote(int) override { return true; } bool appliesToChannel(int) override { return true; } };

struct Voice : SynthesiserVoice {
    const Shared& s; ADSR amp, mod; dsp::StateVariableTPTFilter<float> f1, f2; Random rng;
    float ph[2][7] {}, subPh = 0, lfoPh[4] {}, held[4] {}, last[4] {}, vel = 0, bend = 0; int note = 60;
    Voice(const Shared& sh) : s(sh) {}
    bool canPlaySound(SynthesiserSound*) override { return true; }
    void prepare(double sr) { amp.setSampleRate(sr); mod.setSampleRate(sr); f1.prepare({ sr, 512, 2 }); f2.prepare({ sr, 512, 2 }); }
    void startNote(int n, float velocity, SynthesiserSound*, int wheel) override {
        note = n; vel = velocity; pitchWheelMoved(wheel); subPh = 0;
        for (auto& x : lfoPh) x = 0;
        for (auto& x : held) x = rng.nextFloat() * 2 - 1;
        for (auto& o : ph) for (auto& x : o) x = rng.nextFloat();
        amp.reset(); mod.reset(); f1.reset(); f2.reset(); amp.noteOn(); mod.noteOn();
    }
    void stopNote(float, bool tail) override { if (tail) { amp.noteOff(); mod.noteOff(); } else { amp.reset(); clearCurrentNote(); } }
    void pitchWheelMoved(int w) override { bend = 2.f * (w - 8192) / 8192.f; }
    void controllerMoved(int, int) override {}
    static float warp(int type, float a, float p) {
        if (type == 1) return p / (p + (1 + a * 7) * (1 - p));
        if (type == 2) { const float x = p * (1 + a * 7); return x - std::floor(x); }
        if (type == 3) return p + a * ((p < .5f ? p * 2 : 2 - p * 2) * .999f - p);
        return p;
    }
    void renderNextBlock(AudioBuffer<float>& out, int start, int num) override {
        if (!isVoiceActive()) return;
        const double sr = getSampleRate();
        auto mv = [&](int i) { return s.mv(i, last); };
        amp.setParameters({ mv(ENV), mv(ENV+1), mv(ENV+2), mv(ENV+3) });
        mod.setParameters({ mv(ENV+4), mv(ENV+5), mv(ENV+6), mv(ENV+7) });
        const int type = (int) mv(FTYPE);
        f1.setType((dsp::StateVariableTPTFilterType) (type == 3 ? 0 : type));
        f1.setResonance(.707f + mv(RES) * 8); f2.setResonance(.707f);
        for (int n = 0; n < num; ) {
            const int chunk = jmin(16, num - n);
            float m[8] {};
            for (int i = 0; i < 4; ++i) {
                const int b = LFO + i * 4;
                const int sh = (int) mv(b);
                const float val = sh == 4 ? held[i] : sh == 5 ? s.curve[i][jlimit(0, 255, int(lfoPh[i] * 256))].load() : shape(sh, lfoPh[i]);
                last[i] = val * mv(b+3);
                m[(int) mv(b+1)] += last[i];
                lfoPh[i] += float(mv(b+2) * chunk / sr);
                if (lfoPh[i] >= 1) { lfoPh[i] -= std::floor(lfoPh[i]); held[i] = rng.nextFloat() * 2 - 1; }
            }
            auto hz = [](float x) { return 440.f * std::pow(2.f, (x - 69) / 12.f); };
            const float pitch = note + bend + m[4] * 2;
            struct Osc { const Table* t; float pos, amt, lvl, inc[7], l[7], r[7]; int count, mip, type; } os[2];
            for (int o = 0; o < 2; ++o) {
                const int b = o * 8; auto& q = os[o];
                q.t = &s.table(o); q.type = (int) mv(b+1);
                q.pos = jlimit(0.f, 1.f, mv(b+2) + m[1+o]); q.amt = jlimit(0.f, 1.f, mv(b+3) + m[5+o]);
                q.count = (int) mv(b+5); q.lvl = mv(b+7) / std::sqrt((float) q.count);
                const float base = pitch + std::round(mv(b+4));
                q.mip = Table::level(hz(base + .5f) * (q.type == 2 ? 1 + q.amt * 7 : 1.f), sr);
                for (int u = 0; u < q.count; ++u) {
                    const float spread = q.count > 1 ? 2.f * u / (q.count - 1) - 1 : 0;
                    q.inc[u] = float(hz(base + spread * mv(b+6) * .5f) / sr);
                    q.l[u] = std::sqrt(.5f * (1 - spread * .8f)); q.r[u] = std::sqrt(.5f * (1 + spread * .8f));
                }
            }
            const float subInc = float(hz(pitch - 12) / sr), vol = jlimit(0.f, 2.f, 1 + m[7]);
            for (int i = 0; i < chunk; ++i, ++n) {
                float l = 0, r = 0;
                for (int o = 0; o < 2; ++o) {
                    auto& q = os[o];
                    for (int u = 0; u < q.count; ++u) {
                        const float x = q.t->get(q.pos, q.mip, warp(q.type, q.amt, ph[o][u])) * q.lvl;
                        l += x * q.l[u]; r += x * q.r[u];
                        ph[o][u] += q.inc[u]; ph[o][u] -= std::floor(ph[o][u]);
                    }
                }
                const float c = shape(0, subPh) * mv(SUB) * .7f + (rng.nextFloat() * 2 - 1) * mv(NOISE) * .4f;
                subPh += subInc; subPh -= std::floor(subPh);
                const float e = mod.getNextSample();
                if (i == 0) {
                    const float cut = jlimit(20.f, float(sr * .45), mv(CUT) * std::pow(2.f, e * mv(FENV) * 6 + m[3] * 4));
                    f1.setCutoffFrequency(cut); f2.setCutoffFrequency(cut);
                }
                const float g = amp.getNextSample() * vel * vol * .35f;
                float fl = f1.processSample(0, l + c), fr = f1.processSample(1, r + c);
                if (type == 3) { fl = f2.processSample(0, fl); fr = f2.processSample(1, fr); }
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
    AudioProcessorValueTreeState state; Shared s; Synthesiser synth; Reverb reverb; dsp::Chorus<float> chorus;
    AudioBuffer<float> delay; int writePos = 0; float gPh[4] {}, gHeld[4] {}; Random rng; MidiKeyboardState keys;
    Crimson() : AudioProcessor(BusesProperties().withOutput("Out", AudioChannelSet::stereo(), true)),
                state(*this, nullptr, "STATE", layout()) {
        for (auto& d : defs()) { s.p.push_back(state.getRawParameterValue(d.id)); s.param.push_back(state.getParameter(d.id)); }
        for (int i = 0; i < 16; ++i) synth.addVoice(new Voice(s));
        synth.addSound(new Sound()); builtIn(0);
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
        state.state.setProperty(o ? "userB" : "userA", file.getFullPathName(), nullptr);
        return true;
    }
    void prepareToPlay(double sr, int block) override {
        synth.setCurrentPlaybackSampleRate(sr); reverb.setSampleRate(sr);
        chorus.prepare({ sr, (uint32) block, 2 });
        for (int i = 0; i < synth.getNumVoices(); ++i) static_cast<Voice*>(synth.getVoice(i))->prepare(sr);
        delay.setSize(2, int(sr * 2)); delay.clear(); writePos = 0;
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override { return b.getMainOutputChannelSet() == AudioChannelSet::stereo(); }
    void processBlock(AudioBuffer<float>& buf, MidiBuffer& midi) override {
        ScopedNoDenormals nd; buf.clear();
        keys.processNextMidiBuffer(midi, 0, buf.getNumSamples(), true);
        synth.renderNextBlock(buf, midi, 0, buf.getNumSamples());
        float lv[4] {};
        for (int i = 0; i < 4; ++i) {
            const int o = LFO + i * 4, sh = (int) s.v(o);
            const float val = sh == 4 ? gHeld[i] : sh == 5 ? s.curve[i][jlimit(0, 255, int(gPh[i] * 256))].load() : shape(sh, gPh[i]);
            lv[i] = val * s.v(o + 3);
            gPh[i] += float(s.v(o + 2) * buf.getNumSamples() / getSampleRate());
            if (gPh[i] >= 1) { gPh[i] -= std::floor(gPh[i]); gHeld[i] = rng.nextFloat() * 2 - 1; }
        }
        auto fx = [&](int i) { return s.mv(i, lv); };
        const float dr = 1 + fx(DRIVE) * 12, mix = fx(DMIX), fb = fx(DFB);
        const int size = delay.getNumSamples(), time = jlimit(1, size - 1, int(fx(DTIME) * getSampleRate()));
        for (int i = 0; i < buf.getNumSamples(); ++i) {
            for (int c = 0; c < 2; ++c) {
                float x = buf.getSample(c, i);
                if (dr > 1.001f) x = std::tanh(x * dr) / std::tanh(dr);
                const float d = delay.getSample(c, (writePos - time + size) % size);
                delay.setSample(c, writePos, x + d * fb);
                buf.setSample(c, i, x + d * mix);
            }
            writePos = (writePos + 1) % size;
        }
        chorus.setMix(fx(CHORUS) * .5f);
        dsp::AudioBlock<float> block(buf); chorus.process(dsp::ProcessContextReplacing<float>(block));
        Reverb::Parameters rp; rp.wetLevel = fx(VERB) * .5f; rp.dryLevel = .8f; rp.roomSize = .7f;
        reverb.setParameters(rp);
        reverb.processStereo(buf.getWritePointer(0), buf.getWritePointer(1), buf.getNumSamples());
        buf.applyGain(fx(GAIN) * 1.5f);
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
    void setStateInformation(const void* data, int n) override {
        if (auto x = getXmlFromBinary(data, n)) {
            state.replaceState(ValueTree::fromXml(*x));
            for (int i = 0; i < 4; ++i) bake(i, getCurve(i));
            loadRoutes();
            for (int o = 0; o < 2; ++o) {
                const String path = state.state.getProperty(o ? "userB" : "userA").toString();
                if (path.isNotEmpty()) loadTable(o, File(path));
            }
        }
    }
};

static const Colour red(0xffd0102a), white(0xffffffff), paper(0xfff6f2f2), pale(0xffeddcdf), ink(0xff33161a);

struct Flat : LookAndFeel_V4 {
    Flat() {
        setColour(Label::textColourId, ink);
        setColour(Slider::textBoxTextColourId, ink); setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour(ComboBox::backgroundColourId, paper); setColour(ComboBox::textColourId, ink);
        setColour(ComboBox::outlineColourId, pale); setColour(ComboBox::arrowColourId, red);
        setColour(PopupMenu::backgroundColourId, white); setColour(PopupMenu::textColourId, ink);
        setColour(PopupMenu::highlightedBackgroundColourId, red); setColour(PopupMenu::highlightedTextColourId, white);
        setColour(TextButton::buttonColourId, red); setColour(TextButton::textColourOffId, white);
    }
    void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&) override {
        const float r = jmin(w, h) * .5f - 4, cx = x + w * .5f, cy = y + h * .5f, a = a0 + pos * (a1 - a0);
        Path back, value;
        back.addCentredArc(cx, cy, r, r, 0, a0, a1, true); value.addCentredArc(cx, cy, r, r, 0, a0, a, true);
        g.setColour(pale); g.strokePath(back, PathStrokeType(4));
        g.setColour(red); g.strokePath(value, PathStrokeType(4));
        g.setColour(ink); g.drawLine(cx, cy, cx + std::sin(a) * (r - 3), cy - std::cos(a) * (r - 3), 2.5f);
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
        g.fillAll(white); g.setColour(red); g.drawRect(getLocalBounds(), 2);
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

struct ModKnob : Slider {
    std::function<void()> menu;
    ModKnob() : Slider(Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow) {}
    void mouseDown(const MouseEvent& e) override { if (e.mods.isPopupMenu()) menu(); else Slider::mouseDown(e); }
};

struct Editor : AudioProcessorEditor, Timer {
    struct Panel { String title; Rectangle<int> area; int first, count; };
    Crimson& proc; Flat look; std::vector<Panel> panels;
    OwnedArray<Slider> knobs; OwnedArray<ComboBox> boxes; OwnedArray<Label> labels;
    OwnedArray<AudioProcessorValueTreeState::SliderAttachment> sa;
    OwnedArray<AudioProcessorValueTreeState::ComboBoxAttachment> ca;
    TextButton load[2], draw[4]; CurveEditor curve; std::unique_ptr<FileChooser> chooser; MidiKeyboardComponent kb;

    Editor(Crimson& c) : AudioProcessorEditor(c), proc(c), curve(c), kb(c.keys, MidiKeyboardComponent::horizontalKeyboard) {
        setLookAndFeel(&look);
        panels = { {"OSC A",{8,54,372,220},0,8}, {"OSC B",{386,54,372,220},8,8}, {"SUB / NOISE",{764,54,188,220},SUB,2},
            {"FILTER",{8,280,372,120},FTYPE,4}, {"AMP ENVELOPE",{386,280,280,120},ENV,4}, {"FILTER ENVELOPE",{672,280,280,120},ENV+4,4} };
        for (int i = 0; i < 4; ++i) panels.push_back({ "LFO " + String(i + 1), { 8 + i * 237, 406, 233, 130 }, LFO + i * 4, 4 });
        panels.push_back({ "EFFECTS / OUTPUT", { 8, 542, 944, 100 }, DRIVE, 7 });
        for (auto& pn : panels) {
            int nb = 0, nk = 0;
            for (int i = pn.first; i < pn.first + pn.count; ++i) defs()[(size_t) i].choices.isEmpty() ? ++nk : ++nb;
            int b = 0, k = 0; const auto a = pn.area;
            for (int i = pn.first; i < pn.first + pn.count; ++i) {
                const auto& d = defs()[(size_t) i];
                if (!d.choices.isEmpty()) {
                    auto* box = boxes.add(new ComboBox()); box->addItemList(d.choices, 1); addAndMakeVisible(box);
                    ca.add(new AudioProcessorValueTreeState::ComboBoxAttachment(c.state, d.id, *box));
                    const int w = (a.getWidth() - 12) / nb;
                    box->setBounds(a.getX() + 6 + b++ * w, a.getY() + 22, w - 4, 22);
                } else {
                    auto* s = new ModKnob(); knobs.add(s);
                    s->setTextBoxStyle(Slider::TextBoxBelow, false, 56, 14); addAndMakeVisible(s);
                    sa.add(new AudioProcessorValueTreeState::SliderAttachment(c.state, d.id, *s));
                    auto* lab = labels.add(new Label({}, d.name)); lab->setJustificationType(Justification::centred);
                    lab->setFont(12.f); addAndMakeVisible(lab);
                    showRoute(*lab, i);
                    s->menu = [this, s, lab, i] { routeMenu(*s, *lab, i); };
                    const int w = a.getWidth() / nk, x = a.getX() + k++ * w, y = a.getBottom() - 76;
                    lab->setBounds(x, y, w, 12); s->setBounds(x, y + 12, w, 62);
                }
            }
        }
        for (int o = 0; o < 2; ++o) {
            load[o].setButtonText("Load WAV"); addAndMakeVisible(load[o]);
            load[o].setBounds(o * 378 + 286, 57, 88, 17);
            load[o].onClick = [this, o] {
                chooser = std::make_unique<FileChooser>("Choose a wavetable", File(), "*.wav;*.aif;*.aiff");
                chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, o](const FileChooser& fc) {
                    if (proc.loadTable(o, fc.getResult()))
                        proc.state.getParameter(o ? "bTab" : "aTab")->setValueNotifyingHost(1.f);
                });
            };
        }
        kb.setColour(MidiKeyboardComponent::keyDownOverlayColourId, red);
        addAndMakeVisible(kb); kb.setBounds(8, 650, 944, 60);
        for (int i = 0; i < 4; ++i) {
            draw[i].setButtonText("Draw"); addAndMakeVisible(draw[i]);
            draw[i].setBounds(8 + i * 237 + 171, 409, 56, 17);
            draw[i].onClick = [this, i] {
                auto* p = proc.state.getParameter("l" + String(i + 1) + "Shape");
                p->setValueNotifyingHost(1.f);
                curve.open(i);
            };
        }
        addChildComponent(curve); curve.setBounds(80, 90, 800, 520);
        setSize(960, 716); startTimerHz(30);
    }
    void showRoute(Label& lab, int i) {
        const int r = proc.s.src[i];
        lab.setText(defs()[(size_t) i].name + (r > 0 ? " [L" + String(r) + "]" : String()), dontSendNotification);
        lab.setColour(Label::textColourId, r > 0 ? red : ink);
    }
    void routeMenu(Component& knob, Label& lab, int i) {
        static const float amounts[6] = { 1.f, .5f, .25f, -.25f, -.5f, -1.f };
        PopupMenu m;
        for (int l = 0; l < 4; ++l) {
            PopupMenu sub;
            for (int k = 0; k < 6; ++k) sub.addItem(l * 10 + k + 1, String(roundToInt(amounts[k] * 100)) + "%");
            m.addSubMenu("LFO " + String(l + 1), sub);
        }
        m.addItem(99, "Remove LFO", proc.s.src[i] > 0);
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(&knob), [safe = Component::SafePointer<Editor>(this), &lab, i](int id) {
            if (safe == nullptr || id == 0) return;
            if (id == 99) safe->proc.setRoute(i, 0, 0);
            else safe->proc.setRoute(i, (id - 1) / 10 + 1, amounts[(id - 1) % 10]);
            safe->showRoute(lab, i);
        });
    }
    ~Editor() override { setLookAndFeel(nullptr); }
    void timerCallback() override { repaint(0, 100, 764, 96); }
    void paint(Graphics& g) override {
        g.fillAll(paper);
        g.setColour(red); g.fillRect(0, 0, getWidth(), 46);
        g.setColour(white); g.setFont(24.f); g.drawText("CRIMSON", 16, 0, 300, 46, Justification::centredLeft);
        g.setFont(13.f);
        for (auto& pn : panels) {
            g.setColour(white); g.fillRoundedRectangle(pn.area.toFloat(), 8);
            g.setColour(red); g.drawText(pn.title, pn.area.getX() + 10, pn.area.getY() + 3, 200, 17, Justification::centredLeft);
        }
        for (int o = 0; o < 2; ++o) {
            const float x0 = 14.f + o * 378, mid = 150;
            g.setColour(paper); g.fillRoundedRectangle(x0, 102, 360, 94, 6);
            const Table& t = proc.s.table(o); Path path;
            for (int x = 0; x <= 340; ++x) {
                const float ph = Voice::warp((int) proc.s.v(o * 8 + 1), proc.s.v(o * 8 + 3), x / 341.f);
                const float y = mid - t.get(proc.s.v(o * 8 + 2), 2, ph) * 40;
                if (x == 0) path.startNewSubPath(x0 + 10, y); else path.lineTo(x0 + 10 + x, y);
            }
            g.setColour(red); g.strokePath(path, PathStrokeType(2));
        }
    }
};
AudioProcessorEditor* Crimson::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Crimson(); }
