#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
using namespace juce;

enum P { aPos,aSemi,aUni,aDet,aLvl, bPos,bSemi,bUni,bDet,bLvl, sub,noise, fType,cut,res,fEnv,
         eA,eD,eS,eR, mA,mD,mS,mR, lRate,lDest,lAmt, drive,dMix,dTime,dFb,verb, gain, NUM };
struct Def { const char* id; const char* name; float lo, hi, def, mid; };
static const Def defs[NUM] = {
 {"aPos","Position",0,1,.66f,0},{"aSemi","Semi",-24,24,0,0},{"aUni","Unison",1,7,3,0},{"aDet","Detune",0,1,.2f,0},{"aLvl","Level",0,1,.8f,0},
 {"bPos","Position",0,1,1,0},{"bSemi","Semi",-24,24,-12,0},{"bUni","Unison",1,7,1,0},{"bDet","Detune",0,1,.2f,0},{"bLvl","Level",0,1,0,0},
 {"sub","Sub",0,1,0,0},{"noise","Noise",0,1,0,0},
 {"fType","Type",0,2,0,0},{"cut","Cutoff",20,20000,6000,1000},{"res","Reso",0,1,.15f,0},{"fEnv","Env Amt",-1,1,.2f,0},
 {"eA","Attack",.001f,8,.005f,.5f},{"eD","Decay",.001f,8,.3f,.5f},{"eS","Sustain",0,1,.8f,0},{"eR","Release",.001f,8,.2f,.5f},
 {"mA","Attack",.001f,8,.005f,.5f},{"mD","Decay",.001f,8,.5f,.5f},{"mS","Sustain",0,1,.2f,0},{"mR","Release",.001f,8,.3f,.5f},
 {"lRate","Rate",.02f,30,2,2},{"lDest","Target",0,2,0,0},{"lAmt","Amount",0,1,0,0},
 {"drive","Drive",0,1,0,0},{"dMix","Delay",0,1,0,0},{"dTime","Time",.02f,1.5f,.35f,.3f},{"dFb","Feedback",0,.9f,.35f,0},{"verb","Reverb",0,1,.1f,0},
 {"gain","Gain",0,1,.5f,0}};

// 4 morphable frames (sine, triangle, saw, square), band-limited per octave
struct Tables {
    static constexpr int N = 2048, L = 11;
    float t[4][L][N + 1] {};
    Tables() {
        std::vector<float> s(N);
        for (int i = 0; i < N; ++i) s[i] = std::sin(MathConstants<float>::twoPi * i / N);
        for (int f = 0; f < 4; ++f) for (int l = 0; l < L; ++l) {
            for (int h = 1; h <= (1024 >> l) && h < N / 2; ++h) {
                bool odd = h & 1; float a = 0;
                if (f == 0) a = h == 1 ? 1.f : 0.f;
                if (f == 1 && odd) a = .81f / float(h * h) * ((h / 2) & 1 ? -1.f : 1.f);
                if (f == 2) a = .6f / h;
                if (f == 3 && odd) a = 1.f / h;
                if (a != 0) for (int i = 0; i < N; ++i) t[f][l][i] += a * s[(i * h) & (N - 1)];
            }
            t[f][l][N] = t[f][l][0];
        }
    }
    float get(float pos, int l, float ph) const {
        float x = ph * N, fp = pos * 3; int i = (int) x, f = jmin((int) fp, 2);
        float fr = x - i, m = fp - f;
        float a = t[f][l][i] + fr * (t[f][l][i + 1] - t[f][l][i]);
        float b = t[f + 1][l][i] + fr * (t[f + 1][l][i + 1] - t[f + 1][l][i]);
        return a + m * (b - a);
    }
    static int level(float hz, double sr) {
        int l = 0; while (l < L - 1 && (1024 >> l) * hz > sr * .5) ++l; return l;
    }
};
static const Tables& tables() { static const Tables t; return t; }
using Params = std::array<std::atomic<float>*, NUM>;

struct Sound : SynthesiserSound { bool appliesToNote(int) override { return true; } bool appliesToChannel(int) override { return true; } };

struct Voice : SynthesiserVoice {
    const Params& p; ADSR amp, mod; dsp::StateVariableTPTFilter<float> filt; Random rng;
    float ph[2][7] {}, subPh = 0, lfoPh = 0, vel = 0, bend = 0; int note = 60;
    Voice(const Params& params) : p(params) {}
    float v(int i) const { return p[i]->load(); }
    bool canPlaySound(SynthesiserSound*) override { return true; }
    void prepare(double sr) { amp.setSampleRate(sr); mod.setSampleRate(sr); filt.prepare({ sr, 512, 2 }); }
    void startNote(int n, float velocity, SynthesiserSound*, int wheel) override {
        note = n; vel = velocity; pitchWheelMoved(wheel); lfoPh = subPh = 0;
        for (auto& o : ph) for (auto& x : o) x = rng.nextFloat();
        amp.reset(); mod.reset(); filt.reset(); amp.noteOn(); mod.noteOn();
    }
    void stopNote(float, bool tail) override {
        if (tail) { amp.noteOff(); mod.noteOff(); } else { amp.reset(); clearCurrentNote(); }
    }
    void pitchWheelMoved(int w) override { bend = 2.f * (w - 8192) / 8192.f; }
    void controllerMoved(int, int) override {}
    void renderNextBlock(AudioBuffer<float>& out, int start, int num) override {
        if (!isVoiceActive()) return;
        const double sr = getSampleRate(); const auto& tb = tables();
        amp.setParameters({ v(eA), v(eD), v(eS), v(eR) }); mod.setParameters({ v(mA), v(mD), v(mS), v(mR) });
        filt.setType((dsp::StateVariableTPTFilterType) (int) v(fType));
        filt.setResonance(.707f + v(res) * 8);
        for (int n = 0; n < num; ) {
            const int chunk = jmin(16, num - n);
            const float lfo = std::sin(MathConstants<float>::twoPi * lfoPh) * v(lAmt);
            lfoPh = std::fmod(lfoPh + float(v(lRate) * chunk / sr), 1.f);
            const int dest = (int) v(lDest);
            const float pitch = note + bend + (dest == 2 ? lfo * 2 : 0);
            auto hz = [](float m) { return 440.f * std::pow(2.f, (m - 69) / 12.f); };
            struct Osc { float pos, lvl, inc[7], l[7], r[7]; int count, mip; } os[2];
            for (int o = 0; o < 2; ++o) {
                const int b = o * 5; auto& s = os[o];
                s.pos = jlimit(0.f, 1.f, v(aPos + b) + (dest == 0 ? lfo : 0));
                s.count = (int) v(aUni + b); s.lvl = v(aLvl + b) / std::sqrt((float) s.count);
                const float base = pitch + std::round(v(aSemi + b));
                s.mip = Tables::level(hz(base + .5f), sr);
                for (int u = 0; u < s.count; ++u) {
                    const float spread = s.count > 1 ? 2.f * u / (s.count - 1) - 1 : 0;
                    s.inc[u] = float(hz(base + spread * v(aDet + b) * .5f) / sr);
                    s.l[u] = std::sqrt(.5f * (1 - spread * .8f)); s.r[u] = std::sqrt(.5f * (1 + spread * .8f));
                }
            }
            const float subInc = float(hz(pitch - 12) / sr);
            for (int i = 0; i < chunk; ++i, ++n) {
                float l = 0, r = 0;
                for (int o = 0; o < 2; ++o) {
                    auto& s = os[o];
                    for (int u = 0; u < s.count; ++u) {
                        const float x = tb.get(s.pos, s.mip, ph[o][u]) * s.lvl;
                        l += x * s.l[u]; r += x * s.r[u];
                        ph[o][u] += s.inc[u]; ph[o][u] -= std::floor(ph[o][u]);
                    }
                }
                const float c = std::sin(MathConstants<float>::twoPi * subPh) * v(sub) * .7f
                              + (rng.nextFloat() * 2 - 1) * v(noise) * .4f;
                subPh += subInc; subPh -= std::floor(subPh);
                const float e = mod.getNextSample();
                if (i == 0) {
                    const float oct = e * v(fEnv) * 6 + (dest == 1 ? lfo * 4 : 0);
                    filt.setCutoffFrequency(jlimit(20.f, float(sr * .45), v(cut) * std::pow(2.f, oct)));
                }
                const float g = amp.getNextSample() * vel * .35f;
                out.addSample(0, start + n, filt.processSample(0, l + c) * g);
                out.addSample(1, start + n, filt.processSample(1, r + c) * g);
            }
            if (!amp.isActive()) { clearCurrentNote(); break; }
        }
    }
};

static AudioProcessorValueTreeState::ParameterLayout layout() {
    AudioProcessorValueTreeState::ParameterLayout l;
    for (int i = 0; i < NUM; ++i) {
        const auto& d = defs[i]; ParameterID id { d.id, 1 };
        String full = String(d.id) + " " + d.name;
        if (i == fType) l.add(std::make_unique<AudioParameterChoice>(id, full, StringArray { "Low", "Band", "High" }, 0));
        else if (i == lDest) l.add(std::make_unique<AudioParameterChoice>(id, full, StringArray { "WT Pos", "Cutoff", "Pitch" }, 0));
        else {
            const bool whole = i == aSemi || i == bSemi || i == aUni || i == bUni;
            NormalisableRange<float> range(d.lo, d.hi, whole ? 1.f : 0.f);
            if (d.mid > 0) range.setSkewForCentre(d.mid);
            l.add(std::make_unique<AudioParameterFloat>(id, full, range, d.def,
                AudioParameterFloatAttributes().withStringFromValueFunction([whole](float x, int) { return String(x, whole ? 0 : 2); })));
        }
    }
    return l;
}

struct Crimson : AudioProcessor {
    AudioProcessorValueTreeState state; Params p {}; Synthesiser synth; Reverb reverb;
    AudioBuffer<float> delay; int writePos = 0; MidiKeyboardState keys;
    Crimson() : AudioProcessor(BusesProperties().withOutput("Out", AudioChannelSet::stereo(), true)),
                state(*this, nullptr, "STATE", layout()) {
        for (int i = 0; i < NUM; ++i) p[i] = state.getRawParameterValue(defs[i].id);
        for (int i = 0; i < 16; ++i) synth.addVoice(new Voice(p));
        synth.addSound(new Sound()); tables();
    }
    void prepareToPlay(double sr, int) override {
        synth.setCurrentPlaybackSampleRate(sr); reverb.setSampleRate(sr);
        for (int i = 0; i < synth.getNumVoices(); ++i) static_cast<Voice*>(synth.getVoice(i))->prepare(sr);
        delay.setSize(2, int(sr * 2)); delay.clear(); writePos = 0;
    }
    void releaseResources() override {}    
bool isBusesLayoutSupported(const BusesLayout& b) const override { return b.getMainOutputChannelSet() == AudioChannelSet::stereo(); }
    void processBlock(AudioBuffer<float>& buf, MidiBuffer& midi) override {
        ScopedNoDenormals nd; buf.clear();
        keys.processNextMidiBuffer(midi, 0, buf.getNumSamples(), true);
        synth.renderNextBlock(buf, midi, 0, buf.getNumSamples());
        const float dr = 1 + p[drive]->load() * 12, mix = p[dMix]->load(), fb = p[dFb]->load();
        const int size = delay.getNumSamples(), time = jlimit(1, size - 1, int(p[dTime]->load() * getSampleRate()));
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
        Reverb::Parameters rp; rp.wetLevel = p[verb]->load() * .5f; rp.dryLevel = .8f; rp.roomSize = .7f;
        reverb.setParameters(rp);
        reverb.processStereo(buf.getWritePointer(0), buf.getWritePointer(1), buf.getNumSamples());
        buf.applyGain(p[gain]->load() * 1.5f);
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
    void setStateInformation(const void* d, int n) override { if (auto x = getXmlFromBinary(d, n)) state.replaceState(ValueTree::fromXml(*x)); }
};

static const Colour red(0xffd0102a), white(0xfffdfbfb), ink(0xff5a0712);

struct Editor : AudioProcessorEditor, Timer {
    struct Section { const char* title; int first, count, row, col; };
    const Section secs[9] = { {"OSC A",aPos,5,0,0},{"OSC B",bPos,5,0,5},{"SUB / NOISE",sub,2,1,0},{"FILTER",fType,4,1,2},
        {"LFO",lRate,3,1,6},{"AMP ENV",eA,4,2,0},{"MOD ENV (FILTER)",mA,4,2,5},{"FX",drive,5,3,0},{"OUTPUT",gain,1,3,9} };
    Crimson& proc; LookAndFeel_V4 look; Slider knobs[NUM]; Label labels[NUM];
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att[NUM];
    MidiKeyboardComponent kb;
    Editor(Crimson& c) : AudioProcessorEditor(c), proc(c), kb(c.keys, MidiKeyboardComponent::horizontalKeyboard) {
        look.setColour(Slider::rotarySliderFillColourId, red);
        look.setColour(Slider::rotarySliderOutlineColourId, Colour(0xfff3d3d7));
        look.setColour(Slider::thumbColourId, ink);
        look.setColour(Slider::textBoxTextColourId, ink);
        look.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
        look.setColour(Label::textColourId, ink);
        setLookAndFeel(&look);
        for (int i = 0; i < NUM; ++i) {
            knobs[i].setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            knobs[i].setTextBoxStyle(Slider::TextBoxBelow, false, 70, 16);
            att[i] = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(c.state, defs[i].id, knobs[i]);
            labels[i].setText(defs[i].name, dontSendNotification); labels[i].setJustificationType(Justification::centred);
            addAndMakeVisible(knobs[i]); addAndMakeVisible(labels[i]);
        }
        kb.setColour(MidiKeyboardComponent::keyDownOverlayColourId, red);
        addAndMakeVisible(kb); setSize(820, 718); startTimerHz(30);
    }
    ~Editor() override { setLookAndFeel(nullptr); }
    void timerCallback() override { repaint(0, 50, getWidth(), 100); }
    void paint(Graphics& g) override {
        g.fillAll(white);
        g.setColour(red); g.fillRect(0, 0, getWidth(), 46);
        g.setColour(white); g.setFont(26.f); g.drawText("CRIMSON", 16, 0, 300, 46, Justification::centredLeft);
        for (int o = 0; o < 2; ++o) {
            Rectangle<float> r(10.f + o * 400, 54, 400, 92);
            g.setColour(red); g.fillRoundedRectangle(r.reduced(4, 0), 6);
            Path path; const float pos = proc.p[o ? bPos : aPos]->load();
            for (int x = 0; x <= 360; ++x) {
                const float y = r.getCentreY() - tables().get(pos, 3, x / 361.f) * 34;
                if (x == 0) path.startNewSubPath(r.getX() + 20, y); else path.lineTo(r.getX() + 20 + x, y);
            }
            g.setColour(white); g.strokePath(path, PathStrokeType(2.5f));
        }
        g.setFont(13.f); g.setColour(red);
        for (auto& s : secs) {
            const int x = 10 + s.col * 80, y = 152 + s.row * 122;
            g.drawText(s.title, x + 8, y, s.count * 80, 18, Justification::centredLeft);
            g.drawRoundedRectangle((float) x + 2, (float) y + 18, s.count * 80.f - 4, 100, 6, 1.2f);
        }
    }
    void resized() override {
        for (auto& s : secs) for (int k = 0; k < s.count; ++k) {
            const int i = s.first + k, x = 10 + (s.col + k) * 80, y = 152 + s.row * 122;
            labels[i].setBounds(x, y + 20, 80, 16); knobs[i].setBounds(x + 4, y + 36, 72, 80);
        }
        kb.setBounds(10, 646, 800, 66);
    }
};
AudioProcessorEditor* Crimson::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Crimson(); }
