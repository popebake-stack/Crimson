#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <thread>
#include <deque>
using namespace juce;

// parameter indices: two oscillators of 8, then the rest
// This file builds two plugins: Crimson, and with CRIMSON_FX=1 (set by CMakeLists.txt) Crimson FX, which is its effects on their own
#ifndef CRIMSON_FX
 #define CRIMSON_FX 0
#endif
static constexpr bool FXONLY = CRIMSON_FX != 0; static constexpr int HIGH = FXONLY ? 720 : 772; // the window's height; the effect has no keyboard
enum { OSC=0, SUB=16, NOISE, FTYPE, CUT, RES, FENV, ENV=22, LFO=30, DRIVE=46, CHORUS, DMIX, DTIME, DFB, VERB, GAIN, PHASER, COMP, FDRIVE, GLIDE, MACRO, AMODE=MACRO+4, ARATE, AOCT, AGATE, SYNC, LMODE=SYNC+4, ASYNC=LMODE+4, F2TYPE, F2CUT, DTYPE, FLANGE, SLVL, SSEMI, E3, OC=E3+8, F2RES=OC+8, F3TYPE, F3CUT, F3RES, F1OUT, F2OUT, RA, RB, RC, RSUB, RSMP, XMIX, XTONE, CRATE, CDEPTH, CFB, FRATE, FDEPTH, FFB, PRATE, PDEPTH, PFB, PFREQ, DSYNC, DMODE, DDAMP, VSIZE, VDAMP, VWIDTH, CRATIO, CATK, CREL, EQLO, EQHI, SWIDTH, OD, RD=OD+8, TYPE, SPM=TYPE+3, FKEY=SPM+3, FVEL=FKEY+3, SM2=FVEL+3, SA2=SM2+4, SSC=SA2+4, SNO=SSC+4, FINE=SNO+4, TMODE=FINE+4, RDEN=TMODE+4, RSRC=RDEN+4, DLO=RSRC+4, DHI, VTYPE, VLO, VHI, FE2, FE3, XBITS, XDOWN, CTYPE, CWID, FLTYPE, FMAN, PTYPE, KTYPE, KMIX, EQMID, EQMF, POLY, VOICES, CRV, HMIX=CRV+12, HTUNE, HFROM, HRING, HTILT, HKEY, HSCALE, LFO5, SYNC5=LFO5+8, MODE5=SYNC5+2, SST=MODE5+2, SEN=SST+4, SLP=SEN+4, SLO=SLP+4, SHI=SLO+4, STM=SHI+4, SMX=STM+4, WET=SMX+4, SON=WET+CRIMSON_FX, SAMT, KTR, KTN=KTR+6, PHS=KTN+6, NUM=PHS+4 }; // WET only exists in the effect, so always check FXONLY before using it
// sources are numbered 1-4 LFOs, 5-8 macros, 9 envelope 2, 10 velocity, 11 key, 12 random, 13-14 envelopes 3 and 4, 15-16 LFOs 5 and 6
static constexpr int LFOS = 6, SRCS = 16, SLOTS = 4, ROUTES = NUM * SLOTS; // every control has four slots; slot s of control i is route i + s * NUM
static constexpr int KEYED = 10; // the Sync setting that makes an LFO follow the note you play; KTR and KTN are its transpose and fine tune, PHS moves an oscillator through its cycle
static constexpr int lfoP(int i) { return i < 4 ? LFO + i * 4 : LFO5 + (i - 4) * 4; }
static constexpr int syncP(int i) { return i < 4 ? SYNC + i : SYNC5 + i - 4; }
static constexpr int modeP(int i) { return i < 4 ? LMODE + i : MODE5 + i - 4; }
static constexpr int lfoSource(int i) { return i < 4 ? i + 1 : i + 11; }
static constexpr int lfoOf(int source) { return source >= 1 && source <= 4 ? source - 1 : source >= 15 && source <= 16 ? source - 11 : -1; } // -1 when it isn't an LFO
static int oscBase(int o) { return o < 2 ? o * 8 : o == 2 ? OC : OD; }
struct Def { String id, name; float lo, hi, def, mid; StringArray choices; bool whole; };

static const std::vector<Def>& defs() {
    static const std::vector<Def> all = [] {
        std::vector<Def> d;
        auto k = [&](String id, String n, float lo, float hi, float def, float mid = 0, bool whole = false) { d.push_back({ id, n, lo, hi, def, mid, {}, whole }); };
        auto c = [&](String id, String n, StringArray items, int def) { d.push_back({ id, n, 0, float(items.size() - 1), float(def), 0, items, true }); };
        for (int o = 0; o < 2; ++o) {
            String x = o ? "b" : "a";
            c(x+"Tab", "Table", { "Basic Shapes", "Pulse Width", "Harmonics", "Saw Stack", "Square Sync", "Sine Sync", "Saw Sync", "FM Soft", "FM Bright", "FM Metal", "Phase Bend", "Wavefold", "Soft Clip", "Bit Crush", "Stair Steps", "Formant", "Vowel Sweep", "Organ", "Hollow", "Octaves", "Fifths", "Triangle Fold", "Half Sine", "Digital", "Comb", "User WAV", "Soft Sine", "Warm Sine", "Sine Fold", "Sine Octaves", "Sine Fifths", "Sine Drift", "Round Organ", "Glass Sine", "Pure Choir", "Sine To Saw", "Sine To Square", "Velvet Keys", "Breathing Sine", "Low Bloom", "Halo Sine", "Classic Saw", "Velvet Saw", "Saw To Square", "Hollow Saw", "Formant Saw", "Vowel Saw", "Wide Saw", "Octave Saw", "Fifth Saw", "Sync Saw", "Analog Saw", "Silk Saw", "Bright Air Saw", "Reso Saw", "Pulse Saw", "Talking Beast", "Yelling Brute", "Throat Rip", "Gargoyle", "Angry Robot", "Chainsaw", "Metal Jaw", "Rust Bucket", "Scrap Yard", "Tear Out", "Shredder", "Razor Wire", "Demon Choir", "Laser Teeth", "Bit Rot", "Broken Modem", "Angle Grinder", "Hornet Nest", "Concrete", "High Voltage", "Acid Burn", "Monster Truck", "Screamer", "Glitch Teeth", "Saw Blade", "Warhead", "Static Shock", "Filthy Square", "Dirty Vowel", "Meltdown" }, 0);
            c(x+"Warp", "Warp", { "Warp Off", "Bend", "Sync", "Mirror", "PWM", "Quantize", "FM Other", "Ring Other", "Bounce", "Squeeze", "Spread", "Soft Sync", "Flip", "FM Self", "FM Sine", "FM Sine x3", "FM Other 2", "Jitter", "AM Other", "Ring Other 2", "Fold", "Drive", "Clip", "Crush", "Comb", "Hollow" }, 0);
            k(x+"Pos", "Position", 0, 1, .66f); k(x+"WAmt", "Warp", 0, 1, 0); k(x+"Semi", "Semi", -24, 24, 0, 0, true);
            k(x+"Uni", "Unison", 1, 16, 1, 0, true); k(x+"Det", "Detune", 0, 1, .2f); k(x+"Lvl", "Level", 0, 1, o ? 0.f : .8f);
        }
        k("sub", "Sub", 0, 1, 0); k("noise", "Noise", 0, 1, 0);
        c("fType", "Type", { "Low 12", "Band 12", "High 12", "Low 24", "Notch", "High 24", "Band 24", "Low 48", "Peak", "All Pass", "Comb +", "Comb -", "Formant", "Draw", "Low 6", "High 6", "High 48", "Ladder", "Acid", "Dirty Low", "Dirty Band", "Low Shelf", "High Shelf", "Two Notches", "Phaser", "Two Peaks", "Talk", "String", "Flange", "Downsample", "Ring Mod" }, 0);
        k("cut", "Cutoff", 20, 20000, 20000, 1000); k("res", "Reso", 0, 1, 0); k("fEnv", "Env > F1", -1, 1, 0);
        for (String x : { "e", "m" }) {
            k(x+"A", "Attack", .001f, 8, x == "e" ? .001f : .005f, .5f); k(x+"D", "Decay", .001f, 8, .4f, .5f);
            k(x+"S", "Sustain", 0, 1, x == "e" ? 1.f : .2f); k(x+"R", "Release", .001f, 8, x == "e" ? .001f : .25f, .5f); // the volume envelope starts as a plain on/off block
        }
        for (int i = 1; i <= 4; ++i) {
            String x = "l" + String(i);
            c(x+"Shape", "Shape", { "Sine", "Triangle", "Saw", "Square", "Sample & Hold", "Custom", "Chaos: Lorenz", "Chaos: Rossler" }, 0);
            c(x+"Dest", "Target", { "Off", "A Position", "B Position", "Cutoff", "Pitch", "A Warp", "B Warp", "Volume" }, 0);
            k(x+"Rate", "Rate", .02f, 30, 2, 2); k(x+"Amt", "Amount", 0, 1, 1);
        }
        k("drive", "Drive", 0, 1, 0); k("chorus", "Mix", 0, 1, 0); k("dMix", "Mix", 0, 1, 0);
        k("dTime", "Time", .02f, 1.5f, .35f, .3f); k("dFb", "Repeats", 0, .9f, .35f); k("verb", "Mix", 0, 1, 0); k("gain", "Gain", 0, 1, .5f);
        k("phaser", "Mix", 0, 1, 0); k("comp", "Amount", 0, 1, 0); k("fDrive", "Drive", 0, 1, 0); k("glide", "Glide", 0, 1, 0);
        for (int i = 1; i <= 4; ++i) k("m" + String(i), "Macro " + String(i), 0, 1, 0);
        c("aMode", "Arp", { "Arp Off", "Up", "Down", "Up Down", "Random" }, 0);
        k("aRate", "Notes/sec", 1, 24, 8, 8); k("aOct", "Octaves", 1, 4, 1, 0, true); k("aGate", "Gate", .05f, .95f, .5f);
        const StringArray longDiv { "Free", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/8T", "2/1", "4/1" }, keyDiv = [&] { auto x = longDiv; if (! FXONLY) x.add("Key Track"); return x; }(); // new ones go last so saved sounds keep their setting
        const StringArray div { "Free", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/8T" };
        for (int i = 1; i <= 4; ++i) c("l" + String(i) + "Sync", "Sync", keyDiv, 0);
        for (int i = 1; i <= 4; ++i) c("l" + String(i) + "Mode", "Mode", { "Retrig", "One Shot", "Free" }, 0);
        c("aSync", "Arp Sync", div, 0); c("f2Type", "Filter 2", { "Low 12", "Band 12", "High 12", "Low 24", "Notch", "High 24", "Band 24", "Low 48", "Peak", "All Pass", "Comb +", "Comb -", "Formant", "Draw", "Low 6", "High 6", "High 48", "Ladder", "Acid", "Dirty Low", "Dirty Band", "Low Shelf", "High Shelf", "Two Notches", "Phaser", "Two Peaks", "Talk", "String", "Flange", "Downsample", "Ring Mod" }, 0);
        k("f2Cut", "Cutoff 2", 20, 20000, 2000, 1000); c("dType", "Drive Type", { "Soft", "Hard", "Fold", "Crush", "Tube", "Rectify" }, 0);
        k("flange", "Mix", 0, 1, 0); k("sLvl", "Level", 0, 1, 0); k("sSemi", "Tune", -24, 24, 0, 0, true);
        for (String x : { "g", "h" }) { k(x+"A", "Attack", .001f, 8, .2f, .5f); k(x+"D", "Decay", .001f, 8, .5f, .5f);
            k(x+"S", "Sustain", 0, 1, .5f); k(x+"R", "Release", .001f, 8, .4f, .5f); }
        c("cTab", "Table", { "Basic Shapes", "Pulse Width", "Harmonics", "Saw Stack", "Square Sync", "Sine Sync", "Saw Sync", "FM Soft", "FM Bright", "FM Metal", "Phase Bend", "Wavefold", "Soft Clip", "Bit Crush", "Stair Steps", "Formant", "Vowel Sweep", "Organ", "Hollow", "Octaves", "Fifths", "Triangle Fold", "Half Sine", "Digital", "Comb", "User WAV", "Soft Sine", "Warm Sine", "Sine Fold", "Sine Octaves", "Sine Fifths", "Sine Drift", "Round Organ", "Glass Sine", "Pure Choir", "Sine To Saw", "Sine To Square", "Velvet Keys", "Breathing Sine", "Low Bloom", "Halo Sine", "Classic Saw", "Velvet Saw", "Saw To Square", "Hollow Saw", "Formant Saw", "Vowel Saw", "Wide Saw", "Octave Saw", "Fifth Saw", "Sync Saw", "Analog Saw", "Silk Saw", "Bright Air Saw", "Reso Saw", "Pulse Saw", "Talking Beast", "Yelling Brute", "Throat Rip", "Gargoyle", "Angry Robot", "Chainsaw", "Metal Jaw", "Rust Bucket", "Scrap Yard", "Tear Out", "Shredder", "Razor Wire", "Demon Choir", "Laser Teeth", "Bit Rot", "Broken Modem", "Angle Grinder", "Hornet Nest", "Concrete", "High Voltage", "Acid Burn", "Monster Truck", "Screamer", "Glitch Teeth", "Saw Blade", "Warhead", "Static Shock", "Filthy Square", "Dirty Vowel", "Meltdown" }, 0); c("cWarp", "Warp", { "Warp Off", "Bend", "Sync", "Mirror", "PWM", "Quantize", "FM Other", "Ring Other", "Bounce", "Squeeze", "Spread", "Soft Sync", "Flip", "FM Self", "FM Sine", "FM Sine x3", "FM Other 2", "Jitter", "AM Other", "Ring Other 2", "Fold", "Drive", "Clip", "Crush", "Comb", "Hollow" }, 0);
        k("cPos", "Position", 0, 1, .66f); k("cWAmt", "Warp", 0, 1, 0); k("cSemi", "Semi", -24, 24, 0, 0, true);
        k("cUni", "Unison", 1, 16, 1, 0, true); k("cDet", "Detune", 0, 1, .2f); k("cLvl", "Level", 0, 1, 0);
        k("f2Res", "Reso", 0, 1, .15f); c("f3Type", "Filter 3", { "Low 12", "Band 12", "High 12", "Low 24", "Notch", "High 24", "Band 24", "Low 48", "Peak", "All Pass", "Comb +", "Comb -", "Formant", "Draw", "Low 6", "High 6", "High 48", "Ladder", "Acid", "Dirty Low", "Dirty Band", "Low Shelf", "High Shelf", "Two Notches", "Phaser", "Two Peaks", "Talk", "String", "Flange", "Downsample", "Ring Mod" }, 2); k("f3Cut", "Cutoff 3", 20, 20000, 500, 1000); k("f3Res", "Reso", 0, 1, .15f);
        c("f1Out", "Out 1", { "To Output", "To F2", "To F3" }, 0); c("f2Out", "Out 2", { "To Output", "To F3" }, 0);
        for (String x : { "rA", "rB", "rC", "rSub", "rSmp" }) c(x, "Route", { "To F1", "To F2", "To F3", "No Filter" }, 0);
        k("xMix", "Mix", 0, 1, 1); k("xTone", "Tone", 200, 20000, 20000, 3000);
        k("cRate", "Rate", .05f, 10, 1, 1); k("cDepth", "Depth", 0, 1, .25f); k("cFb", "Feed", -.9f, .9f, 0);
        k("fRate", "Rate", .02f, 5, .3f, .5f); k("fDepth", "Depth", 0, 1, .5f); k("fFb", "Feed", -.95f, .95f, .7f);
        k("pRate", "Rate", .02f, 8, .5f, 1); k("pDepth", "Depth", 0, 1, .5f); k("pFb", "Feed", -.9f, .9f, .3f); k("pFreq", "Centre", 100, 8000, 1300, 1300);
        c("dSync", "Delay Sync", div, 0); c("dMode", "Delay Mode", { "Stereo", "Ping Pong", "Tape", "Analog", "Reverse", "Diffused" }, 0); k("dDamp", "Tone", 300, 20000, 20000, 3000);
        k("vSize", "Size", 0, 1, .7f); k("vDamp", "Damp", 0, 1, .5f); k("vWidth", "Width", 0, 1, 1);
        k("cRatio", "Ratio", 1, 20, 4, 5); k("cAtk", "Attack", .1f, 200, 5, 20); k("cRel", "Release", 5, 1000, 100, 150);
        k("eqLo", "Low dB", -18, 18, 0); k("eqHi", "High dB", -18, 18, 0); k("sWidth", "Width", 0, 2, 1);
        c("dTab", "Table", { "Basic Shapes", "Pulse Width", "Harmonics", "Saw Stack", "Square Sync", "Sine Sync", "Saw Sync", "FM Soft", "FM Bright", "FM Metal", "Phase Bend", "Wavefold", "Soft Clip", "Bit Crush", "Stair Steps", "Formant", "Vowel Sweep", "Organ", "Hollow", "Octaves", "Fifths", "Triangle Fold", "Half Sine", "Digital", "Comb", "User WAV", "Soft Sine", "Warm Sine", "Sine Fold", "Sine Octaves", "Sine Fifths", "Sine Drift", "Round Organ", "Glass Sine", "Pure Choir", "Sine To Saw", "Sine To Square", "Velvet Keys", "Breathing Sine", "Low Bloom", "Halo Sine", "Classic Saw", "Velvet Saw", "Saw To Square", "Hollow Saw", "Formant Saw", "Vowel Saw", "Wide Saw", "Octave Saw", "Fifth Saw", "Sync Saw", "Analog Saw", "Silk Saw", "Bright Air Saw", "Reso Saw", "Pulse Saw", "Talking Beast", "Yelling Brute", "Throat Rip", "Gargoyle", "Angry Robot", "Chainsaw", "Metal Jaw", "Rust Bucket", "Scrap Yard", "Tear Out", "Shredder", "Razor Wire", "Demon Choir", "Laser Teeth", "Bit Rot", "Broken Modem", "Angle Grinder", "Hornet Nest", "Concrete", "High Voltage", "Acid Burn", "Monster Truck", "Screamer", "Glitch Teeth", "Saw Blade", "Warhead", "Static Shock", "Filthy Square", "Dirty Vowel", "Meltdown" }, 2);
        c("dSpec", "Spectral", { "Stretch", "Shift", "Smear", "Low Pass", "High Pass", "Odd / Even", "Formant", "Disperse", "Random Amps", "Comb", "Gate", "Reverse", "Vocode", "Bend Up", "Bend Down", "Spread", "Squeeze", "Scatter", "Snap", "Subharmonics", "Octave Up", "Fifths", "Vowel", "Tilt Bright", "Tilt Dark", "Ripple", "Notch", "Crush", "Flatten", "Contrast", "Mirror", "Thin Out", "Mask" }, 0);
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
        k("xBits", "Bits", 1, 16, 16); k("xDown", "Crush", 1, 50, 1, 8);
        c("cType", "Chorus", { "Classic", "Dimension", "Ensemble", "Vibrato" }, 0); k("cWid", "Width", 0, 1, 1);
        c("flType", "Flanger", { "Classic", "Jet", "Stereo", "Negative" }, 0); k("fMan", "Manual", .1f, 10, 1.5f, 2);
        c("pType", "Phaser", { "4 Stage", "6 Stage", "8 Stage", "12 Stage", "Stereo" }, 1);
        c("kType", "Compressor", { "Clean", "Glue", "Punch", "Limiter", "Multiband" }, 0); k("kMix", "Mix", 0, 1, 1);
        k("eqMid", "Mid dB", -18, 18, 0); k("eqMf", "Mid Hz", 100, 8000, 1000, 1000);
        c("poly", "Voice mode", { "Poly", "Mono", "Legato" }, 0); k("voices", "Voices", 1, 16, 16, 0, true);
        for (int i = 0; i < 12; ++i) k("crv" + String(i), "Curve", -1, 1, 0);
        k("hMix", "Mix", 0, 1, 0); k("hTune", "Tune", 0, 1, 1); k("hFrom", "From", 20, 2000, 120, 250); k("hRing", "Ring", 0, 1, .2f); k("hTilt", "Bright", -1, 1, 0);
        c("hKey", "Key", { "Follow", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0);
        c("hScale", "Scale", { "Played notes", "Octaves", "Fifths", "Major chord", "Minor chord", "Sus chord", "Major 7", "Minor 7", "Minor 9", "Major", "Minor", "Harm minor", "Dorian", "Phrygian", "Major penta", "Minor penta" }, 7);
        for (int i = 5; i <= 6; ++i) {
            String x = "l" + String(i);
            c(x+"Shape", "Shape", { "Sine", "Triangle", "Saw", "Square", "Sample & Hold", "Custom", "Chaos: Lorenz", "Chaos: Rossler" }, 0);
            c(x+"Dest", "Target", { "Off", "A Position", "B Position", "Cutoff", "Pitch", "A Warp", "B Warp", "Volume" }, 0);
            k(x+"Rate", "Rate", .02f, 30, 2, 2); k(x+"Amt", "Amount", 0, 1, 1);
        }
        for (int i = 5; i <= 6; ++i) c("l" + String(i) + "Sync", "Sync", keyDiv, 0);
        for (int i = 5; i <= 6; ++i) c("l" + String(i) + "Mode", "Mode", { "Retrig", "One Shot", "Free" }, 0);
        for (int i = 0; i < 4; ++i) k("sst" + String(i), "Start", 0, 1, 0);
        for (int i = 0; i < 4; ++i) k("sen" + String(i), "End", 0, 1, 1);
        for (int i = 0; i < 4; ++i) c("slp" + String(i), "Play", { "Loop", "Back and forth", "Once" }, 0);
        for (int i = 0; i < 4; ++i) k("slo" + String(i), "Low cut", 20, 5000, 20, 400);
        for (int i = 0; i < 4; ++i) k("shi" + String(i), "High cut", 100, 20000, 20000, 3000);
        for (int i = 0; i < 4; ++i) k("stm" + String(i), "Timbre", -24, 24, 0);
        for (int i = 0; i < 4; ++i) k("smx" + String(i), "FX mix", 0, 1, 1);
        if (FXONLY) { k("wet", "Mix", 0, 1, 1); d[(size_t) HKEY].def = 1; } // with no keys to follow, Colour starts in C
        c("son", "Stereo", { "Off", "On" }, 0); k("samt", "Width", 0, 1, .6f);
        for (int i = 1; i <= 6; ++i) k("ktr" + String(i), "Transpose", -60, 36, -12, 0, true); // the same range and starting point as Vital
        for (int i = 1; i <= 6; ++i) k("ktn" + String(i), "Tune", -100, 100, 0, 0, true);
        for (int i = 0; i < 4; ++i) k("phs" + String(i), "Phase", 0, 1, 0);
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
    const float saw = 1 / n, top = 1 - sq(jlimit(0.f, 1.f, (n - 70) / 26)); // a soft edge at the very top
    switch (w) {
        // sine family: the fundamental always leads
        case 0: return h == 1 ? 1 : h == 2 ? .4f * a : h == 3 ? .16f * a * a : 0.f;
        case 1: return h == 1 ? 1 : P(2.4f) * a * 1.4f;
        case 2: return h == 1 ? 1 : h % 2 ? (h % 4 == 3 ? -1.f : 1.f) * P(2.6f - a * 1.1f) * a * 1.5f : 0.f;
        case 3: { const int k = rank({ 1, 2, 4, 8, 16 }); return k < 0 ? 0.f : k == 0 ? 1 : jlimit(0.f, 1.f, a * 4 - k + 1) * std::pow(.55f, (float) k); }
        case 4: { const int k = rank({ 1, 2, 3, 4, 6, 8, 12 }); return k < 0 ? 0.f : k == 0 ? 1 : jlimit(0.f, 1.f, a * 6 - k + 1) * .75f * P(.8f); }
        case 5: return one + (h > 1 ? .45f * bell(1 + a * 2.2f, .35f) : 0.f);
        case 6: { const int k = rank({ 1, 2, 3, 4, 6, 8 }); return k < 0 ? 0.f : one * .8f + .5f * std::exp(-sq((k - a * 5) / 1.8f)) * P(.35f); }
        case 7: return one + (h > 2 ? .3f * bell(2.2f + 2 * a, .22f) : 0.f) + (h == 2 ? .2f : 0.f);
        case 8: return one + (h > 1 ? .5f * bell(1.4f + 1.1f * std::sin(a * pi), .4f) + .22f * bell(3.2f + a, .3f) : 0.f);
        case 9: return P(5 - 4 * a) * top;
        case 10: return h % 2 ? P(5 - 4 * a) * top : 0.f;
        case 11: return h == 1 ? 1 : h == 2 ? .12f + .4f * a : h == 3 ? .22f * (1 - a) : h == 4 ? .3f * a : h == 7 ? .14f * std::sin(pi * a) : h == 9 ? .06f * a : 0.f;
        case 12: return one + (h > 1 ? P(1.7f) * .8f * sq(std::sin(pi * a)) : 0.f);
        case 13: return saw * std::exp(-(n - 1) / (.4f + a * 7));
        case 14: return one + (h > 1 ? .3f * (bell(1 + a, .2f) + .6f * bell(2 + a, .2f) + .35f * bell(3 + a, .2f)) : 0.f);
        // saw family: a full saw with one clear movement each
        case 15: return saw / (1 + std::pow(n / (3 + a * a * 90), 4.f)) * top;
        case 16: return P(2.1f - 1.1f * a) * top;
        case 17: return saw * (h % 2 ? 1.f : 1 - a) * top;
        case 18: return (one * .4f + saw * (.6f + .4f * std::cos((n - 1) * (.15f + a * 1.1f)))) * top;
        case 19: return saw * (.8f + 1.6f * bell(1.3f + 3 * a, .45f)) * top;
        case 20: return saw * (.45f + 1.8f * bell(1.4f + 1.3f * std::sin(a * pi), .38f) + 1.3f * bell(3.3f + a * 1.2f, .3f)) * top;
        case 21: return saw * (.72f + .28f * std::cos(oct * pi + a * 2 * pi)) * top;
        case 22: return (saw + (h % 2 == 0 ? a * 1.6f / n : 0.f)) * top;
        case 23: return (saw + (h % 3 == 0 ? a * 2.1f / n : 0.f)) * top;
        case 24: return (saw * .75f + .5f * P(.6f) * bell(1 + a * 3.6f, .55f)) * top;
        case 25: return saw * (1 - .55f * a * sq(std::sin(n * .31f))) / (1 + std::pow(n / 45, 2.f)) * top;
        case 26: return P(1.25f) / (1 + std::pow(n / (5 + a * 50), 3.f)) * (1 + .25f * std::sin(oct * 4 + a * 5)) * top;
        case 27: return saw * (1 + a * 1.8f * jlimit(0.f, 1.f, (oct - 3) / 2)) * top;
        case 28: { const float fc = .8f + a * 5; return (saw * (oct < fc ? 1.f : std::exp(-(oct - fc) * 3.2f)) + .55f * P(.75f) * bell(fc, .22f)) * top; }
        default: return std::sin(pi * n * (.5f - .4f * a)) / n * 1.25f * top;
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
            for (int i = 0; i < N; ++i) raw[(size_t) (f * N + i)] += g * sine[(size_t) ((i * h) & (N - 1))];
        }
    }
    return std::make_shared<const Table>(raw);
}
// gritty tables: vowels, folding, hard sync, dirty FM and crushing. p is the place in the cycle, a the table position
static float gritty(int w, float a, float p) {
    const float tau = MathConstants<float>::twoPi;
    auto S = [tau](float x) { return std::sin(tau * x); };
    auto fr = [](float x) { return x - std::floor(x); };
    auto saw = [&](float x) { return 1 - 2 * fr(x); };
    auto fold = [&](float x) { return std::sin(x * 1.5708f); };
    auto clip = [](float x) { return std::tanh(x); };
    auto hard = [](float x) { return jlimit(-1.f, 1.f, x); };
    auto crush = [](float x, float q) { return std::round(x * q) / q; };
    auto hash = [](float x) { const float y = std::sin(x * 127.1f + 3.7f) * 43758.5f; return (y - std::floor(y)) * 2 - 1; };
    // a throat: each cycle rings three resonances, sliding from vowel to vowel (0 oo, 1 oh, 2 ah, 3 eh, 4 ee)
    auto mouth = [&](float v, float x, float size, float tight) {
        static const float f[5][3] = { { 4.6f, 12, 33 }, { 7.5f, 13, 36 }, { 11, 18, 38 }, { 8, 27, 39 }, { 4.5f, 34, 46 } }; const float q = jlimit(0.f, 3.999f, v); const int k = (int) q; const float m = q - k; float y = 0;
        static const float loud[3] = { 1, .75f, .5f }; for (int i = 0; i < 3; ++i) y += loud[i] * S(x * size * f[k][i] * std::pow(f[k + 1][i] / f[k][i], m)) * std::exp(-x * tight * (1 + i * .5f)); return y;
    };
    const float wob = .5f - .5f * std::cos(tau * a); // out and back
    switch (w) {
        case 0: return clip(4 * (mouth(1 + 3 * a, p, 1, 4) + .35f * saw(p)));                                   // oh > ah > ee
        case 1: return fold(2.6f * mouth(4 - 3 * wob, p, 1.1f, 3) + .8f * S(p));                                 // ee > ah > ee
        case 2: return clip(3 * (mouth(4 * a, p, .9f, 2.5f) + .55f * hash(std::floor(p * 90)) * (1 - p) * (.3f + a)));
        case 3: return clip(3.5f * (mouth(.5f + 2.5f * a, p, 1, 3) * (.45f + .55f * S(p * (5 + std::floor(a * 6)) )) + .4f * S(p)));
        case 4: return crush(clip(3 * mouth(std::floor(a * 8) * .5f, p, 1, 3)), 5 - 3 * a) + .25f * saw(p * 2);   // jumps between vowels
        case 5: return fold((1.5f + 3.5f * a) * saw(fr(p * (1 + 4 * a))) * (1 - .4f * p) + .3f * S(p * 13));
        case 6: return clip(2.2f * S(p + (.15f + 1.1f * a) * S(p * 7 + .3f * S(p * 2)))) + .25f * S(p * 21) * a;
        case 7: return crush(S(p + .6f * a * S(p * 3) + .5f * S(p * 5 + a)), 9 - 6 * a) + .3f * saw(p);
        case 8: { float y = 0; for (int i = 0; i < 4; ++i) y = S(p * (i % 2 ? 1 : 3) + y * (.12f + .42f * a)); return clip(2.4f * y + .6f * S(p)); }
        case 9: return fold((1 + 7 * a) * (saw(p) * .7f + .4f * S(p * 2 + a)));                                   // folds harder and harder
        case 10: return crush(saw(fr(p * (1.5f + 6 * a))), 3) * (1 - .5f * p) + .5f * hard(4 * S(p));
        case 11: { const float x = S(p * (6 + 22 * a)) * std::exp(-p * 2.5f); return clip(6 * x * x * x + 1.2f * saw(p) - .8f * S(p * 9)); }
        case 12: return clip(2.5f * (mouth(1 + 1.5f * wob, p, .75f, 3) + .8f * mouth(4 - 2 * a, fr(p * 2), .6f, 3) + .5f * S(p)));
        case 13: return clip(3 * S((2 + 26 * a) * p * p + p) * (1 - .55f * p) + .8f * S(p));                      // a falling zap every cycle
        case 14: return crush(S(p) + .5f * S(p * 3 + a) + .35f * saw(p * 2), 1 + 7 * (1 - a) * (1 - a)) + .15f * saw(p * 8) * a;
        case 15: return (S(p * (4 + std::floor(fr(p * 4) * 2 + a * 5) * 3)) > 0 ? .8f : -.8f) * (.55f + .45f * S(p)) + .4f * S(p);
        case 16: return clip(2.5f * S(p + .35f * hash(std::floor(p * (12 + 80 * a))) * (.25f + .75f * a)) + .5f * S(p * 11 + a));
        case 17: { float y = 0; for (int i = 0; i < 6; ++i) y += saw(p * (1 + i) + a * i * i * .19f); return fold(y * .75f); }
        case 18: return hard(3 * fold(1.2f * hard((2 + 6 * a) * S(p)) + (.3f + 1.3f * a) * S(p * 3 + .1f)));
        case 19: { const float x = std::pow(p, 1 + 4 * a); return fold(1.4f * S(x) + (.4f + a) * S(x * 9)); }
        case 20: { const float n = 2 + 30 * a * a; return clip(2.8f * (saw(p) * .5f + S(p * n) * std::exp(-p * 3.2f))); }
        case 21: return clip(2.2f * (.8f * S(p) + .3f * saw(p) + (.7f + .7f * a) * mouth(.3f + 3.2f * a, p, .7f, 2)));        // keeps a big bottom end
        case 22: return fold(1.8f * mouth(2.5f + 1.5f * wob, p, 1.5f + .8f * a, 2) + .5f * saw(p * 2));
        case 23: { const int x = (int) (p * 256), m = 3 + (int) (a * 60); return ((x ^ (x * m >> 3)) & 127) / 64.f - 1 + .5f * S(p); }
        case 24: return clip((1.2f + 2 * a) * (saw(p) + .7f * saw(p * 2 + .25f * a) + .8f * a * saw(p * 7 + a)));
        case 25: return fold(1.3f * S(p + 1.4f * a * std::exp(-p * 3) * S(p * 5)) + (.6f + 1.6f * a) * saw(p));
        case 26: { const float gate = fr(p * 8) < .75f - .55f * a ? 1.f : .15f; return clip(2.5f * saw(p * (1 + std::floor(a * 4))) + 1.4f * hash(std::floor(p * 200))) * gate + .35f * S(p); }
        case 27: return clip(3 * ((p < .5f - .35f * a ? 1.f : -1.f) + .6f * fold(3 * a * S(p * 2)) + .35f * saw(p * 5)));
        case 28: return clip(2.6f * (mouth(4 * wob, p, 1, 3.5f) - .6f * mouth(4 * wob, fr(p + .08f + .2f * a), 1, 3.5f) + .5f * saw(p)));
        default: return fold(1.6f * S(p + .9f * a * S(p * 2 + .8f * a * S(p * 3 + .6f * a * S(p * 7)))) + 1.2f * a * saw(p * 3) * (1 - p));
    }
}
static std::shared_ptr<const Table> grittyTable(int w) {
    const int frames = 24, N = Table::N; std::vector<float> raw((size_t) (frames * N));
    for (int f = 0; f < frames; ++f) {
        float* x = raw.data() + f * N; double sum = 0, power = 0; float peak = 1.0e-4f;
        for (int i = 0; i < N; ++i) { float y = 0; for (int k = 0; k < 4; ++k) y += gritty(w, f / float(frames - 1), (i + (k + .5f) * .25f) / N); x[i] = y * .25f; sum += x[i]; }
        for (int i = 0; i < N; ++i) { x[i] -= float(sum / N); power += x[i] * x[i]; peak = jmax(peak, std::abs(x[i])); }
        const float g = jmin(.5f / (float) std::sqrt(power / N + 1.0e-9), 1.25f / peak); for (int i = 0; i < N; ++i) x[i] *= g; // even loudness from end to end
    }
    return std::make_shared<const Table>(raw);
}
static std::shared_ptr<const Table> builtIn(int which) {
    static const auto all = [] {
        std::array<std::shared_ptr<const Table>, 85> t; std::atomic<int> next { 0 };
        const auto work = [&] { for (int w = next++; w < 85; w = next++) {
            if (w >= 55) t[(size_t) w] = grittyTable(w - 55);
            else if (w >= 25) t[(size_t) w] = complexTable(w - 25);
            else {
                const int frames = w == 0 ? 4 : 8;
                std::vector<float> r((size_t) frames * Table::N);
                for (int f = 0; f < frames; ++f) for (int i = 0; i < Table::N; ++i)
                    r[(size_t) (f * Table::N + i)] = wave(w, f, float(i) / Table::N);
                t[(size_t) w] = std::make_shared<const Table>(r);
            }
        } };
        std::vector<std::thread> crew; for (int i = jlimit(1, 6, (int) std::thread::hardware_concurrency()) - 1; i > 0; --i) crew.emplace_back(work); // shared between processor cores
        work(); for (auto& c : crew) c.join();
        return t;
    }();
    return all[(size_t) jlimit(0, 84, which > 25 ? which - 1 : jmin(which, 24))];
}

// chaotic LFO shapes: the Lorenz and Rossler systems, scaled so Rate is roughly loops per second
struct Attractor {
    double x = 1, y = 1, z = 20; int kind = -1;
    void step(double dt) {
        auto f = [this](double a, double b, double c, double* d) {
            if (kind == 7) { d[0] = -b - c; d[1] = a + .2 * b; d[2] = .2 + c * (a - 5.7); } else { d[0] = 10 * (b - a); d[1] = a * (28 - c) - b; d[2] = a * b - 8.0 / 3 * c; } };
        double p[3], q[3], r[3], t[3]; f(x, y, z, p); f(x + dt * p[0] / 2, y + dt * p[1] / 2, z + dt * p[2] / 2, q); f(x + dt * q[0] / 2, y + dt * q[1] / 2, z + dt * q[2] / 2, r); f(x + dt * r[0], y + dt * r[1], z + dt * r[2], t);
        x += dt * (p[0] + 2 * q[0] + 2 * r[0] + t[0]) / 6; y += dt * (p[1] + 2 * q[1] + 2 * r[1] + t[1]) / 6; z += dt * (p[2] + 2 * q[2] + 2 * r[2] + t[2]) / 6;
        if (! (std::abs(x) + std::abs(y) + std::abs(z) < 500)) { x = 1; y = 1; z = kind == 7 ? 0 : 20; }
    }
    // a settled starting point, different for each LFO but the same every time
    static const Attractor& start(int kind, int lfo) {
        static const std::array<Attractor, 2 * LFOS> all = [] { std::array<Attractor, 2 * LFOS> a; for (int k = 0; k < 2; ++k) for (int l = 0; l < LFOS; ++l) { auto& s = a[(size_t) (k * LFOS + l)]; s.kind = 6 + k; s.z = k ? 0 : 20; const double dt = k ? .03 : .008; for (int i = 0; i < 4000 + l * 733; ++i) s.step(dt); } return a; }();
        return all[(size_t) ((kind - 6) * LFOS + lfo)];
    }
    void follow(int wanted, int lfo) { if (kind != wanted) *this = start(wanted, lfo); }
    void advance(double loops) { double left = loops * (kind == 7 ? 5.9 : .75); const double most = kind == 7 ? .05 : .01; for (int i = 0; i < 400 && left > 0; ++i) { step(jmin(left, most)); left -= most; } }
    float value() const { return (float) jlimit(-1.0, 1.0, kind == 7 ? (x - 1) / 10.4 : x / 18.5); }
};
struct SpecClip { // every hop: a 4096-point spectrum with its phases, cut into regions around each peak
    static constexpr int W = 4096, B = W / 2 + 1, MAXP = 420;
    struct Peak { short at, lo, hi; bool hit; float freq, mag; }; // freq in bins; hit: it has only just started
    int frames = 0, hop = 512; double sr = 44100, seconds = 1; float root = 261.63f, level = 1; std::vector<std::complex<float>> x; std::vector<Peak> peaks; std::vector<int> first; std::vector<float> top;
    const std::complex<float>* at(int f) const { return x.data() + (size_t) f * B; }
    static const std::vector<float>& hann() { static const std::vector<float> w = [] { std::vector<float> v((size_t) W); for (int i = 0; i < W; ++i) v[(size_t) i] = .5f - .5f * std::cos(MathConstants<float>::twoPi * i / W); return v; }(); return w; }
    static float wrap(float p) { return p - MathConstants<float>::twoPi * std::round(p / MathConstants<float>::twoPi); }
    SpecClip(const AudioBuffer<float>& b, double rate, float rootHz) : sr(rate), root(rootHz) {
        const int len = b.getNumSamples(); hop = len > 12 * rate ? 1024 : 512; frames = len / hop + 1; seconds = len / rate; x.resize((size_t) frames * B); top.resize((size_t) frames);
        level = 1.6f / jmax(.02f, b.getMagnitude(0, len)); dsp::FFT fft(12); std::vector<float> w((size_t) W * 2), m((size_t) B), was((size_t) B); const float* in = b.getReadPointer(0); float loudest = 0;
        for (int f = 0; f < frames; ++f) {
            std::fill(w.begin(), w.end(), 0.f); const int from = f * hop - W / 2; for (int i = jmax(0, -from); i < jmin(W, len - from); ++i) w[(size_t) i] = in[from + i] * hann()[(size_t) i];
            fft.performRealOnlyForwardTransform(w.data(), true); auto* out = x.data() + (size_t) f * B; for (int k = 0; k < B; ++k) { const float sign = k & 1 ? -1.f : 1.f; out[k] = { w[(size_t) k * 2] * sign, w[(size_t) k * 2 + 1] * sign }; top[(size_t) f] = jmax(top[(size_t) f], std::abs(out[k])); } // phases count from the middle of the window
            loudest = jmax(loudest, top[(size_t) f]);
        }
        const float perBin = MathConstants<float>::twoPi * hop / W;
        for (int f = 0; f < frames; ++f) {
            first.push_back((int) peaks.size()); const auto* now = at(f); for (int k = 0; k < B; ++k) m[(size_t) k] = std::abs(now[k]); const float least = jmax(loudest * 1.0e-5f, top[(size_t) f] * 2.0e-4f); const int start = (int) peaks.size();
            for (int k = 2; k < B - 3 && (int) peaks.size() - start < MAXP; ++k) {
                const float v = m[(size_t) k]; if (v < least || v < m[(size_t) k - 1] || v <= m[(size_t) k + 1] || v < m[(size_t) k - 2] || v <= m[(size_t) k + 2]) continue;
                const bool hit = f > 0 && v > top[(size_t) f] * .01f && v > 3 * jmax(was[(size_t) k - 1], was[(size_t) k], was[(size_t) k + 1]);
                const bool ahead = (hit || f == 0) && f + 1 < frames; float freq = (float) k; if (ahead || f > 0) { const auto& a = ahead ? now[k] : at(f - 1)[k]; const auto& z = ahead ? at(f + 1)[k] : now[k]; if (std::abs(a) > 1.0e-7f && std::abs(z) > 1.0e-7f) freq = k + jlimit(-1.5f, 1.5f, wrap(std::arg(z) - std::arg(a) - std::fmod(perBin * k, MathConstants<float>::twoPi)) / perBin); }
                peaks.push_back({ (short) k, 1, (short) (B - 2), hit, freq, v });
            }
            for (int i = start + 1; i < (int) peaks.size(); ++i) { int low = peaks[(size_t) i - 1].at; for (int k = low; k <= peaks[(size_t) i].at; ++k) if (m[(size_t) k] < m[(size_t) low]) low = k; peaks[(size_t) i - 1].hi = (short) low; peaks[(size_t) i].lo = (short) (low + 1); }
            was = m;
        }
        first.push_back((int) peaks.size());
    }
};
static constexpr int BANDS = 40; // points in a drawn filter, a quarter of an octave apart
struct Shared { std::vector<std::atomic<float>*> p; std::shared_ptr<const Table> user[4]; std::vector<Table> spec = std::vector<Table>(4, Table(std::vector<float>(2 * Table::N, 0.f)));
    
    std::shared_ptr<const AudioBuffer<float>> clip[4]; std::shared_ptr<const SpecClip> clipSpec[4]; std::atomic<float> scrub[4] { -1, -1, -1, -1 }, bars[4][128] {}; double clipSr[4] {}; float clipRoot[4] {};
    int kind(int o) const { return o == 3 ? 1 : (int) v(TYPE + o); }
    const Table& spectralSource(int o) const { return table(o); }
    bool sampled(int o) const { return kind(o) == 1 && (int) v(oscBase(o)) == 25 && clipSpec[o] != nullptr; } // a spectral oscillator playing a sample
    std::atomic<float> curve[LFOS][256];
    std::vector<RangedAudioParameter*> param; float lastNote = 60, bpm = 120;
    mutable std::atomic<float> visPos[4] {}, visWarp[4] {}, visCut[3] {}, visRes[3] {}, visPh[LFOS] {}, visLfo[LFOS] {}, visEnv[4] {};
    std::atomic<float> drawn[3][2][BANDS] {}, solved[3][2][BANDS] {}, harm[4][32] {}; std::atomic<int> harmVer[4] {}; const void* newest = nullptr; int noteStamp = 0;
    std::shared_ptr<const AudioBuffer<float>> sample; double sampleSr = 44100;
    float rateHz(int div, float freeHz) const {
        static const float beats[10] = { 1, 4, 2, 1, .5f, .25f, .125f, 1.f / 3, 8, 16 };
        return div <= 0 ? freeHz : bpm / 60.f / beats[jmin(div, 9)];
    }
    std::atomic<int> src[ROUTES] {}; std::atomic<float> depth[ROUTES] {};
    mutable std::atomic<float> visSrc[SRCS] {}, visFx[SRCS] {};
    static bool isEffect(int i) { return (i >= DRIVE && i <= COMP) || i == FLANGE || (i >= XMIX && i <= SWIDTH) || (i >= DLO && i <= VHI) || (i >= XBITS && i <= EQMF) || (i >= HMIX && i <= HSCALE) || (FXONLY && i == WET) || i == SON || i == SAMT; }
    // what the effect version shows: everything else belongs to the synth
    static bool usable(int i) { if (! FXONLY) return true; for (int l = 0; l < LFOS; ++l) if (i == lfoP(l) || i == lfoP(l) + 2 || i == lfoP(l) + 3 || i == syncP(l)) return true; return (isEffect(i) && i != FDRIVE) || i == GAIN || (i >= MACRO && i < MACRO + 4); }
    std::atomic<bool> flip[ROUTES] {}; Attractor freeChaos[LFOS]; float live[SRCS] {}; // current source values, for everything outside the voices
    float gv(int i) const { return mv(i, live); }
    bool tracks(int l) const { return ! FXONLY && (int) v(syncP(l)) == KEYED; }
    bool noteGain() const { if (FXONLY) return false; for (int r = GAIN; r < ROUTES; r += NUM) { const int from = src[r].load(); if ((from >= 9 && from <= 14) || (lfoOf(from) >= 0 && tracks(lfoOf(from)))) return true; } return false; } float freePh[LFOS] {};
    bool isRouted(int i) const { for (int r = i; r < ROUTES; r += NUM) if (src[r].load() > 0) return true; return false; }
    static bool nativeBipolar(int r) { return lfoOf(r) >= 0 || r == 11; }
    bool isBipolar(int i) const { return nativeBipolar(src[i].load()) != flip[i].load(); }
    float mv(int i, const float* lv) const { // a setting plus everything that moves it
        float sum = 0; bool any = false;
        for (int j = i; j < ROUTES; j += NUM) { const int r = src[j].load(); if (r < 1 || r > SRCS) continue; const int l = lfoOf(r); any = true; sum += push(j, r, lv, l >= 0 ? v(lfoP(l) + 3) : 1.f) * depth[j].load(); }
        if (! any) return v(i); auto* q = param[(size_t) i];
        return settle(q->convertFrom0to1(jlimit(0.f, 1.f, q->convertTo0to1(v(i)) + sum)));
    }
    // the audio thread's own copy of every setting, taken once per block
    float now[NUM] {}, now01[NUM] {}; int nowSrc[ROUTES] {}; bool routed[NUM] {}; uint32 used = 0; bool ready = false; // used: one bit per modulation source that goes anywhere
    void refresh() {
        if (! ready) { std::fill(now01, now01 + NUM, -1.f); ready = true; }
        used = 0;
        for (int i = 0; i < NUM; ++i) {
            const float x = settle(p[(size_t) i]->load(std::memory_order_relaxed)); routed[i] = false;
            for (int j = i; j < ROUTES; j += NUM) { const int r = src[j].load(std::memory_order_relaxed); nowSrc[j] = r >= 1 && r <= SRCS ? r : 0; if (nowSrc[j] > 0) { used |= 1u << r; routed[i] = true; } }
            if (routed[i]) { if (x != now[i] || now01[i] < 0) now01[i] = param[(size_t) i]->convertTo0to1(x); } else now01[i] = -1;
            now[i] = x;
        }
        for (int i = 0; i < LFOS; ++i) if (now[lfoP(i) + 1] > .5f || routed[lfoP(i) + 1]) used |= 1u << lfoSource(i);
    }
    bool isUsed(int source) const { return (used >> source) & 1; }
    float lfoLevel(int j, int r, const float* lv) const { // an LFO's Amount can itself be modulated; shapes need its true value
        const int l = lfoOf(r); if (l < 0) return 1; const int a = lfoP(l) + 3; if (! routed[a] || ! shaped[j].load(std::memory_order_relaxed)) return now[a];
        float sum = 0; for (int k = a; k < ROUTES; k += NUM) if (const int from = nowSrc[k]) { const int m = lfoOf(from); sum += push(k, from, lv, m >= 0 ? now[lfoP(m) + 3] : 1.f) * depth[k].load(std::memory_order_relaxed); }
        return param[(size_t) a]->convertFrom0to1(jlimit(0.f, 1.f, now01[a] + sum));
    }
    float fast(int i, const float* lv) const {
        if (! routed[i]) return now[i]; float sum = 0;
        for (int j = i; j < ROUTES; j += NUM) if (const int r = nowSrc[j]) sum += push(j, r, lv, lfoLevel(j, r, lv)) * depth[j].load(std::memory_order_relaxed);
        return settle(param[(size_t) i]->convertFrom0to1(jlimit(0.f, 1.f, now01[i] + sum)));
    }
    float loose(int i, const float* lv) const { // as above, for settings that go round and round instead of stopping at their ends
        if (! routed[i]) return now[i]; float sum = now[i]; for (int j = i; j < ROUTES; j += NUM) if (const int r = nowSrc[j]) sum += push(j, r, lv, lfoLevel(j, r, lv)) * depth[j].load(std::memory_order_relaxed); return sum;
    }
    bool movedBy(int i, uint32 sources) const { if (sources == 0 || ! routed[i]) return false; for (int j = i; j < ROUTES; j += NUM) if ((sources >> nowSrc[j]) & 1 && nowSrc[j] > 0) return true; return false; }
    // every connection can carry its own shape, which redraws the source's movement on the way to its target
    static constexpr int SHAPE = 128; std::atomic<float> shapeOf[ROUTES][SHAPE + 1] {}; std::atomic<bool> shaped[ROUTES] {};
    float shapeAt(int i, float x) const { const float p = jlimit(0.f, 1.f, x) * SHAPE; const int k = jmin(SHAPE - 1, (int) p); const float a = shapeOf[i][k].load(std::memory_order_relaxed); return a + (p - k) * (shapeOf[i][k + 1].load(std::memory_order_relaxed) - a); }
    // where a source is between its lowest and highest point, from 0 to 1
    static float place(int r, float m, float lfoAmount) { return ! nativeBipolar(r) ? jlimit(0.f, 1.f, m) : lfoOf(r) >= 0 && lfoAmount < 1.0e-4f ? .5f : jlimit(0.f, 1.f, (m / (lfoOf(r) >= 0 ? lfoAmount : 1.f) + 1) * .5f); }
    // what a source adds to a setting before the amount is applied
    float push(int i, int r, const float* lv, float lfoAmount) const {
        float m = lv[r - 1];
        if (shaped[i].load(std::memory_order_relaxed)) {
            const float amount = lfoOf(r) >= 0 ? lfoAmount : 1.f, y = shapeAt(i, place(r, m, lfoAmount));
            return amount * (nativeBipolar(r) != flip[i].load(std::memory_order_relaxed) ? y * 2 - 1 : y);
        }
        if (flip[i].load(std::memory_order_relaxed)) m = nativeBipolar(r) ? (m + (lfoOf(r) >= 0 ? lfoAmount : 1.f)) * .5f : m * 2 - 1;
        return m;
    }
    // dropdown values can arrive as 0.99999, so settle them on the whole number
    static float settle(float x) { const float r = std::round(x); return std::abs(x - r) < .001f ? r : x; }
    float v(int i) const { return settle(p[(size_t) i]->load()); }
    const Table& table(int o, int t = -1) const { if (t < 0) t = (int) v(oscBase(o)); if (t == 25) return user[o] ? *user[o] : *builtIn(0); return *builtIn(t); }
};

struct Sound : SynthesiserSound { bool appliesToNote(int) override { return true; } bool appliesToChannel(int) override { return true; } };

static float bandHz(int i) { return 25 * std::pow(2.f, i * .25f); }
static float bandGain(float height) { return height < .01f ? 0.f : std::pow(10.f, (height * 60 - 48) / 20); }
struct Svf { // the same filter maths as before, with the slow parts only worked out when something changes
    float g = 0, r2 = 1, h = 1, s1[2] {}, s2[2] {}; int kind = 0;
    void set(int k, float gain, float res) { kind = k; g = gain; r2 = 1 / res; h = 1 / (1 + r2 * g + g * g); }
    void reset() { s1[0] = s1[1] = s2[0] = s2[1] = 0; }
    forcedinline float run(int ch, float x) {
        const float hp = h * (x - s1[ch] * (g + r2) - s2[ch]), bp = hp * g + s1[ch], lp = bp * g + s2[ch];
        s1[ch] = hp * g + bp; s2[ch] = bp * g + lp; return kind == 0 ? lp : kind == 1 ? bp : hp;
    }
};
struct Multi {
    float g[BANDS] {}, bg[BANDS] {}, bh[BANDS] {}, b1[2][2][BANDS] {}, b2[2][2][BANDS] {}, levelsNow[2][BANDS] {}, z[2][8] {}, one = 0, tone = 1, k4 = 0; Svf f[4]; std::vector<float> comb[2]; int type = -1, w = 0; float len = 100; float res = 0, fb = 0, cutNow = -1; double srNow = 0;
    void prepare(double) { type = -1; reset(); for (auto& c : comb) c.assign(8192, 0.f); }
    void reset() { for (auto& x : f) x.reset(); for (int c = 0; c < 2; ++c) { for (int j = 0; j < 2; ++j) for (int i = 0; i < BANDS; ++i) b1[c][j][i] = b2[c][j][i] = 0; for (auto& x : z[c]) x = 0; } if (combUsed) for (auto& c : comb) std::fill(c.begin(), c.end(), 0.f); combUsed = false; }
    void copyLeft() { for (auto& x : f) { x.s1[1] = x.s1[0]; x.s2[1] = x.s2[0]; } for (int j = 0; j < 2; ++j) for (int i = 0; i < BANDS; ++i) { b1[1][j][i] = b1[0][j][i]; b2[1][j][i] = b2[0][j][i]; } for (int i = 0; i < 8; ++i) z[1][i] = z[0][i]; if (combUsed) comb[1] = comb[0]; }
    bool combUsed = false;
    float q() const { return .707f + res * 8; }
    void set(int t, float cut, float r, double sr, const std::atomic<float> (&levels)[2][BANDS]) {
        bool same = t == type && cut == cutNow && r == res && sr == srNow;
        if (t == 13) for (int j = 0; j < 2; ++j) for (int i = 0; i < BANDS; ++i) { const float x = levels[j][i].load(std::memory_order_relaxed); same = same && x == levelsNow[j][i]; levelsNow[j][i] = x; }
        if (same) return;
        type = t; res = r; cutNow = cut; srNow = sr; const float top = float(sr * .45);
        const int kind = (t == 1 || t == 6 || t == 8 || t == 9 || t == 4 || t == 12) ? 1 : (t == 2 || t == 5) ? 2 : 0;
        auto gain = [&](float hz) { return (float) std::tan(MathConstants<double>::pi * jlimit(20.f, top, hz) / sr); };
        if (t == 12) { static const float vowel[3] = { .7f, 1.2f, 2.6f }; for (int i = 0; i < 3; ++i) f[i].set(1, gain(cut * vowel[i]), 4 + r * 8); }
        else if (t < 10) { const float tan = gain(cut); for (int i = 0; i < 4; ++i) f[i].set(kind, tan, i == 0 ? q() : .707f); }
        if (t == 13) for (int i = 0; i < BANDS; ++i) { const float hz = bandHz(i) * cut / 6000; g[i] = hz < top ? std::exp(levelsNow[0][i] + r * (levelsNow[1][i] - levelsNow[0][i])) * (i & 1 ? -1.f : 1.f) : 0.f; bg[i] = gain(hz); bh[i] = 1 / (1 + BANDW * bg[i] + bg[i] * bg[i]); }
        if (t > 13) {
            const float tan = gain(cut); one = tan / (1 + tan); tone = tan; for (auto& x : f) x.set(t == 16 ? 2 : t == 20 ? 1 : 0, tan, .707f);
            if (t == 16) f[0].set(2, tan, q()); if (t == 17 || t == 18) k4 = r * 3.96f; if (t == 19) f[0].set(0, tan, q()); if (t == 20) f[0].set(1, tan, q()), f[1].set(1, tan, 1);
            if (t == 23) { f[0].set(1, gain(cut / 1.7f), 1 + r * 6); f[1].set(1, gain(cut * 1.7f), 1 + r * 6); } if (t == 25) { f[0].set(1, gain(cut * .6f), 2 + r * 12); f[1].set(1, gain(cut * 2.2f), 2 + r * 12); }
            if (t == 26) { float hz3[3]; talk(cut, hz3); for (int i = 0; i < 3; ++i) f[i].set(1, gain(hz3[i]), 5 + r * 16); }
            if (t == 27 || t == 28) combUsed = true;
        }
        if (t == 10 || t == 11) combUsed = true;
        len = jlimit(1.f, 8190.f, float(sr / cut)); fb = (t == 11 ? -1.f : 1.f) * (.3f + .65f * r); if (t == 27) { fb = .8f + .195f * r; len = jmax(1.f, len - .5f); }
    }
    static constexpr float BANDW = .22f; // width of each drawn band
    // the three resonances of a mouth; the cutoff slides through oo, oh, ah, eh, ee
    static void talk(float cut, float* hz) {
        static const float v[5][3] = { { 300, 870, 2240 }, { 500, 900, 2450 }, { 760, 1220, 2600 }, { 530, 1840, 2480 }, { 280, 2250, 2950 } };
        const float p = jlimit(0.f, 3.999f, std::log2(cut / 100) / std::log2(100.f) * 4); const int k = (int) p; for (int i = 0; i < 3; ++i) hz[i] = v[k][i] * std::pow(v[k + 1][i] / v[k][i], p - k);
    }
    static float shelfGain(float res) { return std::pow(10.f, (res * 24 - 12) / 20); }
    // filters one channel in place
    void run(int ch, float* x, int n) {
        switch (type) {
            case 0: case 1: case 2: for (int i = 0; i < n; ++i) x[i] = f[0].run(ch, x[i]); return;
            case 3: case 5: case 6: for (int i = 0; i < n; ++i) x[i] = f[1].run(ch, f[0].run(ch, x[i])); return;
            case 7: for (int i = 0; i < n; ++i) x[i] = f[3].run(ch, f[2].run(ch, f[1].run(ch, f[0].run(ch, x[i])))); return;
            case 4: { const float k = 1 / q(); for (int i = 0; i < n; ++i) x[i] -= f[0].run(ch, x[i]) * k; return; }
            case 8: { const float k = (2 + res * 6) / q(); for (int i = 0; i < n; ++i) x[i] += f[0].run(ch, x[i]) * k; return; }
            case 9: { const float k = 2 / q(); for (int i = 0; i < n; ++i) x[i] -= f[0].run(ch, x[i]) * k; return; }
            case 12: { const float k = 1.5f / (4 + res * 8); for (int i = 0; i < n; ++i) x[i] = (f[0].run(ch, x[i]) + f[1].run(ch, x[i]) + f[2].run(ch, x[i])) * k; return; }
            case 13: { // two passes per band, so each one falls away steeply
                float* s1 = b1[ch][0]; float* s2 = b2[ch][0]; float* s3 = b1[ch][1]; float* s4 = b2[ch][1];
                for (int i = 0; i < n; ++i) {
                    float y[BANDS]; const float in = x[i];
                    for (int k = 0; k < BANDS; ++k) { const float hp = bh[k] * (in - s1[k] * (bg[k] + BANDW) - s2[k]), bp = hp * bg[k] + s1[k], lp = bp * bg[k] + s2[k]; s1[k] = hp * bg[k] + bp; s2[k] = bp * bg[k] + lp; y[k] = bp * BANDW; }
                    for (int k = 0; k < BANDS; ++k) { const float hp = bh[k] * (y[k] - s3[k] * (bg[k] + BANDW) - s4[k]), bp = hp * bg[k] + s3[k], lp = bp * bg[k] + s4[k]; s3[k] = hp * bg[k] + bp; s4[k] = bp * bg[k] + lp; y[k] = bp * g[k] * BANDW; }
                    float sum = 0; for (float v : y) sum += v; x[i] = sum;
                }
                return;
            }
            case 14: case 15: { float& a = z[ch][0]; for (int i = 0; i < n; ++i) { const float v = (x[i] - a) * one, low = v + a; a = low + v; x[i] = type == 14 ? low : x[i] - low; } return; }
            case 16: for (int i = 0; i < n; ++i) x[i] = f[3].run(ch, f[2].run(ch, f[1].run(ch, f[0].run(ch, x[i])))); return;
            case 17: case 18: { // four poles in a loop with soft saturation; Acid drives harder and listens one pole earlier
                float* a = z[ch]; const float G = one, inv = 1 / (1 + tone), G2 = G * G, solve = 1 / (1 + k4 * G2 * G2), drive = type == 18 ? 2.2f : 1.f, up = type == 18 ? 1 + k4 * .28f : 1 + k4 * .5f;
                for (int i = 0; i < n; ++i) {
                    const float S = (a[0] * G2 * G + a[1] * G2 + a[2] * G + a[3]) * inv; float v = std::tanh((x[i] * drive * up - k4 * S) * solve), third = 0;
                    for (int j = 0; j < 4; ++j) { const float d = (v - a[j]) * G; v = d + a[j]; a[j] = v + d; if (j == 2) third = v; }
                    x[i] = type == 18 ? third * .62f : v;
                }
                return;
            }
            case 19: for (int i = 0; i < n; ++i) x[i] = f[1].run(ch, std::tanh(1.6f * f[0].run(ch, std::tanh(x[i] * 3)))) * .8f; return;
            case 20: { const float k = 1.6f / std::sqrt(q()); for (int i = 0; i < n; ++i) x[i] = std::tanh(2 * k * f[0].run(ch, std::tanh(x[i] * 3))); return; }
            case 21: case 22: { const float k = shelfGain(res) - 1; for (int i = 0; i < n; ++i) { float& a = z[ch][0]; const float v = (x[i] - a) * one, low = v + a; a = low + v; x[i] += k * (type == 21 ? low : x[i] - low); } return; }
            case 23: { const float k = 1 / (1 + res * 6); for (int i = 0; i < n; ++i) { x[i] -= f[0].run(ch, x[i]) * k; x[i] -= f[1].run(ch, x[i]) * k; } return; }
            case 24: { float* a = z[ch]; const float c = (tone - 1) / (tone + 1), back = res * .85f; for (int i = 0; i < n; ++i) { float v = x[i] + a[6] * back; for (int j = 0; j < 6; ++j) { const float y = c * v + a[j]; a[j] = v - c * y; v = y; } a[6] = v; x[i] = (x[i] + v) * .5f; } return; }
            case 25: { const float k = 1.4f / (2 + res * 12); for (int i = 0; i < n; ++i) x[i] = (f[0].run(ch, x[i]) + f[1].run(ch, x[i])) * k * (1 + res); return; }
            case 26: { const float k = 2.2f / (5 + res * 16); for (int i = 0; i < n; ++i) x[i] = (f[0].run(ch, x[i]) + .8f * f[1].run(ch, x[i]) + .5f * f[2].run(ch, x[i])) * k * (1 + res); return; }
            case 27: { // a plucked-string loop: each trip round loses a little brightness
                const int whole = (int) len; const float part = len - whole; float* c = comb[ch].data(); int p = w; float& soft = z[ch][0];
                for (int i = 0; i < n; ++i) { const float back = c[(p - whole) & 8191] * (1 - part) + c[(p - whole - 1) & 8191] * part, y = x[i] + fb * (back + soft) * .5f; soft = back; c[p] = y; p = (p + 1) & 8191; x[i] = y * (1.12f - fb); }
                return;
            }
            case 28: { const int whole = (int) len; const float part = len - whole, m = .5f + .5f * res; float* c = comb[ch].data(); int p = w; for (int i = 0; i < n; ++i) { const float back = c[(p - whole) & 8191] * (1 - part) + c[(p - whole - 1) & 8191] * part; c[p] = x[i]; p = (p + 1) & 8191; x[i] = (x[i] + back * m) / (1 + m); } return; }
            case 29: { const float step = jmin(1.f, float(cutNow * 2 / srNow)), q2 = std::pow(2.f, 13 - 10 * res); float* a = z[ch]; for (int i = 0; i < n; ++i) { a[1] += step; if (a[1] >= 1) { a[1] -= 1; a[0] = std::round(x[i] * q2) / q2; } x[i] = a[0]; } return; }
            case 30: { const float step = float(cutNow / srNow), m = .3f + .7f * res; float& a = z[ch][0]; for (int i = 0; i < n; ++i) { a += step; if (a >= 1) a -= 1; x[i] *= 1 - m + m * 1.4f * std::sin(MathConstants<float>::twoPi * a); } return; }
            default: {
                const int whole = (int) len; const float part = len - whole, out = 1 - std::abs(fb) * .5f; float* c = comb[ch].data(); int p = w;
                for (int i = 0; i < n; ++i) { const float y = x[i] + fb * (c[(p - whole) & 8191] * (1 - part) + c[(p - whole - 1) & 8191] * part); c[p] = y; p = (p + 1) & 8191; x[i] = y * out; }
            }
        }
    }
    void advance(int n) { w = (w + n) & 8191; }
    static float response(int t, float hz, float cut, float res, const std::atomic<float> (&levels)[2][BANDS]) {
        const float Q = .707f + res * 8;
        auto D = [](float r, float q) { return std::sqrt((1 - r * r) * (1 - r * r) + (r / q) * (r / q)); };
        const float r = hz / cut, d = D(r, Q), d2 = D(r, .707f);
        if (t == 0) return 1 / d; if (t == 1) return r / d; if (t == 2) return r * r / d;
        if (t == 3) return 1 / (d * d2); if (t == 4) return std::abs(1 - r * r) / d;
        if (t == 5) return r * r * r * r / (d * d2); if (t == 6) return r / d * r / d2; if (t == 7) return 1 / (d * d2 * d2 * d2);
        if (t == 8) return 1 + (2 + res * 6) * r / Q / d; if (t == 9) return 1;
        if (t < 12) { const float b = (t == 11 ? -1.f : 1.f) * (.3f + .65f * res); return (1 - std::abs(b) * .5f) / std::sqrt(1 + b * b - 2 * b * std::cos(MathConstants<float>::twoPi * r)); }
        if (t == 13) return drawnResponse([&](int i) { const float a = levels[0][i].load(std::memory_order_relaxed); return a + res * (levels[1][i].load(std::memory_order_relaxed) - a); }, hz * 6000 / cut);
        if (t > 13) {
            using C = std::complex<float>; const C j(0, 1), s = j * r, pole = 1.f / (1.f + s); const float turn = MathConstants<float>::twoPi * r;
            auto low = [&](float at, float q) { const C x = j * (hz / at); return 1.f / (1.f + x / q + x * x); }; auto band = [&](float at, float q) { return low(at, q) * j * (hz / at); };
            switch (t) {
                case 14: return std::abs(pole); case 15: return std::abs(s * pole); case 16: { const C b = low(cut, .707f) * s * s; return std::abs(low(cut, Q) * s * s * b * b * b); }
                case 17: case 18: { const float k = res * 3.96f; const C p2 = pole * pole, p4 = p2 * p2, all = 1.f / (1.f + k * p4); return std::abs(t == 17 ? p4 * all * (1 + k * .5f) : p2 * pole * all * 2.2f * .62f * (1 + k * .28f)); }
                case 19: return std::abs(low(cut, Q) * low(cut, .707f)) * 3.84f; case 20: return std::abs(band(cut, Q)) * 9.6f / std::sqrt(Q);
                case 21: return std::abs(1.f + (shelfGain(res) - 1) * pole); case 22: return std::abs(1.f + (shelfGain(res) - 1) * s * pole);
                case 23: { const float q = 1 + res * 6; return std::abs((1.f - band(cut / 1.7f, q) / q) * (1.f - band(cut * 1.7f, q) / q)); }
                case 24: { const C a = (1.f - s) / (1.f + s), a6 = a * a * a * a * a * a; return std::abs(.5f * (1.f + a6 / (1.f - res * .85f * a6))); }
                case 25: { const float q = 2 + res * 12; return std::abs(band(cut * .6f, q) + band(cut * 2.2f, q)) * 1.4f / q * (1 + res); }
                case 26: { float v[3]; talk(cut, v); const float q = 5 + res * 16; return std::abs(band(v[0], q) + .8f * band(v[1], q) + .5f * band(v[2], q)) * 2.2f / q * (1 + res); }
                case 27: { const float b = .8f + .195f * res; return (1.12f - b) / std::abs(1.f - b * std::cos(MathConstants<float>::pi * hz / 44100) * std::exp(-j * turn)); }
                case 28: { const float m = .5f + .5f * res; return std::abs(1.f + m * std::exp(-j * turn)) / (1 + m); }
                case 29: { const float x = MathConstants<float>::pi * r * .5f; return x < .001f ? 1.f : std::abs(std::sin(x) / x); }
                default: { const float o = std::log2(r); return .5f + (.3f + .7f * res) * std::exp(-o * o * 60); } // ring modulation has no curve of its own, so this marks its pitch
            }
        }
        float y = 0; const float q = 4 + res * 8;
        static const float vowel[3] = { .7f, 1.2f, 2.6f };
        for (int i = 0; i < 3; ++i) { const float x = hz / (cut * vowel[i]); y += x / D(x, q) / q * 1.5f; }
        return y;
    }
    template <class Level> static float drawnResponse(Level level, float hz) {
        std::complex<float> sum; for (int i = 0; i < BANDS; ++i) { const float x = hz / bandHz(i); const auto b = std::complex<float>(0, x * BANDW) / std::complex<float>(1 - x * x, x * BANDW); sum += b * b * std::exp(level(i)) * (i & 1 ? -1.f : 1.f); } return std::abs(sum);
    }
    // finds band levels whose combined sound follows the drawn heights (neighbouring bands overlap, so they can't simply be copied)
    static void solve(const std::atomic<float>* heights, std::atomic<float>* out) {
        float want[BANDS], g[BANDS]; for (int i = 0; i < BANDS; ++i) { want[i] = jmax(.001f, bandGain(heights[i].load())); g[i] = want[i] * .6f; }
        static const auto grid = [] { std::vector<std::complex<float>> m((size_t) (BANDS * BANDS)); for (int f = 0; f < BANDS; ++f) for (int i = 0; i < BANDS; ++i) { const float x = bandHz(f) / bandHz(i); const auto b = std::complex<float>(0, x * BANDW) / std::complex<float>(1 - x * x, x * BANDW); m[(size_t) (f * BANDS + i)] = b * b * (i & 1 ? -1.f : 1.f); } return m; }();
        for (int pass = 0; pass < 60; ++pass) { float next[BANDS]; for (int f = 0; f < BANDS; ++f) { std::complex<float> sum; for (int i = 0; i < BANDS; ++i) sum += grid[(size_t) (f * BANDS + i)] * g[i]; next[f] = jlimit(1.0e-5f, 12.f, g[f] * std::pow(want[f] / jmax(1.0e-5f, std::abs(sum)), .7f)); } std::copy(next, next + BANDS, g); }
        for (int i = 0; i < BANDS; ++i) out[i] = std::log(g[i]);
    }
};

// envelope that always fades from wherever it is, even with Sustain at zero
struct Env {
    struct Settings { float a, d, s, r, ca = 0, cd = 0, cr = 0; }; Settings p { .005f, .3f, .8f, .2f };
    double sr = 44100, t = 0; float v = 0, from = 0; int stage = 0;
    static float bend(float x, float c) { return std::abs(c) < .01f ? x : (std::exp(6 * c * x) - 1) / (std::exp(6 * c) - 1); }
    double da = 0, dd = 0, dr = 0; float ka = 0, kd = 0, kr = 0;
    void setSampleRate(double x) { sr = x; work(); }
    void setParameters(const Settings& x) { if (std::memcmp(&x, &p, sizeof(p)) == 0) return; p = x; work(); }
    void work() {
        da = 1 / (jmax(.001f, p.a) * sr); dd = 1 / (jmax(.002f, p.d) * sr); dr = 1 / (jmax(.004f, p.r) * sr);
        auto k = [](float c) { return std::abs(c) < .01f ? 0.f : 1 / (std::exp(6 * c) - 1); }; ka = k(p.ca); kd = k(p.cd); kr = k(p.cr);
    }
    static float bent(float x, float c, float k) { return k == 0 ? x : (std::exp(6 * c * x) - 1) * k; }
    void reset() { v = 0; stage = 0; }
    void noteOn() { stage = 1; from = v; t = 0; }
    void noteOff() { if (stage > 0 && stage < 4) { stage = v > 0 ? 4 : 0; from = v; t = 0; } }
    bool isActive() const { return stage > 0; }
    float getNextSample() {
        if (stage == 1) { t += da; if (t >= 1) { v = 1; t = 0; stage = 2; } else v = from + (1 - from) * bent((float) t, p.ca, ka); }
        else if (stage == 2) { t += dd; if (t >= 1) stage = 3; else v = p.s + (1 - p.s) * (1 - bent((float) t, p.cd, kd)); }
        else if (stage == 3) v += (p.s - v) * .003f;
        else if (stage == 4) { t += dr; if (t >= 1) { v = 0; stage = 0; } else v = from * (1 - bent((float) t, p.cr, kr)); }
        return v;
    }
};

struct SpecFx { // moves one partial: x is its place in the harmonic series, where 1 is the note itself
    float x, gain = 1, turn = 0, extra = 0, extraGain = 0; // extra: a copy at this ratio
    static float dice(float n) { const float r = std::sin(n * 127.1f) * 43758.5f; return r - std::floor(r); }
    // loud: the partial's level against the loudest one. Smear, Vocode and Mask need more than one partial, so they happen outside
    void run(int mode, float a, float loud, float noteHz) {
        if (a < .0005f) return; const float oct = std::log2(jmax(.03f, x));
        switch (mode) {
            case 0: if (x > 1) x = 1 + (x - 1) * (1 + a * 3); break;            case 1: x += a * 32; break;
            case 3: gain *= jlimit(0.f, 1.f, (1 - a) * 10 + 1 - oct); break;    case 4: gain *= jlimit(0.f, 1.f, oct - a * 9 + 1); break;
            case 5: gain *= 1 - a * (1 - 2 * std::abs(x * .5f - std::round(x * .5f))); break;
            case 6: { const float d = oct - a * 7; gain *= .1f + 2 * std::exp(-d * d * 2); break; }
            case 7: turn += a * oct * oct * 3; break;                           case 8: gain *= 1 - a + a * 2 * dice(std::floor(oct * 12 + .5f)); break;
            case 9: gain *= 1 - a * (.5f - .5f * std::cos(MathConstants<float>::twoPi * x / (2 + a * 14))); break;
            case 10: gain *= loud > a * a ? 1.f : 0.f; break;                   case 11: { const float top = 4 + std::floor(a * 60); if (x <= top) x = top + 1 - x; break; }
            case 13: if (oct > 0) x = std::exp2(9 * std::pow(jmin(1.f, oct / 9), 1 / (1 + a * 1.5f))); break;
            case 14: if (oct > 0) x = std::exp2(9 * std::pow(jmin(1.f, oct / 9), 1 + a * 1.5f)); break;
            case 15: if (x > 1) x = std::pow(x, 1 + a * .6f); break;            case 16: if (x > 1) x = std::pow(x, 1 - a * .75f); break;
            case 17: x *= std::exp2((dice(std::round(oct * 24)) - .5f) * a * a * 1.2f); break;
            case 18: { const float near = jmax(1.f, std::round(x)), p = std::exp2(std::floor(std::log2(near))), fifth = near >= p * 1.75f ? p * 2 : near >= p * 1.25f && p > 1 ? p * 1.5f : p; x += (near - x) * jmin(1.f, a * 2); if (a > .5f) x *= std::pow(fifth / x, a * 2 - 1); break; } // onto the note's harmonics, then only its octaves and fifths
            case 19: extra = .5f; extraGain = a; break;  case 20: extra = 2; extraGain = a; break;  case 21: extra = 1.5f; extraGain = a; break;
            case 22: { float v[3]; Multi::talk(100 * std::pow(100.f, a), v); const float hz = x * noteHz; float y = .04f; for (int i = 0; i < 3; ++i) { const float d = std::log2(hz / v[i]) * 3.2f; y += (i == 0 ? 1.f : i == 1 ? .8f : .55f) * std::exp(-d * d); } gain *= y * 2; break; }
            case 23: gain *= std::exp2(oct * a * 1.5f); break;                  case 24: gain *= std::exp2(-oct * a * 2); break;
            case 25: gain *= 1 - jmin(1.f, a * 8) * (.5f - .5f * std::cos(MathConstants<float>::twoPi * (oct * 1.5f - a * 3))); break;
            case 26: { const float d = oct - a * 8; gain *= 1 - jmin(1.f, a * 10) * std::exp(-d * d * 3); break; }
            case 27: { const float l = std::log2(loud + 1.0e-5f), step = a * 7; gain *= std::exp2(std::round(l / step) * step - l) * (loud > .002f ? 1.f : 0.f); break; }
            case 28: gain *= std::pow(loud + .001f, -a * .9f) * loud / (loud + .004f); break;
            case 29: gain *= std::pow(loud, a * 2); break;                      case 30: x = std::exp2(oct + a * (8 - 2 * oct)); break;
            case 31: { const int n = 1 + roundToInt(a * 7); if ((jmax(1, roundToInt(x)) - 1) % n != 0) gain = 0; break; }
            default: break;
        }
    }
    static bool listens(int mode) { return mode == 12 || mode == 32; }
    static float borrowed(int mode, float a, float other) { return mode == 12 ? 1 - a + a * other / 75 : 1 - jmin(1.f, a * 4) * (1 - jlimit(0.f, 1.f, (other / 75 - a * .8f) * 4 + 1 - a)); }
    static float cut(float hz, float lo, float hi) { float g = 1; if (lo > 20.5f) { const float r = lo / jmax(1.f, hz), q = r * r * r; g /= 1 + q * q; } if (hi < 19900) { const float r = hz / hi, q = r * r * r; g /= 1 + q * q; } return g; }
};
// builds one note's spectral waveform; every note keeps its own position, scan and settings
struct SpectralEngine {
    Shared& s; dsp::FFT sFft { 11 }, half { 10 }, quarter { 9 }; Random rng; int limit = 1024, turn_ = 0; // higher notes hold fewer harmonics, so they need a smaller transform
    std::vector<float> sIn = std::vector<float>(4096), sOut = std::vector<float>(4096), sVoc = std::vector<float>(4096), sDry = std::vector<float>(4096);
    SpectralEngine(Shared& sh) : s(sh) {}
    struct Note {
        std::vector<float> a = std::vector<float>(Table::N + 1), b = std::vector<float>(Table::N + 1); int age = 0; float scan = 0; bool fresh = true;
        const Table* t = nullptr; float pos = -1, amt = -1, amt2 = -1, rest = 0; int mode = -1, mode2 = -1, mip = -1, ver = -1;
        void restart() { fresh = true; scan = 0; age = 0; t = nullptr; }
        static float read(const std::vector<float>& w, float ph) { const float x = ph * Table::N; const int i = jlimit(0, Table::N - 1, (int) x); return w[(size_t) i] + (x - i) * (w[(size_t) i + 1] - w[(size_t) i]); }
        float get(float ph, float mix) const { return mix >= 1 ? read(b, ph) : read(a, ph) * (1 - mix) + read(b, ph) * mix; }
    };
    // ---- plays a sample from its spectrum, so speed, pitch and tone are all independent. Overlapping frames are added into a ring that the voice reads ----
    static constexpr int W = SpecClip::W, B = SpecClip::B, HOP = W / 4, MAXP = SpecClip::MAXP, RING = W * 2;
    struct Cloud {
        std::vector<float> L = std::vector<float>(RING), R = std::vector<float>(RING), held = std::vector<float>(B), phase = std::vector<float>(32 * MAXP); std::vector<short> region = std::vector<short>(B);
        const SpecClip* clip = nullptr; double travelled = 0; int64 read = 0, next = 0; int late = 0, lastFrame = -1, loudFrame = 0, count = 0; bool fresh = true, done = false; float turn[16] {};
        void restart() { fresh = true; }
        void take(float& l, float& r) { const size_t i = (size_t) (read++ & (RING - 1)); l = L[i]; r = R[i]; L[i] = R[i] = 0; }
    };
    std::vector<std::complex<float>> zA = std::vector<std::complex<float>>(B), zB = std::vector<std::complex<float>>(B), zIn = std::vector<std::complex<float>>(W), zOut = std::vector<std::complex<float>>(W); std::vector<float> nextPhase = std::vector<float>(32 * MAXP); dsp::FFT big { 12 };
    struct Out { float x, gain, turn, extra, extraGain, dry, freq, own, drift; int from; }; Out parts[MAXP];
    static void spin(float p, float& c, float& k) { c = std::cos(p); k = std::sin(p); }
    template <class M> float playhead(Cloud& c, int o, float place, M mv) const {
        float a = mv(SST + o), b = mv(SEN + o); if (a > b) std::swap(a, b); if (b - a < .002f) { a = jmin(a, .998f); b = a + .002f; }
        const float held = s.scrub[o].load(std::memory_order_relaxed), span = b - a, scan = mv(SSC + o); const int play = (int) mv(SLP + o); c.done = false; if (held >= 0) { c.travelled = held - place; return held; }
        place = jlimit(a, b, place); if (play == 2 && scan < 0 && place <= a + .0005f) place = b;
        const double raw = place + c.travelled - a; if (play == 2) { c.done = scan != 0 && (raw > span || raw < 0) && std::abs(c.travelled) > 0; return a + jlimit(0.f, span, (float) raw); }
        if (raw >= 0 && raw <= span) return a + (float) raw; if (play == 0) return a + float(raw - std::floor(raw / span) * span); const double t = raw - std::floor(raw / (span * 2)) * span * 2; return a + float(t > span ? span * 2 - t : t);
    }
    static float speedOf(float scan) { return (scan < 0 ? -4.f : 4.f) * scan * scan; } // halfway round is the speed it was recorded at
    template <class M> void frame(Cloud& c, int o, int count, const float* inc, const float* pl, const float* pr, float place, float amt, M mv, double sr, bool show, std::complex<float>* A, std::complex<float>* Bz) {
        const SpecClip& clip = *c.clip; const float at = playhead(c, o, place, mv); c.travelled += speedOf(mv(SSC + o)) * HOP / sr / clip.seconds; const float pi = MathConstants<float>::pi;
        if (show) { s.visPos[o] = at; s.visWarp[o] = amt; for (auto& x : s.bars[o]) x.store(x.load(std::memory_order_relaxed) * .7f, std::memory_order_relaxed); }
        int f = jlimit(0, clip.frames - 1, roundToInt(at * clip.seconds * clip.sr / clip.hop)); const float a2 = mv(SA2 + o), noise = mv(SNO + o), mix = mv(SMX + o), lo = mv(SLO + o), hi = mv(SHI + o), timbre = mv(STM + o) / 12; const int mode = (int) mv(o == 3 ? (int) OD + 1 : SPM + o), mode2 = (int) mv(SM2 + o);
        const float smear = jmax(mode == 2 ? amt : 0.f, a2 > .001f && mode2 == 2 ? a2 : 0.f), keep = smear > .001f ? std::pow(smear, .25f) * .985f : 0.f; const bool quiet = c.done || clip.top[(size_t) f] < 1.0e-4f; if (! quiet) c.loudFrame = f; else if (keep > 0) f = c.loudFrame;
        if (quiet && keep <= 0) { c.lastFrame = -1; return; }
        const auto* X = clip.at(f); const auto* P = clip.peaks.data() + clip.first[(size_t) f]; const int peaks = clip.first[(size_t) f + 1] - clip.first[(size_t) f]; if (peaks == 0) { c.lastFrame = -1; return; }
        const float binToX = float(clip.sr / W / clip.root), noteHz = float(inc[count / 2] * sr), loudest = 1 / jmax(1.0e-6f, clip.top[(size_t) f]); float env[40]; const bool shape = std::abs(timbre) > .001f; if (shape) envelope([&](int k) { return std::abs(X[k]); }, B, binToX, env);
        if (SpecFx::listens(mode) || (a2 > .001f && SpecFx::listens(mode2))) listen(o); const auto other = [&](float x) { const int h = jlimit(1, 1023, roundToInt(x)); return std::abs(sVoc[(size_t) h * 2]) + std::abs(sVoc[(size_t) h * 2 + 1]); };
        float heights[33]; for (int i = 0; i < 32; ++i) heights[i] = bandGain(s.harm[o][i].load(std::memory_order_relaxed)); heights[32] = heights[31];
        const auto tone = [&](float x) { const float p = jlimit(0.f, 31.f, std::log2(jmax(1.f, x)) * 3.2f); const int i = (int) p; return (heights[i] + (heights[jmin(32, i + 1)] - heights[i]) * (p - i)) * SpecFx::cut(x * noteHz, lo, hi); };
        double before = 1.0e-9, after = 1.0e-9;
        const float moved = c.lastFrame >= 0 ? float(f - c.lastFrame) * clip.hop : 0.f; const auto* was = c.lastFrame >= 0 ? clip.at(c.lastFrame) : nullptr; const auto* wasP = c.lastFrame >= 0 ? clip.peaks.data() + clip.first[(size_t) c.lastFrame] : nullptr;
        for (int i = 0; i < peaks; ++i) { // the effects, once for each partial
            // how this partial really moved since the last frame: played untouched, the sample comes back exactly as it was
            const int bin = P[i].at; float freq = P[i].freq, drift = 0; int from = 0; const float own = std::arg(X[bin]);
            if (was != nullptr) { const float then = std::arg(was[bin]); from = c.region[(size_t) bin]; drift = SpecClip::wrap(then - std::arg(was[wasP[from].at])); if (std::abs(moved) >= 256 && std::abs(moved) <= 2048) { const float turn = 2 * pi * moved / W; freq += jlimit(-3.f, 3.f, SpecClip::wrap(own - then - std::fmod(turn * freq, 2 * pi)) / turn); } }
            const float x = jmax(.01f, freq * binToX); SpecFx p; p.x = x; float g = 1; const float mag = P[i].mag; if (keep > 0) { auto& h = c.held[(size_t) P[i].at]; h = h * keep + (quiet ? 0.f : mag) * (1 - keep); g = jmin(200.f, h / mag); }
            p.run(mode, amt, mag * loudest, noteHz); if (SpecFx::listens(mode)) p.gain *= SpecFx::borrowed(mode, amt, other(x)); const float e1 = p.extra, eg1 = p.extraGain; if (a2 > .001f) { p.run(mode2, a2, mag * loudest, noteHz); if (SpecFx::listens(mode2)) p.gain *= SpecFx::borrowed(mode2, a2, other(x)); } if (p.extra == 0) { p.extra = e1; p.extraGain = eg1; }
            if (shape) p.gain *= shifted(env, std::log2(jmax(.5f, p.x)), timbre); before += mag * mag; const float wet = mag * p.gain * g; after += wet * wet * (1 + p.extraGain * p.extraGain); parts[i] = { p.x, p.gain * g, p.turn, p.extra, p.extraGain, tone(x), freq, own, drift, from };
        }
        if (keep > 0) for (int k = 0; k < B; ++k) if (quiet) c.held[(size_t) k] *= .9995f;
        const float even = keep > 0 ? 1 + smear * 1.2f : jlimit(.02f, 4.f, (float) std::sqrt(before / after)), toBin = (float) W; const bool restart = c.lastFrame < 0;
        const auto add = [&](const SpecClip::Peak& p, float fb, float rot, float g, float l, float r) {
            if (g < 1.0e-5f || fb < .5f || fb > B - 2) return; const int shift = roundToInt(fb - p.freq), from = jmax((int) p.lo, 1 - shift), to = jmin((int) p.hi, B - 2 - shift); float cs, sn; spin(rot, cs, sn); const std::complex<float> w(cs * g, sn * g);
            for (int k = from; k <= to; ++k) { std::complex<float> y(X[k].real() * w.real() - X[k].imag() * w.imag(), X[k].real() * w.imag() + X[k].imag() * w.real()); if (noise > 0) { float nc, ns; spin((rng.nextFloat() * 2 - 1) * pi * noise, nc, ns); y = { y.real() * nc - y.imag() * ns, y.real() * ns + y.imag() * nc }; } A[k + shift] += y * l; if (Bz != nullptr) Bz[k + shift] += y * r; }
        };
        const int dries = mix < .999f ? 2 : 1;
        for (int u = 0; u < count; ++u) for (int d = 0; d < dries; ++d) {
            const float* old = c.phase.data() + (size_t) ((d * 16 + u) * MAXP); float* now = nextPhase.data() + (size_t) ((d * 16 + u) * MAXP); const float l = Bz != nullptr ? pl[u] : 1.f, r = Bz != nullptr ? pr[u] : 0.f, hz = float(inc[u] * sr);
            for (int i = 0; i < peaks; ++i) {
                const auto& p = P[i]; const auto& q = parts[i]; const float own = q.own, x = d == 1 ? q.freq * binToX : q.x, fb = x * inc[u] * toBin; const bool begin = restart || u >= c.count || (p.hit && f != c.lastFrame);
                float ph = begin ? own + c.turn[u] : old[q.from] + q.drift + 2 * pi * fb * HOP / W; ph -= 4 * pi * std::floor(ph / (4 * pi)); now[i] = ph; // kept over two turns so that half-speed copies stay in step
                if (d == 1) { add(p, fb, ph - own, (1 - mix) * q.dry, l, r); continue; } const float g = q.gain * even * mix; if (g < 1.0e-5f) continue; juce::ignoreUnused(hz);
                add(p, fb, ph + q.turn - own, g * tone(x), l, r); if (q.extraGain > .001f) add(p, fb * q.extra, ph * q.extra + q.turn - own, g * q.extraGain * tone(x * q.extra), l, r);
                if (show && u == 0) { auto& bar = s.bars[o][jlimit(0, 127, int(std::log2(jmax(1.f, x)) * 12.8f))]; const float v = p.mag * g * tone(x) * clip.level * .5f; if (v > bar.load(std::memory_order_relaxed)) bar.store(v, std::memory_order_relaxed); }
            }
        }
        for (int d = 0; d < dries; ++d) for (int u = 0; u < count; ++u) std::copy(nextPhase.begin() + (d * 16 + u) * MAXP, nextPhase.begin() + (d * 16 + u) * MAXP + peaks, c.phase.begin() + (d * 16 + u) * MAXP);
        if (dries == 1) std::copy(c.phase.begin(), c.phase.begin() + count * MAXP, c.phase.begin() + 16 * MAXP);
        for (int i = 0; i < peaks; ++i) for (int k = i == 0 ? 0 : P[i].lo; k <= (i + 1 == peaks ? B - 1 : P[i].hi); ++k) c.region[(size_t) k] = (short) i; c.lastFrame = f; c.count = count;
    }
    // one transform turns two spectra into sound: the left and right of a frame, or two frames in a row
    void emit(Cloud& c, int64 startA, int64 startB, float la, float ra, float lb, float rb) {
        for (int k = 1; k < B - 1; ++k) { const float sign = k & 1 ? -1.f : 1.f; const auto a = zA[(size_t) k] * sign, b = zB[(size_t) k] * sign; zIn[(size_t) k] = { a.real() - b.imag(), a.imag() + b.real() }; zIn[(size_t) (W - k)] = { a.real() + b.imag(), b.real() - a.imag() }; } zIn[0] = zIn[(size_t) B - 1] = 0;
        big.perform(zIn.data(), zOut.data(), true); const auto& w = SpecClip::hann(); const float g = c.clip->level / 1.5f;
        const auto lay = [&](int64 start, bool second, float l, float r) { for (int i = (int) std::min<int64>(W, std::max<int64>(0, c.read - start)); i < W; ++i) { const float y = (second ? zOut[(size_t) i].imag() : zOut[(size_t) i].real()) * w[(size_t) i] * g; const size_t at = (size_t) ((start + i) & (RING - 1)); c.L[at] += y * l; c.R[at] += y * r; } };
        lay(startA, false, la, ra); lay(startB, true, lb, rb); std::fill(zA.begin(), zA.end(), std::complex<float>()); std::fill(zB.begin(), zB.end(), std::complex<float>());
    }
    template <class M> void feed(Cloud& c, int o, int count, const float* inc, const float* pl, const float* pr, float place, float amt, M mv, double sr, int need, bool show) {
        const SpecClip* clip = s.clipSpec[o].get(); if (c.fresh || clip != c.clip) { // start as if it had already been playing, so the attack is there from the first sample
            c.clip = clip; std::fill(c.L.begin(), c.L.end(), 0.f); std::fill(c.R.begin(), c.R.end(), 0.f); std::fill(c.held.begin(), c.held.end(), 0.f); c.read = c.next = 0; c.travelled = 0; c.lastFrame = -1; c.count = 0; c.late = 1 + rng.nextInt(240); c.fresh = false; for (int u = 0; u < 16; ++u) c.turn[u] = u == count / 2 ? 0.f : rng.nextFloat() * MathConstants<float>::twoPi;
            if (count == 1) { frame(c, o, 1, inc, pl, pr, place, amt, mv, sr, show, zA.data(), nullptr); frame(c, o, 1, inc, pl, pr, place, amt, mv, sr, show, zB.data(), nullptr); emit(c, -HOP * 2, -HOP, pl[0], pr[0], pl[0], pr[0]); }
            else for (int k = 2; k > 0; --k) { frame(c, o, count, inc, pl, pr, place, amt, mv, sr, show, zA.data(), zB.data()); emit(c, -HOP * k, -HOP * k, 1, 0, 0, 1); }
        }
        while (c.read + need > c.next + c.late) { // each note works at its own moment, so chords don't pile up
            frame(c, o, count, inc, pl, pr, place, amt, mv, sr, show, zA.data(), count > 1 ? zB.data() : nullptr); if (count > 1) emit(c, c.next, c.next, 1, 0, 0, 1); else emit(c, c.next, c.next, pl[0], pr[0], 0, 0); c.next += HOP;
        }
    }
    // call at least every 512 samples; does nothing unless something moved
    template <class M> void update(Note& n, int o, int mip, float place, float amt, M mv, double sr, bool show, float noteHz = 261.6f) {
        if (! n.fresh && n.age < 512) return;
        const Table& t = s.spectralSource(o); const float a2 = mv(SA2 + o), scan = mv(SSC + o), noise = mv(SNO + o); const int mode = (int) mv(o == 3 ? (int) OD + 1 : SPM + o), mode2 = (int) mv(SM2 + o), ver = s.harmVer[o].load();
        if (! n.fresh) n.scan += scan * scan * scan * 2 * float(jmin(n.age, 4096) / sr);
        float pos = std::fmod(std::abs(place + n.scan), 2.f); if (pos > 1) pos = 2 - pos;
        const float st = mv(SST + o), en = mv(SEN + o), lo = mv(SLO + o), hi = mv(SHI + o), timbre = mv(STM + o), mix = mv(SMX + o), rest = st + en * 3 + lo * .1f + hi + timbre * 11 + mix * 7 + (lo > 20.5f || hi < 19900 ? noteHz * .01f : 0.f); const bool filtered = lo > 20.5f || hi < 19900;
        if (st > 0 || en < 1) pos = jmin(st, en) + pos * std::abs(en - st); if ((int) mv(SLP + o) == 2 && scan != 0 && std::abs(n.scan) > 1 - place) pos = scan > 0 ? en : st;
        if (show) { s.visPos[o] = pos; s.visWarp[o] = amt; }
        const bool same = &t == n.t && pos == n.pos && amt == n.amt && mode == n.mode && ! SpecFx::listens(mode) && noise <= 0 && rest == n.rest && a2 == n.amt2 && mode2 == n.mode2 && ! (a2 > .001f && SpecFx::listens(mode2)) && mip == n.mip && ver == n.ver;
        if (same && ! n.fresh) { if (n.age < 1 << 20) n.a = n.b; n.age = 1 << 20; return; }
        n.t = &t; n.pos = pos; n.amt = amt; n.amt2 = a2; n.mode = mode; n.mode2 = mode2; n.rest = rest; n.mip = mip; n.ver = ver;
        const int N = Table::N; std::fill(sIn.begin(), sIn.end(), 0.f);
        const int F = mip >= 3 ? 512 : mip >= 1 ? 1024 : N; auto& fwd = F == N ? sFft : F == 1024 ? half : quarter; limit = jmin(F / 2, (1024 >> mip) + 1);
        for (int i = 0; i < F; ++i) sIn[(size_t) i] = t.get(pos, F == N ? 0 : F == 1024 ? 1 : 2, float(i) / F) * (N / F);
        fwd.performRealOnlyForwardTransform(sIn.data()); if (mix < .999f) sDry = sIn; morph(o, mode, amt, noteHz);
        if (a2 > .001f) { std::swap(sIn, sOut); morph(o, mode2, a2, noteHz); }
        if (mix < .999f) for (int h = 2; h < limit * 2; ++h) sOut[(size_t) h] = sOut[(size_t) h] * mix + sDry[(size_t) h] * (1 - mix);
        if (std::abs(timbre) > .01f) { float env[40]; envelope([&](int h) { return std::abs(sOut[(size_t) h * 2]) + std::abs(sOut[(size_t) h * 2 + 1]); }, limit, 1, env); for (int h = 1; h < limit; ++h) { const float g = shifted(env, logs()[(size_t) h], timbre / 12); sOut[(size_t) h * 2] *= g; sOut[(size_t) h * 2 + 1] *= g; } }
        float heights[33]; for (int i = 0; i < 32; ++i) heights[i] = bandGain(s.harm[o][i].load()); heights[32] = heights[31];
        const int top = 1024 >> mip; double power = 1.0e-9;
        for (int h = 1; h <= N / 2; ++h) {
            if (h >= jmax(limit, 2) * 5 && h > top) { std::fill(sOut.begin() + h * 2, sOut.end(), 0.f); break; }
            float& re = sOut[(size_t) h * 2]; float& im = sOut[(size_t) h * 2 + 1]; if (h == N / 2) { re = im = 0; break; }
            const float at = jmin(30.999f, logs()[(size_t) h] * 3.2f); const int i = (int) at; float g = heights[i] + (heights[i + 1] - heights[i]) * (at - i); if (filtered) g *= SpecFx::cut(h * noteHz, lo, hi);
            if (noise > 0) { const float turn = (rng.nextFloat() * 2 - 1) * MathConstants<float>::pi * noise * jmin(1.f, .25f + h * .04f), c = std::cos(turn), k = std::sin(turn), r = re; re = r * c - im * k; im = r * k + im * c; }
            re *= g; im *= g; power += (double) re * re + (double) im * im; if (h > top) re = im = 0;
        }
        sOut[0] = sOut[1] = 0; sFft.performRealOnlyInverseTransform(sOut.data());
        float peak = 1.0e-4f; for (int i = 0; i < N; ++i) peak = jmax(peak, std::abs(sOut[(size_t) i]));
        const float rms = (float) std::sqrt(2 * power) / N, gain = jmin(.5f / jmax(1.0e-6f, rms), 1 / peak, 5.f); // even loudness for every setting, within reason
        if (! n.fresh) n.a.swap(n.b);
        for (int i = 0; i <= N; ++i) n.b[(size_t) i] = sOut[(size_t) (i % N)] * gain;
        if (n.fresh) n.a = n.b;
        n.age = n.fresh ? (turn_ = (turn_ + 149) % 500) : 0; n.fresh = false; // stagger notes so they never all refresh together
        if (show) for (int l : { 0, 2 }) std::copy(n.b.begin(), n.b.end(), s.spec[(size_t) o].at(1, l));
    }
    static const std::vector<float>& logs() { static const std::vector<float> l = [] { std::vector<float> v(1025); for (int i = 1; i < 1025; ++i) v[(size_t) i] = std::log2((float) i); return v; }(); return l; }
    // the outline of a spectrum in quarter octaves, and how much louder or quieter a partial gets when that outline slides
    template <class Mag> static void envelope(Mag mag, int count, float binToX, float* env) { float n[40] {}; std::fill(env, env + 40, 0.f); for (int k = 1; k < count; ++k) { const int i = jlimit(0, 39, int((std::log2(k * binToX) + 1) * 4)); const float m = mag(k); env[i] += m * m; n[i] += 1; } float last = 0; for (int i = 0; i < 40; ++i) { env[i] = n[i] > 0 ? std::sqrt(env[i] / n[i]) : last; last = env[i]; } float was = env[0]; for (int i = 1; i < 39; ++i) { const float now = env[i]; env[i] = (was + now * 2 + env[i + 1]) * .25f; was = now; } }
    static float shifted(const float* env, float oct, float by) { const auto at = [&](float o) { const float p = jlimit(0.f, 38.99f, (o + 1) * 4); const int i = (int) p; return env[i] + (env[i + 1] - env[i]) * (p - i); }; const float here = at(oct); return here < 1.0e-7f ? 0.f : jmin(30.f, at(oct - by) / here); }
    void listen(int o) { const int N = Table::N, q = o == 0 ? 1 : 0; std::fill(sVoc.begin(), sVoc.end(), 0.f); for (int i = 0; i < N; ++i) sVoc[(size_t) i] = s.table(q).get(s.visPos[q], 0, float(i) / N); sFft.performRealOnlyForwardTransform(sVoc.data()); }
    void morph(int o, int mode, float a, float noteHz) {
        const int N = Table::N; std::fill(sOut.begin(), sOut.end(), 0.f);
        float smear = 0, loud = 1.0e-4f;
        for (int h = 1; h < limit; ++h) loud = jmax(loud, std::abs(sIn[(size_t) h * 2]) + std::abs(sIn[(size_t) h * 2 + 1]));
        if (SpecFx::listens(mode)) listen(o);
        if (mode > 12 && mode != 32) {
            float peak = 1.0e-4f; for (int h = 1; h < limit; ++h) peak = jmax(peak, sIn[(size_t) h * 2] * sIn[(size_t) h * 2] + sIn[(size_t) h * 2 + 1] * sIn[(size_t) h * 2 + 1]); peak = std::sqrt(peak);
            for (int h = 1; h < limit; ++h) {
                const float re = sIn[(size_t) h * 2], im = sIn[(size_t) h * 2 + 1]; SpecFx p; p.x = (float) h; p.run(mode, a, std::sqrt(re * re + im * im) / peak, noteHz); const auto put = [&](float x, float g) { const int lo = (int) x; const float f = x - lo; for (int k = 0; k < 2; ++k) { const int to = lo + k; const float w = k ? f : 1 - f; if (w > .001f && to > 0 && to < N / 2) { sOut[(size_t) to * 2] += re * g * w; sOut[(size_t) to * 2 + 1] += im * g * w; } } };
                put(p.x, p.gain); if (p.extra > 0) { const float x = p.x * p.extra; if (std::abs(x - std::round(x)) < .01f) put(x, p.gain * p.extraGain); }
            }
            return;
        }
        for (int h = 1; h < limit; ++h) {
            float re = sIn[(size_t) h * 2], im = sIn[(size_t) h * 2 + 1], g = 1; int to = h;
            const float oct = logs()[(size_t) h];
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
            if (mode == 32) g = SpecFx::borrowed(32, a, std::abs(sVoc[(size_t) h * 2]) + std::abs(sVoc[(size_t) h * 2 + 1]));
            if (to < N / 2) { sOut[(size_t) to * 2] += re * g; sOut[(size_t) to * 2 + 1] += im * g; }
        }
    }
};

struct Voice : SynthesiserVoice {
    // declicking: controls glide over about 2 ms, and any sudden jump is bridged by a short fading offset
    struct Smooth { const void* table = nullptr; int sig = -1; float lvl = 0, pos = 0, amt = 0, phs = 0, out[2] {}, off[2] {}; } sm[4];
    Attractor chaos[LFOS]; Random more; // LFOs 5 and 6 have their own dice
    float volS = 1, lastOut[2] {}, bridge[2] {}, subS = 0, noiseS = 0, sampS = 0; int routeSig = -1; bool snap = true, jump = false;
    const Shared& s; Env amp, mod; Multi multi[3]; Env e3, e4; double smp = 0, clipPos[4][16] {};
    static float read(const AudioBuffer<float>& b, double p) {
        const int i = (int) p; if (p < 0 || i + 1 >= b.getNumSamples()) return 0;
        const float f = float(p - i); return b.getSample(0, i) * (1 - f) + b.getSample(0, i + 1) * f;
    }
    float playClip(int o, int u, float pos, float loop, double step) {
        const auto& b = *s.clip[o]; const double len = b.getNumSamples(); double& p = clipPos[o][u];
        if (p < 0) p = pos * len * .999;
        float x = read(b, p); if (len - p < 200) x *= (float) jmax(0.0, (len - p) / 200); p += step;
        if (loop > .001f) { const double a = pos * len * .999, z = jmin(len - 1, a + jmax(64.0, loop * len)); const double fade = jmin(400.0, (z - a) * .25); // crossfade the loop point
            if (p > z - fade && p < z) { const float f = float((p - (z - fade)) / fade); x = x * (1 - f) + (a >= fade ? read(b, p - (z - a)) : 0.f) * f; }
            if (p >= z) p = a + std::fmod(p - a, jmax(1.0, z - a)); }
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
    float ph[4][16] {}, subPh = 0, lfoPh[LFOS] {}, held[LFOS] {}, last[SRCS] {},  other[4] {}, cur = 60, rnd = 0, envVal = 0, vel = 0, bend = 0; int note = 60;
    SpectralEngine& engine; SpectralEngine::Note spc[4]; SpectralEngine::Cloud cloud[4]; float gainS = 1;
    Voice(const Shared& sh, SpectralEngine& en) : s(sh), engine(en) {}
    bool canPlaySound(SynthesiserSound*) override { return true; }
    float glideK = .01f;
    void prepare(double sr) { glideK = 1 - std::exp(-1 / float(.0018 * sr)); for (auto& q : os) q.base = 1.0e9f; pitchNow = 1.0e9f; amp.setSampleRate(sr); mod.setSampleRate(sr); for (auto& x : multi) x.prepare(sr); e3.setSampleRate(sr); e4.setSampleRate(sr);  }
    void startNote(int n, float velocity, SynthesiserSound*, int wheel) override {
        note = n; vel = velocity; cur = s.gv(GLIDE) > 0 ? s.lastNote : (float) n;
        const_cast<Shared&>(s).lastNote = (float) n; rnd = rng.nextFloat(); envVal = 0; pitchWheelMoved(wheel); subPh = 0;
        for (int i = 0; i < LFOS; ++i) {
            const bool free = (int) s.gv(modeP(i)) == 2; lfoPh[i] = free ? s.freePh[i] : 0.f;
            const int sh = (int) s.gv(lfoP(i)); if (sh > 5) chaos[i] = free && s.freeChaos[i].kind == sh ? s.freeChaos[i] : Attractor::start(sh, i);
        }
        for (int i = 0; i < LFOS; ++i) held[i] = (i < 4 ? rng : more).nextFloat() * 2 - 1;
        for (auto& o : ph) for (auto& x : o) x = rng.nextFloat(); lean = 0; for (auto& x : ride) x.top = 1; dcS[0] = dcS[1] = 0; dcOn = false;
        for (int i = 0; i < LFOS; ++i) if (s.tracks(i) && s.isUsed(lfoSource(i)) && (int) s.gv(modeP(i)) != 2) { for (auto& o : ph) o[0] = 0; break; } // both start together, so every note has the same tone
        amp.reset(); mod.reset(); for (auto& x : multi) x.reset(); for (auto& x : silent) x = 1 << 20; twin = true;
        snap = jump = true; for (auto& x : sm) x = Smooth(); for (auto& x : spc) x.restart(); for (auto& x : cloud) x.restart(); const_cast<Shared&>(s).newest = this;
        for (auto& o : clipPos) for (auto& x : o) x = -1;
        e3.reset(); e4.reset(); e3.noteOn(); e4.noteOn(); smp = 0; amp.noteOn(); mod.noteOn();
    }
    void slideTo(int n) { note = n; const_cast<Shared&>(s).lastNote = (float) n; }
    void stopNote(float, bool tail) override { if (tail) { amp.noteOff(); mod.noteOff(); e3.noteOff(); e4.noteOff(); } else { amp.reset(); clearCurrentNote(); } }
    void pitchWheelMoved(int w) override { bend = 2.f * (w - 8192) / 8192.f; }
    void controllerMoved(int, int) override {}
    static float warp(int type, float a, float p) {
        if (type == 1) return p / (p + (1 + a * 7) * (1 - p));
        if (type == 2) { const float x = p * (1 + a * 7); return x - std::floor(x); }
        if (type == 3) return p + a * ((p < .5f ? p * 2 : 2 - p * 2) * .999f - p);
        if (type == 4) { const float w = 1 - a * .9f; return p < w ? p / w : 0.f; }
        if (type == 5) { const float q = 256 - a * 252; return std::floor(p * q) / q; }
        const float tau = MathConstants<float>::twoPi;
        if (type == 8) { const float x = p * (1 + a * 7), t = x - 2 * std::floor(x * .5f); return t < 1 ? t : 2 - t; } // sync that turns round instead of restarting
        if (type == 9 || type == 10) { const float s = p * 2 - 1, e = type == 9 ? 1 + a * 4 : 1 / (1 + a * 4); return ((s < 0 ? -1.f : 1.f) * std::pow(std::abs(s), e) + 1) * .5f; }
        if (type == 11) { const float x = p * (1 + a * 7); return x - std::floor(x); }
        if (type == 14 || type == 15) { const float x = p + a * (type == 14 ? .4f : .3f) * std::sin(tau * p * (type == 14 ? 1.f : 3.f)); return x - std::floor(x); }
        return p;
    }
    // warps that change the wave's height rather than its timing; p is the untouched place in the cycle
    template <class Read> static float bendLevel(int type, float a, float p, float at, float y, Read read) {
        switch (type) {
            case 11: { const float w = .5f - .5f * std::cos(MathConstants<float>::twoPi * p), m = jmin(1.f, a * 4); return y * (1 - m + m * w * 1.6f); } // fades each restart, so no hard edge
            case 12: return p < 1 - a * .5f ? y : -y;
            case 20: { const float z = y * (1 + a * 7) + 1, f = z - 4 * std::floor(z * .25f); return f < 2 ? f - 1 : 3 - f; }
            case 21: return a < .001f ? y : std::tanh(y * a * 12) / std::tanh(a * 12);
            case 22: return jlimit(-1.f, 1.f, y * (1 + a * 11));
            case 23: { const float c = 1 - a, q = 1 + 60 * c * c * c, m = jmin(1.f, a * 20); return y + m * (std::round(y * q) / q - y); }
            case 24: return (y + read(at + a * .5f)) * .5f;
            case 25: return (y - a * read(at + .5f)) / (1 + a);
            default: return y;
        }
    }
    static float fractional(float x) { return x - std::floor(x); }
    // which oscillator a warp listens to: -1 for none
    static int listens(int o, int type) { return type == 6 || type == 7 || type == 18 ? (o == 0 ? 1 : 0) : type == 16 || type == 19 ? (o == 2 ? 1 : 2) : -1; }
    // the warped wave for the display
    static float preview(const Table& t, float pos, int mip, int type, float a, float p) {
        const auto read = [&](float x) { return t.get(pos, mip, fractional(x)); };
        float at = warp(type, a, p); if (type == 13) at = fractional(at + a * .28f * read(at)); if (type == 17) at = fractional(at + a * .06f * std::sin(p * 9127.f));
        return bendLevel(type, a, p, at, read(at), read);
    }
    struct Osc { const Table* t = nullptr; float pos = 0, amt = 0, lvl = 0, inc[16] {}, l[16] {}, r[16] {}, base = 1.0e9f, det = 0; int count = 0, mip = 0, type = 0, kind = 0; bool sampled = false; } os[4];
    int silent[3] {}, typeNow[3] {}; float open[3] { 1, 1, 1 }; bool twin = true; int sendTo[4] {}, sentTo[4] {}; float moved[4] { 1, 1, 1, 1 }; // an oscillator fades from its old filter to its new one
    // LFOs that follow the note run as fast as the note does, so everything they move is worked out for every sample
    struct Lanes { uint32 from = 0, legacy = 0; float at[16][SRCS] {}, calm[SRCS] {}, old[16][8] {}; } lane; float lean = 0, dcS[2] {}; bool dcOn = false;
    struct Ride { bool pos = false, amt = false, lvl = false, pitch = false, phs = false; float p[16] {}, a[16] {}, l[16] {}, r[16] {}, h[16] {}, phase = 0, top = 1; } ride[4];
    float keyedWave(int sh, int i, float p, float inc) const {
        if (sh == 4) return held[i]; if (sh > 5) return chaos[i].value(); if (sh < 2) return shape(sh, p);
        float sum = 0; for (int k = 0; k < 4; ++k) { float q = p + inc * (k + .5f) * .25f; q -= std::floor(q); // averaged over the sample, which keeps sharp edges from ringing
            if (sh == 5) { const float x = q * 256 - .5f; const int a = (int) std::floor(x); const float f = x - a, u = s.curve[i][jlimit(0, 255, a)].load(std::memory_order_relaxed), v = s.curve[i][jlimit(0, 255, a + 1)].load(std::memory_order_relaxed); sum += u + f * (v - u); } else sum += shape(sh, q); }
        return sum * .25f;
    }
    float pitchNow = 1.0e9f, subInc = 0; // twin: left and right have been identical since the note began
    // semitones above the played note, following another oscillator in ratio mode
    float tuning(int o, int depth, const float* lv, bool whole = true) const {
        const int b = oscBase(o), mode = (int) s.fast(TMODE + o, lv);
        float steps = s.fast(b + 4, lv); if (whole) steps = std::round(steps);
        if (mode > 0) steps = 12 * std::log2(steps >= 0 ? steps + 1 : 1 / (1 - steps));
        if (mode == 2) {
            steps -= 12 * std::log2(jmax(1.f, s.fast(RDEN + o, lv)));
            const int from = (int) s.fast(RSRC + o, lv) - 1;
            if (from >= 0 && from != o && depth < 3) steps += tuning(from, depth + 1, lv, whole);
        }
        return steps + s.fast(FINE + o, lv) * .01f;
    }
    void renderNextBlock(AudioBuffer<float>& out, int start, int num) override {
        if (!isVoiceActive()) return;
        const double sr = getSampleRate(); const bool show = s.newest == this; // only one note feeds the displays
        const auto put = [](std::atomic<float>& a, float x) { a.store(x, std::memory_order_relaxed); };
        auto mv = [&](int i) { return s.fast(i, last); };
        auto hz = [](float x) { return 440.f * std::pow(2.f, (x - 69) / 12.f); };
        for (int n = 0; n < num; ) {
            const int chunk = jmin(16, num - n);
            amp.setParameters({ mv(ENV), mv(ENV+1), mv(ENV+2), mv(ENV+3), mv(CRV), mv(CRV+1), mv(CRV+2) });
            mod.setParameters({ mv(ENV+4), mv(ENV+5), mv(ENV+6), mv(ENV+7), mv(CRV+3), mv(CRV+4), mv(CRV+5) });
            float m[8] {};
            for (int k = 0; k < 4; ++k) last[4 + k] = mv(MACRO + k);
            last[8] = envVal; last[9] = vel; last[10] = (note - 60) / 48.f; last[11] = rnd;
            if (show || s.isUsed(13)) { e3.setParameters({ mv(E3), mv(E3+1), mv(E3+2), mv(E3+3), mv(CRV+6), mv(CRV+7), mv(CRV+8) }); for (int k = 0; k < chunk; ++k) last[12] = e3.getNextSample(); }
            if (show || s.isUsed(14)) { e4.setParameters({ mv(E3+4), mv(E3+5), mv(E3+6), mv(E3+7), mv(CRV+9), mv(CRV+10), mv(CRV+11) }); for (int k = 0; k < chunk; ++k) last[13] = e4.getNextSample(); }
            if (show) for (int k = 4; k < 14; ++k) put(s.visSrc[k], last[k]); // LFOs report below
            uint32 keyedLfos = 0; const float gl = mv(GLIDE);
            cur += (note - cur) * (gl < .001f ? 1.f : 1 - std::exp(-chunk / float(sr * gl * .3)));
            for (int i = 0; i < LFOS; ++i) {
                const int b = lfoP(i), at = lfoSource(i) - 1, mode = (int) mv(modeP(i)), div = (int) mv(syncP(i)); if (div == KEYED) { keyedLfos |= 1u << i; continue; }
                const float move = float(s.rateHz(div, mv(b+2)) * chunk / sr);
                if (show || s.isUsed(at + 1)) {
                    const int sh = (int) mv(b);
                    if (sh > 5) chaos[i].follow(sh, i);
                    const float val = sh > 5 ? chaos[i].value() : sh == 4 ? held[i] : sh == 5 ? s.curve[i][jlimit(0, 255, int(lfoPh[i] * 256))].load(std::memory_order_relaxed) : shape(sh, lfoPh[i]);
                    last[at] = val * mv(b+3);
                    m[(int) mv(b+1)] += last[at];
                    if (sh > 5 && ! (mode == 1 && lfoPh[i] > .999f)) chaos[i].advance(move);
                    if (show) { put(s.visLfo[i], val); put(s.visSrc[at], last[at]); }
                }
                lfoPh[i] += move;
                if (mode == 1) lfoPh[i] = jmin(lfoPh[i], .9999f);
                if (show) put(s.visPh[i], lfoPh[i]);
                if (lfoPh[i] >= 1) { lfoPh[i] -= std::floor(lfoPh[i]); held[i] = (i < 4 ? rng : more).nextFloat() * 2 - 1; }
            }
            lane.from = lane.legacy = 0; const auto keyed = [&](int p) { return lane.from != 0 && s.movedBy(p, lane.from); };
            if (keyedLfos != 0) {
                for (int c = 0; c < chunk; ++c) { std::copy(last, last + SRCS, lane.at[c]); std::fill(lane.old[c], lane.old[c] + 8, 0.f); } std::copy(last, last + SRCS, lane.calm);
                for (int i = 0; i < LFOS; ++i) if ((keyedLfos >> i) & 1) {
                    const int b = lfoP(i), at = lfoSource(i) - 1, mode = (int) mv(modeP(i)), sh = (int) mv(b), target = (int) mv(b + 1); last[at] = lane.calm[at] = 0;
                    if (show) { put(s.visPh[i], -1.f); put(s.visLfo[i], 0.f); put(s.visSrc[at], 0.f); } if (! s.isUsed(at + 1)) { for (int c = 0; c < chunk; ++c) lane.at[c][at] = 0; continue; }
                    const bool bent = keyed(KTR + i) || keyed(KTN + i), swell = keyed(b + 3); const float note_ = cur + bend + lean, amount = mv(b + 3);
                    const auto rate = [&](const float* lv) { return jmin(.45f, float(hz(note_ + s.fast(KTR + i, lv) + s.fast(KTN + i, lv) * .01f) / sr)); }; float inc = rate(lane.calm); if (sh > 5) chaos[i].follow(sh, i); float& p = lfoPh[i]; if (p < 0) p = 0;
                    for (int c = 0; c < chunk; ++c) {
                        if (bent) inc = rate(lane.at[c]); const float y = keyedWave(sh, i, p, mode == 1 && p > .999f ? 0.f : inc) * (swell ? s.fast(b + 3, lane.at[c]) : amount); lane.at[c][at] = y; if (target > 0) lane.old[c][target] += y;
                        if (sh > 5 && ! (mode == 1 && p > .999f)) chaos[i].advance(inc);
                        p += inc; if (mode == 1) p = jmin(p, .9999f); else if (p >= 1) { p -= 1; held[i] = (i < 4 ? rng : more).nextFloat() * 2 - 1; }
                    }
                    last[at] = lane.at[0][at]; lane.from |= 1u << (at + 1); if (target > 0) lane.legacy |= 1u << target;
                }
                for (int k = 0; k < 4; ++k) if (keyed(MACRO + k)) { for (int c = 0; c < chunk; ++c) lane.at[c][4 + k] = s.fast(MACRO + k, lane.at[c]); lane.calm[4 + k] = s.fast(MACRO + k, lane.calm); lane.from |= 1u << (5 + k); }
            }
            const float* still = lane.from != 0 ? lane.calm : last; const auto cv = [&](int i) { return s.fast(i, still); }; // settings without the fast movement, which is added sample by sample
            const float pitch = cur + bend + m[4] * 2; lean = m[4] * 2;
            for (int o = 0; o < 4; ++o) {
                const int b = oscBase(o); auto& q = os[o]; const int kind = o == 3 ? 1 : (int) s.now[TYPE + o], count = (int) mv(b+5), type = kind == 1 ? 0 : (int) mv(b+1);
                q.t = &s.table(o, (int) mv(b));
                q.pos = jlimit(0.f, 1.f, cv(b+2) + (o < 2 ? m[1+o] : 0.f)); const float amt = jlimit(0.f, 1.f, cv(b+3) + (o < 2 ? m[5+o] : 0.f));
                if (show && kind != 1) { put(s.visPos[o], q.pos); put(s.visWarp[o], amt); }
                const float share = count > 1 ? 1 / std::sqrt((float) count) : 1.f; q.lvl = cv(b+7); if (count > 1) q.lvl /= std::sqrt((float) count);
                const float base = pitch + tuning(o, 0, still), det = count > 1 && kind != 3 ? mv(b+6) : 0.f;
                auto& rd = ride[o]; rd.phase = s.loose(PHS + o, still); rd.pos = rd.amt = rd.lvl = rd.pitch = rd.phs = false;
                if (lane.from != 0) {
                    const auto old = [&](int k) { return ((lane.legacy >> k) & 1) != 0; }; const bool tuned = keyed(b + 4) || keyed(FINE + o);
                    if (o < 2 ? old(1 + o) || keyed(b + 2) : keyed(b + 2)) { rd.pos = true; for (int c = 0; c < chunk; ++c) rd.p[c] = jlimit(0.f, 1.f, s.fast(b + 2, lane.at[c]) + (o < 2 ? m[1 + o] + lane.old[c][1 + o] : 0.f)); }
                    if (o < 2 ? old(5 + o) || keyed(b + 3) : keyed(b + 3)) { rd.amt = true; for (int c = 0; c < chunk; ++c) rd.a[c] = jlimit(0.f, 1.f, s.fast(b + 3, lane.at[c]) + (o < 2 ? m[5 + o] + lane.old[c][5 + o] : 0.f)); }
                    if (keyed(b + 7)) { rd.lvl = true; for (int c = 0; c < chunk; ++c) { rd.l[c] = s.fast(b + 7, lane.at[c]) * share; q.lvl = jmax(q.lvl, rd.l[c]); } }
                    if (keyed(PHS + o)) { rd.phs = true; for (int c = 0; c < chunk; ++c) rd.h[c] = s.loose(PHS + o, lane.at[c]); }
                    if (tuned || old(4)) { rd.pitch = true; const float rest = tuned ? tuning(o, 0, still, false) : 0.f; for (int c = 0; c < chunk; ++c) rd.r[c] = std::exp2(((tuned ? tuning(o, 0, lane.at[c], false) - rest : 0.f) + lane.old[c][4] * 2) / 12); for (int c = 0; c < chunk; ++c) if (rd.r[c] > rd.top) { rd.top = rd.r[c] * 1.02f; q.base = 1.0e9f; } } // the highest pitch it reaches picks the smoothest copy of the table
                }
                // pitches only need working out again when one of these moves
                if (base != q.base || det != q.det || count != q.count || kind != q.kind || type != q.type || ((type == 2 || type == 8 || type == 11) && amt != q.amt)) {
                    q.mip = Table::level(hz(base + .5f) * rd.top * (type == 2 || type == 8 || type == 11 ? 1 + amt * 7 : 1.f), sr);
                    for (int u = 0; u < count; ++u) {
                        const float spread = count > 1 ? 2.f * u / (count - 1) - 1 : 0;
                        q.inc[u] = float(hz(base + spread * det * .5f) / sr); if (kind < 2) q.inc[u] -= std::floor(q.inc[u]);
                        q.l[u] = std::sqrt(.5f * (1 - spread * .8f)); q.r[u] = std::sqrt(.5f * (1 + spread * .8f));
                    }
                    q.base = base; q.det = det; q.count = count; q.kind = kind; q.type = type;
                }
                q.amt = amt;
            }
            // an oscillator at zero level is only worked out when another one uses it for FM or ring modulation
            bool cross = false, needed[4] {}; for (int o = 0; o < 3; ++o) if (os[o].kind == 0) { const int from = listens(o, os[o].type); if (from >= 0) cross = needed[from] = true; }
            for (int o = 0; o < 4; ++o) if (os[o].kind == 1 && (os[o].lvl > 1.0e-5f || sm[o].lvl > 1.0e-5f || needed[o] || (o < 2 && show))) {
                auto& q = os[o]; const bool was = q.sampled; q.sampled = s.clipSpec[o] != nullptr && (int) s.now[oscBase(o)] == 25; if (q.sampled && ! was) cloud[o].restart();
                if (q.sampled) engine.feed(cloud[o], o, q.count, q.inc, q.l, q.r, q.pos, q.amt, mv, sr, chunk, show); else engine.update(spc[o], o, q.mip, q.pos, q.amt, mv, sr, show, float(q.inc[0] * sr)); q.t = nullptr; }
            // gain moved by an envelope, velocity, key or random belongs to each note
            const bool ownGain = s.noteGain(); const float gainT = ownGain ? cv(GAIN) : 1.f; if (snap) gainS = gainT;
            bool live[4], stereo = false;
            for (int o = 0; o < 4; ++o) {
                auto& q = os[o]; auto& m2 = sm[o]; const int sig = q.type + q.count * 64 + q.kind * 4096 + (q.kind == 1 && q.sampled ? 1 << 20 : 0);
                if (q.kind == 1) q.t = nullptr;
                if (snap) { m2.lvl = q.lvl; m2.pos = q.pos; m2.amt = q.amt; m2.phs = ride[o].phase; }
                else if (m2.table != q.t || m2.sig != sig) for (int ch = 0; ch < 2; ++ch) m2.off[ch] = 1000; // work out the offset on the next sample
                m2.table = q.t; m2.sig = sig;
                live[o] = needed[o] || q.lvl >= 1.0e-5f || m2.lvl >= 1.0e-5f; stereo = stereo || (live[o] && q.count > 1);
                if (! live[o]) { m2.out[0] = m2.out[1] = m2.off[0] = m2.off[1] = 0; m2.pos = q.pos; m2.amt = q.amt; }
            }
            if (stereo && twin) { for (auto& x : multi) x.copyLeft(); twin = false; }
            const int types[3] = { (int) mv(FTYPE), (int) mv(F2TYPE), (int) mv(F3TYPE) }, o1 = (int) mv(F1OUT), o2 = (int) mv(F2OUT), dest[6] = { (int) mv(RA), (int) mv(RB), (int) mv(RC), (int) mv(RD), (int) mv(RSUB), (int) mv(RSMP) };
            int routes = 0; for (int x : { o1, o2, dest[4], dest[5] }) routes = int((uint32) routes * 7u + (uint32) x);
            if (! snap && routes != routeSig) jump = true;
            if (snap) for (int k = 0; k < 3; ++k) { typeNow[k] = types[k]; open[k] = 1; }
            for (int o = 0; o < 4; ++o) { if (snap) { sendTo[o] = dest[o]; moved[o] = 1; } else if (dest[o] != sendTo[o]) { sentTo[o] = sendTo[o]; sendTo[o] = dest[o]; moved[o] = 0; } }
            routeSig = routes;
            const float vol = jlimit(0.f, 2.f, 1 + m[7]), subT = cv(SUB), noiseT = cv(NOISE), sampT = mv(SLVL);
            if (snap) { volS = vol; subS = subT; noiseS = noiseT; sampS = sampT; snap = false; }

            float bus[4][2][16] {};
            const auto play = [&](int o, int from, int to) {
                auto& q = os[o]; auto& m2 = sm[o]; const auto& rd = ride[o]; float* L = bus[dest[o]][0]; float* R = bus[dest[o]][1];
                for (int i = from; i < to; ++i) {
                    m2.lvl += glideK * (q.lvl - m2.lvl); m2.pos += glideK * (q.pos - m2.pos); m2.amt += glideK * (q.amt - m2.amt); m2.phs += glideK * (rd.phase - m2.phs);
                    if (lane.from != 0) { if (rd.lvl) m2.lvl = rd.l[i]; if (rd.pos) m2.pos = rd.p[i]; if (rd.amt) m2.amt = rd.a[i]; if (rd.phs) m2.phs = rd.h[i]; }
                    const float bendBy = rd.pitch ? rd.r[i] : 1.f, turn = m2.phs; const bool turned = std::abs(turn) > 1.0e-6f;
                    const float lvl = m2.lvl, amt = m2.amt; float sum[2] {};
                    if (q.kind == 0) {
                        const Table& t = *q.t; const float fp = m2.pos * (t.frames - 1); const int f = jlimit(0, jmax(0, t.frames - 2), (int) fp); const float mix = fp - f;
                        const float* A = t.at(f, q.mip); const float* B = t.at(jmin(f + 1, t.frames - 1), q.mip); const float ot = other[jmax(0, listens(o, q.type))]; float first = 0;
                        const auto read = [&](float wp) { const float x = wp * Table::N; const int k = jlimit(0, Table::N - 1, (int) x); const float fr = x - k, a = A[k] + fr * (A[k + 1] - A[k]), b = B[k] + fr * (B[k + 1] - B[k]); return a + mix * (b - a); };
                        const auto wrapped = [&](float wp) { return read(fractional(wp)); };
                        for (int u = 0; u < q.count; ++u) {
                            float p = ph[o][u]; ph[o][u] = p + q.inc[u] * bendBy; if (ph[o][u] >= 1) ph[o][u] = fractional(ph[o][u]); if (turned) { p = fractional(p + turn); if (p >= 1) p = 0; } float wp = p;
                            if (q.type > 0) {
                                wp = warp(q.type, amt, wp);
                                if (q.type == 6 || q.type == 16) wp = fractional(wp + amt * ot * .5f);
                                else if (q.type == 13) wp = fractional(wp + amt * .28f * read(wp));
                                else if (q.type == 17) wp = fractional(wp + amt * .06f * (rng.nextFloat() * 2 - 1));
                            }
                            float y = read(wp); if (q.type > 10) y = bendLevel(q.type, amt, p, wp, y, wrapped); if (u == 0) first = y;
                            if (q.type == 7 || q.type == 19) y *= 1 - amt + amt * ot;
                            else if (q.type == 18) y *= 1 - amt * .5f + amt * .5f * ot;
                            y *= lvl; sum[0] += y * q.l[u]; sum[1] += y * q.r[u];
                        }
                        other[o] = first;
                    }
                    else if (q.kind == 1 && q.sampled) { float l, r; cloud[o].take(l, r); other[o] = l; sum[0] = l * lvl; sum[1] = r * lvl; }
                    else if (q.kind == 1) {
                        const float blend = jmin(1.f, spc[o].age / 512.f); if (spc[o].age < 1 << 20) ++spc[o].age;
                        for (int u = 0; u < q.count; ++u) {
                            float at = ph[o][u]; if (turned) { at = fractional(at + turn); if (at >= 1) at = 0; } const float y = spc[o].get(at, blend); if (u == 0) other[o] = y;
                            sum[0] += y * lvl * q.l[u]; sum[1] += y * lvl * q.r[u]; ph[o][u] += q.inc[u] * bendBy; if (ph[o][u] >= 1) ph[o][u] = fractional(ph[o][u]);
                        }
                    }
                    else if (s.clip[o] != nullptr) for (int u = 0; u < q.count; ++u) {
                        const double step = q.inc[u] * bendBy * s.clipSr[o] / s.clipRoot[o];
                        const float y = (q.kind == 2 ? playClip(o, u, q.pos, q.amt, step) : grain(o, u, q.pos, q.amt, mv(oscBase(o) + 6), step, sr)) * lvl;
                        sum[0] += y * q.l[u]; sum[1] += y * q.r[u]; if (u == 0) other[o] = y;
                    }
                    for (int ch = 0; ch < 2; ++ch) { if (m2.off[ch] > 999) m2.off[ch] = m2.out[ch] - sum[ch]; m2.out[ch] = sum[ch] + m2.off[ch]; m2.off[ch] *= .994f; }
                    if (moved[o] < 1) { moved[o] = jmin(1.f, moved[o] + .005f); const float w = moved[o], was = 1 - w; bus[sentTo[o]][0][i] += m2.out[0] * was; bus[sentTo[o]][1][i] += m2.out[1] * was; L[i] += m2.out[0] * w; R[i] += m2.out[1] * w; }
                    else { L[i] += m2.out[0]; R[i] += m2.out[1]; }
                }
            };
            if (cross) { for (int i = 0; i < chunk; ++i) for (int o = 0; o < 4; ++o) if (live[o]) play(o, i, i + 1); }
            else for (int o = 0; o < 4; ++o) if (live[o]) play(o, 0, chunk);

            const bool keySub = keyed(SUB), keyNoise = keyed(NOISE), keyPitch = ((lane.legacy >> 4) & 1) != 0;
            if (subT + noiseT + subS + noiseS > 1.0e-6f || keySub || keyNoise) {
                if (pitch != pitchNow) { subInc = float(hz(pitch - 12) / sr); pitchNow = pitch; }
                for (int i = 0; i < chunk; ++i) {
                    subS += glideK * (subT - subS); noiseS += glideK * (noiseT - noiseS); if (keySub) subS = s.fast(SUB, lane.at[i]); if (keyNoise) noiseS = s.fast(NOISE, lane.at[i]);
                    const float c = shape(0, subPh) * subS * .7f + (rng.nextFloat() * 2 - 1) * noiseS * .4f;
                    subPh += keyPitch ? subInc * std::exp2(lane.old[i][4] / 6) : subInc; subPh -= std::floor(subPh); bus[dest[4]][0][i] += c; bus[dest[4]][1][i] += c;
                }
            }
            if (s.sample != nullptr && sampT + sampS > 1.0e-5f) {
                const int len = s.sample->getNumSamples(); const double step = std::pow(2.0, (pitch - 60 + mv(SSEMI)) / 12.0) * s.sampleSr / sr;
                for (int i = 0; i < chunk; ++i) {
                    sampS += glideK * (sampT - sampS);
                    const float x = read(*s.sample, smp) * sampS * (float) jlimit(0.0, 1.0, jmin(smp / 100, (len - smp) / 100));
                    bus[dest[5]][0][i] += x; bus[dest[5]][1][i] += x; smp = std::fmod(smp + step, (double) len);
                }
            }
            float envM[16], envA[16]; for (int i = 0; i < chunk; ++i) { envM[i] = mod.getNextSample(); envA[i] = amp.getNextSample(); }
            envVal = envM[chunk - 1];
            if (show) { put(s.visEnv[0], envA[0]); put(s.visEnv[1], envM[0]); put(s.visEnv[2], last[12]); put(s.visEnv[3], last[13]); }

            // filters feed forward, 1 then 2 then 3; one with nothing going in goes to sleep once its tail has gone
            for (int k = 0; k < 3; ++k) {
                float* L = bus[k][0]; float* R = bus[k][1]; float in = 0; for (int i = 0; i < chunk; ++i) in = jmax(in, std::abs(L[i]), std::abs(R[i]));
                const bool awake = in > 0 || silent[k] < 9000; if (! awake && ! show) continue;
                const int cutP = k == 0 ? CUT : k == 1 ? F2CUT : F3CUT, resP = k == 0 ? RES : k == 1 ? F2RES : F3RES; const float base = cv(cutP), res = cv(resP); const bool keyOld = k == 0 && ((lane.legacy >> 3) & 1) != 0, keyCut = keyed(cutP) || keyOld, keyRes = keyed(resP);
                const float oct = (cur + bend - 60) / 12 * mv(FKEY + k) + vel * mv(FVEL + k) * 4 + envM[0] * mv(k == 0 ? (int) FENV : FE2 + k - 1) * 6 + (k == 0 ? m[3] * 4 : 0.f);
                const float cut = jlimit(20.f, float(sr * .45), oct == 0 ? base : base * std::pow(2.f, oct));
                if (show) { put(s.visCut[k], cut); put(s.visRes[k], res); }
                if (! awake) { typeNow[k] = types[k]; open[k] = 1; continue; }
                if (typeNow[k] != types[k] && open[k] <= 0) { typeNow[k] = types[k]; multi[k].reset(); }
                multi[k].set(typeNow[k], cut, res, sr, s.solved[k]);
                const float fd = k == 0 ? mv(FDRIVE) : 0.f;
                if (fd > 0) for (int i = 0; i < chunk; ++i) { L[i] = std::tanh(L[i] * (1 + fd * 8)); R[i] = std::tanh(R[i] * (1 + fd * 8)); }
                if (keyCut || keyRes) { // the filter is retuned for every sample, or every fourth for the types with many parts
                    const int type = typeNow[k], hop = type == 13 ? 8 : type == 12 || type == 26 ? 4 : 1; const float rest = std::exp2(oct);
                    for (int i = 0; i < chunk; i += hop) {
                        const int some = jmin(hop, chunk - i); const float c = (keyCut ? s.fast(cutP, lane.at[i]) : base) * rest * (keyOld ? std::exp2(lane.old[i][3] * 4) : 1.f);
                        multi[k].set(type, jlimit(20.f, float(sr * .45), c), keyRes ? s.fast(resP, lane.at[i]) : res, sr, s.solved[k]); multi[k].run(0, L + i, some); if (twin) std::copy(L + i, L + i + some, R + i); else multi[k].run(1, R + i, some); multi[k].advance(some);
                    }
                } else {
                multi[k].run(0, L, chunk); if (twin) std::copy(L, L + chunk, R); else multi[k].run(1, R, chunk);
                multi[k].advance(chunk); }
                if (typeNow[k] != types[k] || open[k] < 1) { const float step = typeNow[k] != types[k] ? -.008f : .008f; for (int i = 0; i < chunk; ++i) { open[k] = jlimit(0.f, 1.f, open[k] + step); const float a = open[k] * open[k] * (3 - 2 * open[k]); L[i] *= a; R[i] *= a; } }
                float peak = in; for (int i = 0; i < chunk; ++i) peak = jmax(peak, std::abs(L[i]), std::abs(R[i]));
                silent[k] = peak < 1.0e-7f ? silent[k] + chunk : 0;
                const int to = k == 0 ? (o1 == 0 ? 3 : o1) : k == 1 ? (o2 == 0 ? 3 : 2) : 3;
                for (int i = 0; i < chunk; ++i) { bus[to][0][i] += L[i]; bus[to][1][i] += R[i]; }
            }
            float* outs[2] = { out.getWritePointer(0, start + n), out.getWritePointer(1, start + n) };
            if (lane.from != 0) dcOn = true; const float dcK = float(50 / sr); // movement in step with the note can push the wave off centre, so it is pulled back
            const bool keyGain = ownGain && keyed(GAIN), keyVol = ((lane.legacy >> 7) & 1) != 0;
            for (int i = 0; i < chunk; ++i) {
                volS += glideK * (vol - volS);
                gainS += glideK * (gainT - gainS); if (keyGain) gainS = s.fast(GAIN, lane.at[i]); if (keyVol) volS = jlimit(0.f, 2.f, 1 + m[7] + lane.old[i][7]);
                const float g = envA[i] * vel * volS * gainS * .35f;
                for (int ch = 0; ch < 2; ++ch) {
                    float b = bus[3][ch][i]; if (dcOn) { b *= volS * gainS; dcS[ch] += dcK * (b - dcS[ch]); b -= dcS[ch]; } const float y = dcOn ? b * envA[i] * vel * .35f : b * g;
                    if (jump) bridge[ch] = lastOut[ch] - y;
                    lastOut[ch] = y + bridge[ch]; bridge[ch] *= .994f;
                    outs[ch][i] += lastOut[ch];
                }
                jump = false;
            }
            n += chunk;
            if (! amp.isActive() && std::abs(bridge[0]) + std::abs(bridge[1]) < 1.0e-4f) { lastOut[0] = lastOut[1] = 0; clearCurrentNote(); break; }
        }
    }
};

static String hostName(int i) { // what the effect calls its controls in your music software's automation lists
    const auto& d = defs()[(size_t) i]; if (! FXONLY) return d.id; if (! Shared::usable(i)) return "(unused) " + d.id;
    for (int l = 0; l < LFOS; ++l) for (int k : { lfoP(l), lfoP(l) + 2, lfoP(l) + 3, syncP(l) }) if (k == i) return "LFO " + String(l + 1) + " " + d.name;
    if (i == WET) return "Mix"; if (i == SON) return "Stereo"; if (i == SAMT) return "Stereo Width"; if (i == GAIN) return "Gain"; if (i >= MACRO && i < MACRO + 4) return "Macro " + String(i - MACRO + 1);
    static const std::pair<const char*, std::vector<int>> groups[] = { { "Distortion", { DTYPE, DRIVE, XBITS, XDOWN, XTONE, XMIX } }, { "Colour", { HKEY, HSCALE, HTUNE, HFROM, HRING, HTILT, HMIX } }, { "Chorus", { CTYPE, CRATE, CDEPTH, CFB, CWID, CHORUS } }, { "Flanger", { FLTYPE, FRATE, FDEPTH, FMAN, FFB, FLANGE } }, { "Phaser", { PTYPE, PRATE, PDEPTH, PFREQ, PFB, PHASER } },
        { "Delay", { DMODE, DSYNC, DTIME, DFB, DDAMP, DLO, DHI, DMIX } }, { "Reverb", { VTYPE, VSIZE, VDAMP, VLO, VHI, VWIDTH, VERB } }, { "Compressor", { KTYPE, COMP, CRATIO, CATK, CREL, KMIX } }, { "EQ", { EQLO, EQMID, EQMF, EQHI, SWIDTH } } };
    for (auto& g : groups) for (int k : g.second) if (k == i) return String(g.first) + " " + (d.choices.isEmpty() ? d.name : i == HSCALE ? String("Scale") : i == HKEY ? String("Key") : i == DSYNC ? String("Sync") : String("Type"));
    return d.name;
}
static AudioProcessorValueTreeState::ParameterLayout layout() {
    AudioProcessorValueTreeState::ParameterLayout l; int at = 0;
    for (auto& d : defs()) {
        ParameterID id { d.id, 1 }; const String name = hostName(at); const bool shown = Shared::usable(at); ++at;
        if (!d.choices.isEmpty()) l.add(std::make_unique<AudioParameterChoice>(id, name, d.choices, (int) d.def, AudioParameterChoiceAttributes().withAutomatable(shown)));
        else {
            NormalisableRange<float> range(d.lo, d.hi, d.whole ? 1.f : 0.f);
            if (d.mid > 0) range.setSkewForCentre(d.mid);
            const bool whole = d.whole;
            l.add(std::make_unique<AudioParameterFloat>(id, name, range, d.def,
                AudioParameterFloatAttributes().withAutomatable(shown).withValueFromStringFunction([](const String& t) { return t.getFloatValue() * (t.trim().endsWithIgnoreCase("k") ? 1000.f : 1.f); }).withStringFromValueFunction([whole](float x, int) { return std::abs(x) >= 9999.5f ? String(x / 1000, 1) + "k" : String(x, whole || std::abs(x) >= 100 ? 0 : std::abs(x) >= 10 ? 1 : 2); })));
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

// poly with a voice limit, or one voice that plays the most recent held key
struct PolySynth : Synthesiser {
    Shared& s; Array<int> stack; int mode = 0;
    // a phrase starts with the first key and lasts until every key is up; anything shared by all notes follows it
    SortedSet<int> down; float phraseVel = 0; int phraseNote = 60;
    void press(int note, float vel) { if (down.isEmpty()) { ++s.noteStamp; phraseVel = vel; phraseNote = note; } down.add(note); }
    PolySynth(Shared& sh) : s(sh) {}
    Voice* first() const { return static_cast<Voice*>(voices.getFirst()); }
    void update() { const int now = (int) s.gv(POLY); if (now != mode) { mode = now; stack.clear(); down.clear(); Synthesiser::allNotesOff(0, true); } }
    void noteOn(int ch, int note, float vel) override {
        press(note, vel);
        if (mode == 0) { Synthesiser::noteOn(ch, note, vel); return; }
        const ScopedLock sl(lock); const bool wasHeld = ! stack.isEmpty(); stack.removeAllInstancesOf(note); stack.add(note);
        if (mode == 2 && wasHeld && first()->isVoiceActive()) first()->slideTo(note);
        else startVoice(first(), sounds.getFirst().get(), ch, note, vel);
    }
    void noteOff(int ch, int note, float vel, bool tail) override {
        down.removeValue(note);
        if (mode == 0) { Synthesiser::noteOff(ch, note, vel, tail); return; }
        const ScopedLock sl(lock); const bool top = stack.getLast() == note; stack.removeAllInstancesOf(note);
        if (stack.isEmpty()) first()->stopNote(vel, tail); else if (top) first()->slideTo(stack.getLast());
    }
    void allNotesOff(int ch, bool tail) override { stack.clear(); down.clear(); Synthesiser::allNotesOff(ch, tail); }
    SynthesiserVoice* findFreeVoice(SynthesiserSound*, int, int, bool) const override {
        const int limit = jlimit(1, voices.size(), roundToInt(s.gv(VOICES))); SynthesiserVoice* oldest = nullptr;
        for (int i = 0; i < limit; ++i) {
            auto* v = voices[i]; if (! v->isVoiceActive()) return v;
            const auto better = [&](SynthesiserVoice* x) { return oldest == nullptr || (x->isPlayingButReleased() != oldest->isPlayingButReleased() ? x->isPlayingButReleased() : x->wasStartedBefore(*oldest)); };
            if (better(v)) oldest = v;
        }
        return oldest;
    }
};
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

struct SafetyLimiter { // turns the level down just before a peak arrives, so the wave keeps its shape
    static constexpr int N = 96; float buf[2][N] {}, need[N] {}, low[N] {}, hold = 1, sum = N, top = .94f; int w = 0, busy = 0; double sr = 44100;
    void prepare(double r) { sr = r; hold = 1; sum = N; w = 0; for (auto& b : buf) std::fill(b, b + N, 0.f); std::fill(need, need + N, 1.f); std::fill(low, low + N, 1.f); }
    void run(AudioBuffer<float>& b) {
        auto* L = b.getWritePointer(0); auto* R = b.getWritePointer(1); const float back = 1 - std::exp(-1 / float(.12 * sr));
        for (int i = 0; i < b.getNumSamples(); ++i) {
            const float peak = jmax(std::abs(L[i]), std::abs(R[i])); need[w] = peak > top ? top / peak : 1.f;
            if (need[w] < 1) busy = N; else if (busy > 0) --busy;
            float m = 1; if (busy > 0) for (float x : need) m = jmin(m, x);
            hold = jmin(m, hold + (1 - hold) * back); sum += hold - low[w]; low[w] = hold;
            const float x = L[i], y = R[i]; const int out = (w + 1) % N; buf[0][w] = x; buf[1][w] = y; const float g = jmin(1.f, sum / N);
            L[i] = buf[0][out] * g; R[i] = buf[1][out] * g; w = out;
        }
        sum = 0; for (float x : low) sum += x;
    }
};
struct ModDelay { // chorus and flanger voices
    DelayRing line[2]; float ph = 0, back[2] {}, base = 0;
    void prepare(double sr) { for (auto& l : line) l.size(int(sr * .06)); back[0] = back[1] = 0; base = 0; }
    void run(const float* in, float* wet, float sr, float rate, float fb, int taps, float baseMs, float depthMs, float spread, float second) {
        ph += rate / sr; ph -= std::floor(ph); base += .0008f * (baseMs - base); if (base < .01f) base = baseMs;
        const float tau = MathConstants<float>::twoPi;
        for (int c = 0; c < 2; ++c) {
            line[c].push(in[c] + std::tanh(back[c]) * fb); float y = 0;
            for (int t = 0; t < taps; ++t) {
                const float a = ph + t / (float) taps + c * spread, m = std::sin(tau * a) + second * std::sin(tau * a * 9);
                y += line[c].read(jmax(1.f, (base + depthMs * m * .5f + depthMs * .5f) * sr / 1000));
            }
            back[c] = y / (float) taps; wet[c] = y / std::sqrt((float) taps); // the loop always gets back less than it was given
        }
    }
};
// Colour: finds the true pitch of every harmonic, moves it onto the nearest note of a chord or scale, and rebuilds
// the sound from one steady tone per note. Lows under the From point stay as they are.
struct Widener { // turns mono into stereo: a blurred copy is added on the left and taken away on the right, so the two cancel exactly if someone listens in mono
    std::vector<float> d[5]; int at[5] {}; float low[4] {}, amt = 0; int warm = 0; double sr = 44100;
    void prepare(double r) { sr = r; const float ms[5] = { 1.5f, 2.56f, 4.78f, 7.64f, 11.4f }; for (int i = 0; i < 5; ++i) { d[i].assign((size_t) jmax(8, int(ms[i] * r * .001)), 0.f); at[i] = 0; } for (auto& x : low) x = 0; amt = 0; warm = 0; }
    void run(float* L, float* R, int n, float goal) {
        if (goal <= 0 && amt < 1.0e-4f) { if (warm > 0) prepare(sr); return; } const float k = 1 - std::exp(-MathConstants<float>::twoPi * 110 / (float) sr), full = float(.06 * sr), glide = 1 - std::exp(-1 / float(.02 * sr));
        for (int i = 0; i < n; ++i) {
            if (warm < full) ++warm; else amt += (goal - amt) * glide; /* fill up first, then fade in */ float x = (L[i] + R[i]) * .5f; for (auto& z : low) { z += k * (x - z); x -= z; } // bass stays in the middle
            { auto& b = d[0]; auto& p = at[0]; std::swap(x, b[(size_t) p]); if (++p >= (int) b.size()) p = 0; }
            for (int j = 1; j < 5; ++j) { auto& b = d[j]; auto& p = at[j]; const float back = b[(size_t) p], v = x - .6f * back; b[(size_t) p] = v; x = back + .6f * v; if (++p >= (int) b.size()) p = 0; }
            const float even = 1 / std::sqrt(1 + amt * amt); L[i] = (L[i] + x * amt) * even; R[i] = (R[i] - x * amt) * even; // the same loudness, on or off
        }
    }
};
struct HarmonicTuner {
    static constexpr int NOTES = 136; double sr = 44100; int N = 4096, hop = 512, w = 0, count = 0; std::unique_ptr<dsp::FFT> fft; float norm = 1, mix = 0; bool sleeping = true;
    std::vector<float> ring[2], window, buf[2]; std::vector<std::complex<float>> before; std::vector<float> turn; float lo[2][2] {};
    float c[NOTES], sn[NOTES], rc[NOTES], rs[NOTES], amp[2][NOTES] {}, step[2][NOTES] {}, pitch[NOTES] {}; float gc[NOTES], gs[NOTES] {}, gcs[NOTES] {}, gss[NOTES] {}; int active[NOTES], actives = 0; uint32 heldMask = 0; int root = 0;
    std::atomic<float> shown[NOTES] {}; std::atomic<int> mask { 0 };
    void prepare(double rate) {
        sr = rate; const int order = rate > 60000 ? 13 : 12; N = 1 << order; hop = N / 8; fft = std::make_unique<dsp::FFT>(order);
        window.resize((size_t) N); double power = 0; const int rise = N * 3 / 4, fall = N - rise; // leans towards the newest sound, which keeps the delay short
        for (int i = 0; i < N; ++i) { const double x = i < rise ? .5 - .5 * std::cos(MathConstants<double>::pi * i / rise) : .5 + .5 * std::cos(MathConstants<double>::pi * (i - rise + 1) / fall); window[(size_t) i] = (float) x; power += x * x; }
        norm = float(2 / std::sqrt(N * power)); before.assign((size_t) N / 2, {}); turn.resize((size_t) N / 2);
        for (int k = 0; k < N / 2; ++k) turn[(size_t) k] = float(std::fmod(MathConstants<double>::twoPi * k * hop / N, MathConstants<double>::twoPi));
        Random r(5); for (int i = 0; i < NOTES; ++i) { const float a = r.nextFloat() * MathConstants<float>::twoPi; c[i] = std::cos(a); sn[i] = std::sin(a); rc[i] = 1; rs[i] = 0; pitch[i] = (float) i; }
        for (int ch = 0; ch < 2; ++ch) { ring[ch].assign((size_t) N, 0.f); buf[ch].assign((size_t) N * 2, 0.f); } rest();
    }
    void rest() { if (sleeping && mix == 0) return; for (int ch = 0; ch < 2; ++ch) { std::fill(ring[ch].begin(), ring[ch].end(), 0.f); std::fill(amp[ch], amp[ch] + NOTES, 0.f); std::fill(step[ch], step[ch] + NOTES, 0.f); lo[ch][0] = lo[ch][1] = 0; } std::fill(before.begin(), before.end(), std::complex<float>()); for (auto& x : shown) x = 0; actives = 0; sleeping = true; mix = 0; }
    static uint32 scaleMask(int scale) {
        static const int steps[16][8] = { { 0, -1 }, { 0, -1 }, { 0, 7, -1 }, { 0, 4, 7, -1 }, { 0, 3, 7, -1 }, { 0, 5, 7, -1 }, { 0, 4, 7, 11, -1 }, { 0, 3, 7, 10, -1 }, { 0, 2, 3, 7, 10, -1 }, { 0, 2, 4, 5, 7, 9, 11, -1 }, { 0, 2, 3, 5, 7, 8, 10, -1 }, { 0, 2, 3, 5, 7, 8, 11, -1 }, { 0, 2, 3, 5, 7, 9, 10, -1 }, { 0, 1, 3, 5, 7, 8, 10, -1 }, { 0, 2, 4, 7, 9, -1 }, { 0, 3, 5, 7, 10, -1 } };
        uint32 m = 0; for (int x : steps[jlimit(0, 15, scale)]) { if (x < 0) break; m |= 1u << x; } return m;
    }
    void keys(const SortedSet<int>& down) { if (down.isEmpty()) return; uint32 m = 0; for (int x : down) m |= 1u << (x % 12); heldMask = m; root = down.getFirst() % 12; }
    HarmonicTuner() { std::fill(gc, gc + NOTES, 1.f); }
    void analyse(int key, int scale, float tune, float ringTime, float tilt) {
        std::complex<float> lean[NOTES];
        uint32 m = scale == 0 ? heldMask : scaleMask(scale); if (scale > 0) { const int k = key == 0 ? root : key - 1; m = ((m << k) | (m >> (12 - k))) & 4095; } if (m == 0) m = 4095; mask = (int) m;
        int8 near4[NOTES * 4]; for (int i = 0; i < NOTES * 4; ++i) { const float x = i * .25f + .125f; float best = 99; for (int n = jmax(0, (int) x - 7); n < jmin((int) NOTES, (int) x + 9); ++n) if ((m >> (n % 12)) & 1 && std::abs(n - x) < best) { best = std::abs(n - x); near4[i] = (int8) (n - 64); } if (best > 90) near4[i] = 0; }
        for (int ch = 0; ch < 2; ++ch) { for (int i = 0; i < N; ++i) buf[ch][(size_t) i] = ring[ch][(size_t) ((w + i) & (N - 1))] * window[(size_t) i]; std::fill(buf[ch].begin() + N, buf[ch].end(), 0.f); fft->performRealOnlyForwardTransform(buf[ch].data(), true); }
        const auto* l = reinterpret_cast<std::complex<float>*>(buf[0].data()); const auto* r = reinterpret_cast<std::complex<float>*>(buf[1].data());
        float e[2][NOTES] {}, where[NOTES] {}, weight[NOTES] {}, top = 0; for (int k = 2; k < N / 2; ++k) top = jmax(top, std::norm(l[k]) + std::norm(r[k])); const float floor = jmax(1.0e-7f, top * 1.0e-8f); double in = 0, made = 0;
        const float bin = float(sr / N), perTurn = N / (MathConstants<float>::twoPi * hop), tau = MathConstants<float>::twoPi;
        for (int k = 2; k < N / 2; ++k) {
            const float el = std::norm(l[k]), er = std::norm(r[k]); auto now = l[k] + r[k]; if (std::norm(now) < 1.0e-3f * (el + er)) now = l[k]; const auto old = before[(size_t) k]; before[(size_t) k] = now;
            if (el + er < floor) continue; in += el + er;
            float f = (float) k; if (std::norm(old) > floor * .1f) { float d = std::arg(now * std::conj(old)) - turn[(size_t) k]; d -= tau * std::round(d / tau); f += jlimit(-1.5f, 1.5f, d * perTurn); } // how far the phase moved gives the exact pitch
            const float note = 69 + 12 * std::log2(jmax(.5f, f) * bin / 440); if (note < 0 || note >= NOTES - 1) continue;
            const int t = near4[(int) (note * 4)] + 64; e[0][t] += el; e[1][t] += er; lean[t] += l[k] * std::conj(r[k]); where[t] += note * (el + er); weight[t] += el + er;
        }
        const float keep = ringTime < .005f ? 0.f : std::exp(-hop / float(sr * (.015f * std::pow(250.f, ringTime)))); float want[2][NOTES];
        for (int n = 0; n < NOTES; ++n) {
            const float g = jlimit(.03f, 16.f, std::pow(10.f, tilt * 5 * (n - 60) / 240)); const float hz = 440 * std::pow(2.f, (n - 69) / 12.f);
            for (int ch = 0; ch < 2; ++ch) { want[ch][n] = hz < sr * .45 ? std::sqrt(e[ch][n]) * norm * g : 0.f; made += e[ch][n] * g * g; }
        }
        const float level = made > 0 ? (float) jlimit(.1, 4.0, std::sqrt(in / made)) : 1.f; actives = 0; // Bright changes the balance, not the loudness
        for (int n = 0; n < NOTES; ++n) {
            if (weight[n] > 0) { const float heard = where[n] / weight[n], goal = heard + (n - heard) * tune; pitch[n] = amp[0][n] + amp[1][n] < 1.0e-5f ? goal : pitch[n] + (goal - pitch[n]) * .5f; const float a = tau * 440 * std::pow(2.f, (pitch[n] - 69) / 12) / (float) sr; rc[n] = std::cos(a); rs[n] = std::sin(a); }
            { const float size = std::abs(lean[n]); float x = gc[n], y = gs[n]; if (size > 1.0e-12f) { x += .4f * (lean[n].real() / size - x); y += .4f * (lean[n].imag() / size - y); const float len = std::sqrt(x * x + y * y); if (len > .05f) { x /= len; y /= len; } else { x = gc[n]; y = gs[n]; } } gcs[n] = (x - gc[n]) / hop; gss[n] = (y - gs[n]) / hop; }
            const float fix = 1.5f - .5f * (c[n] * c[n] + sn[n] * sn[n]); c[n] *= fix; sn[n] *= fix; bool on = false;
            for (int ch = 0; ch < 2; ++ch) { const float goal = jmax(want[ch][n] * level, amp[ch][n] * keep); step[ch][n] = (goal - amp[ch][n]) / hop; on = on || goal > 1.5e-5f || amp[ch][n] > 1.5e-5f; if (! on) amp[ch][n] = step[ch][n] = 0; }
            if (on) active[actives++] = n; shown[n].store(want[0][n] * level, std::memory_order_relaxed);
        }
    }
    void run(float* L, float* R, int num, float wanted, float tune, float from, float ringTime, float tilt, int key, int scale) {
        sleeping = false; const float lc = 1 - std::exp(-MathConstants<float>::twoPi * from / (float) sr);
        for (int i = 0; i < num; ++i) {
            mix += .002f * (wanted - mix); float* x[2] = { L + i, R + i }; float high[2], low[2];
            for (int ch = 0; ch < 2; ++ch) { lo[ch][0] += lc * (*x[ch] - lo[ch][0]); lo[ch][1] += lc * (lo[ch][0] - lo[ch][1]); low[ch] = lo[ch][1]; high[ch] = *x[ch] - low[ch]; ring[ch][(size_t) w] = high[ch]; }
            w = (w + 1) & (N - 1); if (++count >= hop) { count = 0; analyse(key, scale, tune, ringTime, tilt); }
            float a = 0, b = 0;
            for (int k = 0; k < actives; ++k) { const int n = active[k]; const float nc = c[n] * rc[n] - sn[n] * rs[n]; sn[n] = sn[n] * rc[n] + c[n] * rs[n]; c[n] = nc; amp[0][n] += step[0][n]; amp[1][n] += step[1][n]; a += sn[n] * amp[0][n]; gc[n] += gcs[n]; gs[n] += gss[n]; b += (sn[n] * gc[n] - c[n] * gs[n]) * amp[1][n]; }
            *x[0] = low[0] + high[0] * (1 - mix) + a * mix; *x[1] = low[1] + high[1] * (1 - mix) + b * mix;
        }
    }
};

// ================= turning audio into a wavetable =================
// What a wavetable needs: single cycles of one note, all the same length, that join up with themselves and line up with their neighbours.
// Real audio has silence, drifting pitch, noise, stereo and shifting phases, so each of those is measured and dealt with here.
struct WaveSource { // the recording, mixed down to one channel
    std::vector<float> x; double sr = 44100; String name; bool own = false, bends = false, clipped = false, cancels = false; float knownHz = 0, width = 0, peak = 0; // own: played by Crimson itself, knownHz: the note it played, bends: something moved its pitch
    double seconds() const { return x.size() / sr; }
    static std::shared_ptr<WaveSource> from(const AudioBuffer<float>& b, int len, double sr, const String& name) {
        auto s = std::make_shared<WaveSource>(); s->sr = sr; s->name = name; len = jmin(len, b.getNumSamples()); if (len < 32 || b.getNumChannels() < 1) return nullptr;
        const float* l = b.getReadPointer(0); const float* r = b.getReadPointer(b.getNumChannels() > 1 ? 1 : 0); double el = 0, er = 0, em = 0, es = 0, dc = 0; s->x.resize((size_t) len);
        for (int i = 0; i < len; ++i) { const float a = std::isfinite(l[i]) ? l[i] : 0.f, c = std::isfinite(r[i]) ? r[i] : 0.f; el += a * a; er += c * c; em += (a + c) * (a + c) * .25; es += (a - c) * (a - c) * .25; s->x[(size_t) i] = (a + c) * .5f; s->peak = jmax(s->peak, std::abs(a), std::abs(c)); }
        s->width = float(es / (em + es + 1e-12)); if (em < .2 * jmax(el, er)) { s->cancels = true; const float* louder = el >= er ? l : r; for (int i = 0; i < len; ++i) s->x[(size_t) i] = std::isfinite(louder[i]) ? louder[i] : 0.f; } // the two sides cancel when mixed, so keep the louder one
        if (s->peak > .3f) for (auto* c : { l, r }) { int flat = 0, hits = 0; for (int i = 1; i < len; ++i) { flat = std::abs(c[i]) > s->peak * .9995f && std::abs(c[i] - c[i - 1]) < 1.0e-4f ? flat + 1 : 0; if (flat == 3) ++hits; } if (hits > 4 && s->peak > .97f) s->clipped = true; }
        for (float v : s->x) dc += v; const float mean = float(dc / len); for (auto& v : s->x) v -= mean; return s;
    }
};
struct WaveSettings { int method = 0, phase = 0, level = 0, frames = 0, spread = 0; float start = -1, end = -1, pitchHz = 0, pitchTimes = 1; // start and end as parts of the recording, -1 picks them; pitchHz 0 listens for it
    bool operator==(const WaveSettings& o) const { return method == o.method && phase == o.phase && level == o.level && frames == o.frames && spread == o.spread && start == o.start && end == o.end && pitchHz == o.pitchHz && pitchTimes == o.pitchTimes; } };
struct WaveCheck { int grade; String title, text; }; // 0 good, 1 handled or could be better, 2 a problem
struct WavePitch { // the pitch over time
    double hop = 441; std::vector<float> hz, clear, level; float root = 0, sure = 0; bool found = false; int notes = 1; double mid = 2048, from = 0, to = 0; // mid: how far into the recording the first reading is centred; from and to: the stretch worth using, in samples
    float at(double sample) const { if (hz.empty()) return root; const double p = jlimit(0., hz.size() - 1., (sample - mid) / hop); const size_t i = (size_t) p, j = jmin(i + 1, hz.size() - 1); return hz[i] + float(p - i) * (hz[j] - hz[i]); }
};
struct WaveResult { float steady = 1; /* how alike neighbouring cycles are */ std::shared_ptr<const Table> table; std::shared_ptr<const WaveSource> source; WavePitch pitch; std::vector<WaveCheck> checks; double from = 0, to = 0; float root = 0, moved = 0, dip = 0; int frames = 0, method = 1, phase = 1, cycles = 0; String error; float recGain = 1, tabGain = 1; double seconds() const { return source == nullptr ? 0 : (to - from) / source->sr; } };

struct WaveMaker {
    using Cx = std::complex<float>; static constexpr int N = Table::N, H = N / 2; static constexpr float TAU = MathConstants<float>::twoPi;
    std::function<bool()> stop = [] { return false; }; std::function<void(float)> progress = [](float) {};
    // ---- listening for the pitch: normalised autocorrelation, then the smoothest path through the candidates ----
    WavePitch listen(const WaveSource& s) const {
        WavePitch out; const int thin = jmax(1, int(s.sr / 44000)); const double sr = s.sr / thin; std::vector<float> x(s.x.size() / (size_t) thin); for (size_t i = 0; i < x.size(); ++i) { float v = 0; for (int k = 0; k < thin; ++k) v += s.x[i * (size_t) thin + (size_t) k]; x[i] = v / thin; }
        const int len = (int) x.size(), win = jmin(4096, jmax(256, len)), lagMax = win / 2, lagMin = jmax(4, int(sr / 2400)); const int hop = jmax(int(sr * .008), len / 700 + 1), count = jmax(1, (len - win) / hop + 1); out.hop = hop * thin; out.mid = win * thin * .5;
        struct Cand { float lag, score; }; std::vector<std::vector<Cand>> cands((size_t) count); std::vector<std::vector<float>> curves((size_t) count); dsp::FFT fft(13); const int F = 8192; std::vector<float> b((size_t) F * 2); out.level.resize((size_t) count); float loud = 1.0e-9f;
        for (int f = 0; f < count; ++f) {
            if (stop()) return out; const float* in = x.data() + jmin(f * hop, len - win); double e = 0; for (int i = 0; i < win; ++i) e += in[i] * in[i]; out.level[(size_t) f] = (float) std::sqrt(e / win); loud = jmax(loud, out.level[(size_t) f]);
            std::fill(b.begin(), b.end(), 0.f); std::copy(in, in + win, b.begin()); fft.performRealOnlyForwardTransform(b.data()); for (int k = 0; k < F; ++k) { const float p = b[(size_t) k * 2] * b[(size_t) k * 2] + b[(size_t) k * 2 + 1] * b[(size_t) k * 2 + 1]; b[(size_t) k * 2] = p; b[(size_t) k * 2 + 1] = 0; } fft.performRealOnlyInverseTransform(b.data());
            auto& c = curves[(size_t) f]; c.resize((size_t) lagMax + 1); double m = 2 * e; for (int t = 0; t <= lagMax; ++t) { c[(size_t) t] = m > 1e-12 ? float(2 * b[(size_t) t] / m) : 0.f; m -= (double) in[t] * in[t] + (double) in[win - 1 - t] * in[win - 1 - t]; }
            int t = 1; while (t < lagMax && c[(size_t) t] > 0) ++t; auto& list = cands[(size_t) f]; for (t = jmax(t, lagMin); t < lagMax; ++t) { const float y = c[(size_t) t], l = c[(size_t) t - 1], r = c[(size_t) t + 1]; if (y < .25f || y < l || y <= r) continue; const float bend = l - 2 * y + r, off = bend < 0 ? .5f * (l - r) / bend : 0.f; list.push_back({ t + off, jmin(1.f, y - .25f * (l - r) * off) }); }
            std::sort(list.begin(), list.end(), [](const Cand& p, const Cand& q) { return p.score > q.score; }); if (list.size() > 8) list.resize(8); progress(.35f * f / count);
        }
        std::vector<int> voiced; for (int f = 0; f < count; ++f) if (! cands[(size_t) f].empty() && out.level[(size_t) f] > loud * .012f) voiced.push_back(f);
        out.hz.assign((size_t) count, 0.f); out.clear.assign((size_t) count, 0.f); for (auto& l : out.level) l /= loud;
        if (voiced.empty()) { useLoudPart(out, s, (int) win * thin); return out; }
        std::vector<std::vector<float>> cost(voiced.size()); std::vector<std::vector<int>> back(voiced.size());
        for (size_t v = 0; v < voiced.size(); ++v) { const auto& now = cands[(size_t) voiced[v]]; cost[v].resize(now.size()); back[v].assign(now.size(), 0); const float weigh = .4f + .6f * std::sqrt(out.level[(size_t) voiced[v]]);
            for (size_t i = 0; i < now.size(); ++i) { const float own = weigh * (1 - now[i].score + .012f * std::log2(now[i].lag / lagMin)); if (v == 0) { cost[v][i] = own; continue; } const auto& was = cands[(size_t) voiced[v - 1]]; const float ease = .5f / (1 + .2f * (voiced[v] - voiced[v - 1] - 1)); float best = 1e9f; for (size_t j = 0; j < was.size(); ++j) { const float c = cost[v - 1][j] + ease * jmin(1.2f, std::abs(std::log2(now[i].lag / was[j].lag))); if (c < best) { best = c; back[v][i] = (int) j; } } cost[v][i] = best + own; } }
        std::vector<float> lag(voiced.size()); { size_t i = (size_t) (std::min_element(cost.back().begin(), cost.back().end()) - cost.back().begin()); for (size_t v = voiced.size(); v-- > 0; ) { lag[v] = cands[(size_t) voiced[v]][i].lag; i = (size_t) back[v][i]; } }
        // the octave is settled over the whole recording: the shortest cycle that repeats as well as any longer one
        const auto curveAt = [&](size_t v, float t) { const auto& c = curves[(size_t) voiced[v]]; if (t < 2 || t > lagMax - 2) return -1.f; float y = -1; for (int k = (int) t - 1; k <= (int) t + 2; ++k) y = jmax(y, c[(size_t) k]); return y; };
        const float times[7] = { .25f, 1 / 3.f, .5f, 1, 2, 3, 4 }; float mean[7]; for (int m = 0; m < 7; ++m) { double sum = 0, w = 1e-9, all = 1e-9; for (size_t v = 0; v < voiced.size(); ++v) { const float l = out.level[(size_t) voiced[v]], y = lag[v] * times[m] < lagMin ? -1.f : curveAt(v, lag[v] * times[m]); all += l; if (y > -1) { sum += y * l; w += l; } } mean[m] = w > all * .6 ? float(sum / w) : -1.f; }
        const float top = *std::max_element(mean, mean + 7), slack = .008f + .05f * (1 - top); int pick = 3; for (int m = 0; m < 7; ++m) if (mean[m] >= top - slack) { pick = m; break; }
        const float scale = times[pick]; for (size_t v = 0; v < voiced.size(); ++v) { const size_t f = (size_t) voiced[v]; float t = lag[v] * scale; const auto& c = curves[f]; int k = jlimit(2, lagMax - 2, roundToInt(t)); for (int q = jmax(2, k - 2); q <= jmin(lagMax - 2, k + 2); ++q) if (c[(size_t) q] > c[(size_t) k]) k = q; const float l = c[(size_t) k - 1], y = c[(size_t) k], r = c[(size_t) k + 1], bend = l - 2 * y + r; if (y >= l && y >= r && bend < 0) t = k + .5f * (l - r) / bend; out.hz[f] = float(sr / t); out.clear[f] = jlimit(0.f, 1.f, y); }
        { size_t v = 0; for (int f = 0; f < count; ++f) { while (v + 1 < voiced.size() && voiced[v + 1] <= f) ++v; if (out.hz[(size_t) f] > 0) continue; const size_t a = (size_t) voiced[v], b2 = (size_t) voiced[jmin(v + 1, voiced.size() - 1)]; out.hz[(size_t) f] = f < (int) a || a == b2 ? out.hz[a] : out.hz[a] * std::pow(out.hz[b2] / out.hz[a], float(f - (int) a) / float(b2 - a)); } } // quiet moments borrow the pitch around them
        // the best stretch: one note, clear and loud enough, leaving out the click of the attack and the fade at the end
        float common = 0, share = 0; { std::vector<std::pair<float, float>> o; double all = 0; for (int f : voiced) { const float w = out.level[(size_t) f] * (.1f + out.clear[(size_t) f]); o.push_back({ out.hz[(size_t) f], w }); all += w; } std::sort(o.begin(), o.end()); double near60 = 0; for (size_t i = 0, j = 0; i < o.size(); ++i) { near60 += o[i].second; while (o[i].first > o[j].first * 1.06f) near60 -= o[j++].second; if (near60 / all > share) { share = float(near60 / all); common = o[(i + j) / 2].first; } } } // the pitch most of it agrees on, within a semitone
        const auto trusted = [&](int f) { return share > .6f && std::abs(12 * std::log2(out.hz[(size_t) f] / common)) < .8f && out.clear[(size_t) f] > .2f; };
        struct Run { int a, b; double worth; }; std::vector<Run> runs; int a = -1, bad = 0; const auto semis = [&](int f, int g) { return std::abs(12 * std::log2(out.hz[(size_t) f] / out.hz[(size_t) g])); }; const int gap = jmax(2, int(.07 * s.sr / out.hop));
        const auto finish = [&](int b2) { if (a >= 0 && b2 > a) { double w = 0; for (int f = a; f <= b2; ++f) w += out.clear[(size_t) f] * std::sqrt(out.level[(size_t) f]); runs.push_back({ a, b2, w }); } a = -1; bad = 0; };
        int last = -1; for (int f = 0; f < count; ++f) { const bool good = (out.clear[(size_t) f] > .6f || trusted(f)) && out.level[(size_t) f] > .02f; if (good && a >= 0 && last >= 0 && semis(f, last) > 1.2f + .05f * (f - last)) finish(last); if (good) { last = f; if (a < 0) a = f; bad = 0; } else if (a >= 0 && ++bad > gap) finish(f - bad); } finish(count - 1 - bad);
        double sum = 0; for (int f : voiced) sum += out.clear[(size_t) f] * out.level[(size_t) f]; double w = 1e-9; for (int f : voiced) w += out.level[(size_t) f]; out.sure = float(sum / w);
        const Run* best = nullptr; for (auto& r : runs) if (best == nullptr || r.worth > best->worth) best = &r; int solid = 0; if (best != nullptr) for (auto& r : runs) solid += r.worth > best->worth * .25; out.notes = jmax(1, solid);
        if (best == nullptr || (best->b - best->a) * out.hop / s.sr < .02 || out.sure < .5f || (out.sure < .84f && share < .5f && (best->b - best->a) * out.hop < .4 * s.x.size())) { useLoudPart(out, s, win * thin); double lw = 0, ls = 0; for (int f : voiced) { lw += out.level[(size_t) f]; ls += out.level[(size_t) f] * std::log2(out.hz[(size_t) f]); } out.root = lw > 0 ? (float) std::exp2(ls / lw) : 0.f; return out; }
        out.found = true; std::vector<std::pair<float, float>> order; double ww = 0; for (int f = best->a; f <= best->b; ++f) { order.push_back({ out.hz[(size_t) f], out.level[(size_t) f] * out.clear[(size_t) f] }); ww += order.back().second; } std::sort(order.begin(), order.end()); double run = 0; out.root = order.back().first; for (auto& o : order) { run += o.second; if (run >= ww * .5) { out.root = o.first; break; } }
        double cs = 0, cw = 1e-9; for (int f = best->a; f <= best->b; ++f) { cs += out.clear[(size_t) f] * out.level[(size_t) f]; cw += out.level[(size_t) f]; } out.sure = float(cs / cw);
        { std::vector<float> c = out.hz; for (int f = best->a; f <= best->b; ++f) { float v[5]; int n = 0; for (int k = -2; k <= 2; ++k) v[n++] = out.hz[(size_t) jlimit(best->a, best->b, f + k)]; std::sort(v, v + 5); c[(size_t) f] = v[2]; } for (int f = best->a; f <= best->b; ++f) out.hz[(size_t) f] = (c[(size_t) jmax(best->a, f - 1)] + 2 * c[(size_t) f] + c[(size_t) jmin(best->b, f + 1)]) * .25f; for (int f = 0; f < best->a; ++f) out.hz[(size_t) f] = out.hz[(size_t) best->a]; for (int f = best->b + 1; f < count; ++f) out.hz[(size_t) f] = out.hz[(size_t) best->b]; }
        out.from = best->a * out.hop; out.to = best->b * out.hop + win * thin; tighten(out, s); return out;
    }
    static std::vector<float> loudness(const WaveSource& s, int step) { std::vector<float> e; for (size_t i = 0; i < s.x.size(); i += (size_t) step) { float p = 0; for (size_t k = i; k < jmin(s.x.size(), i + (size_t) step); ++k) p = jmax(p, std::abs(s.x[k])); e.push_back(p); } return e; }
    static void tighten(WavePitch& p, const WaveSource& s) { // from the moment the note is really there to just before it has faded
        const int step = jmax(1, int(s.sr * .003)); const auto e = loudness(s, step); const int a = jlimit(0, (int) e.size() - 1, int(p.from / step)), b = jlimit(a, (int) e.size() - 1, int(p.to / step)); float top = 0; for (int i = a; i <= b; ++i) top = jmax(top, e[(size_t) i]);
        int i = a, j = b; while (i < j && e[(size_t) i] < top * .03f) ++i; while (j > i && e[(size_t) j] < top * .015f) --j; const double skip = (i > 0 && e[(size_t) i - 1] < top * .1f) || i == 0 ? .006 * s.sr : 0; p.from = i * (double) step; p.to = jmin((double) s.x.size(), (j + 1) * (double) step); if (p.to - p.from > .1 * s.sr) p.from += skip;
    }
    static void useLoudPart(WavePitch& p, const WaveSource& s, int) { p.found = false; p.from = 0; p.to = (double) s.x.size(); tighten(p, s); }
    // ---- reading between samples without dulling the top ----
    static float between(const std::vector<float>& x, double p, float band) {
        static constexpr int TAPS = 16, FINE = 512; static const std::vector<float> table = [] { std::vector<float> t((size_t) ((FINE + 1) * TAPS * 2)); for (int f = 0; f <= FINE; ++f) { double sum = 0; for (int k = 0; k < TAPS * 2; ++k) { const double d = k - TAPS + 1 - f / (double) FINE, a = MathConstants<double>::pi * d, w = std::abs(d) >= TAPS ? 0 : .42 + .5 * std::cos(a / TAPS) + .08 * std::cos(2 * a / TAPS), v = (std::abs(d) < 1e-9 ? 1 : std::sin(a) / a) * w; t[(size_t) (f * TAPS * 2 + k)] = (float) v; sum += v; } for (int k = 0; k < TAPS * 2; ++k) t[(size_t) (f * TAPS * 2 + k)] /= (float) sum; } return t; }();
        const int i = (int) std::floor(p), len = (int) x.size(); const double part = p - i;
        if (band < .98f) { double y = 0, sum = 1e-9; const int reach = int(TAPS / band); for (int k = -reach; k <= reach; ++k) { const double d = (k - part) * band, a = MathConstants<double>::pi * d, w = (std::abs(d) < 1e-9 ? 1 : std::sin(a) / a) * (.5 + .5 * std::cos(jlimit(-1., 1., d / TAPS) * MathConstants<double>::pi)); const int at = i + k; if (at >= 0 && at < len) y += x[(size_t) at] * w; sum += w; } return float(y / sum); }
        const double fp = part * FINE; const int f = (int) fp; const float m = float(fp - f); const float* a = table.data() + f * TAPS * 2; const float* b = a + TAPS * 2; float y = 0; if (i - TAPS + 1 >= 0 && i + TAPS < len) { const float* in = x.data() + i - TAPS + 1; for (int k = 0; k < TAPS * 2; ++k) y += in[k] * (a[k] + m * (b[k] - a[k])); } else for (int k = 0; k < TAPS * 2; ++k) { const int at = i + k - TAPS + 1; if (at >= 0 && at < len) y += x[(size_t) at] * (a[k] + m * (b[k] - a[k])); } return y;
    }
    struct Frame { std::vector<Cx> h = std::vector<Cx>(H); float rms = 0; }; // one cycle as harmonics
    static float energy(const std::vector<Cx>& h) { double e = 0; for (int k = 1; k < H; ++k) e += std::norm(h[(size_t) k]); return (float) std::sqrt(e); }
    static void turn(std::vector<Cx>& h, float by) { for (int k = 1; k < H; ++k) { const float a = TAU * (float) std::fmod((double) k * by, 1.); h[(size_t) k] *= Cx(std::cos(a), std::sin(a)); } } // slides a cycle sideways by this part of its length
    // how far to slide a so that it sits on top of b
    float fit(const std::vector<Cx>& a, const std::vector<Cx>& b) const {
        static constexpr int M = 2048; std::vector<Cx> c((size_t) M), y((size_t) M); for (int k = 1; k < 256; ++k) c[(size_t) k] = a[(size_t) k] * std::conj(b[(size_t) k]); big.perform(c.data(), y.data(), true); int best = 0; for (int i = 1; i < M; ++i) if (y[(size_t) i].real() > y[(size_t) best].real()) best = i;
        const float l = y[(size_t) ((best + M - 1) % M)].real(), m = y[(size_t) best].real(), r = y[(size_t) ((best + 1) % M)].real(), bend = l - 2 * m + r, off = bend < 0 ? .5f * (l - r) / bend : 0.f; return (best + off) / M;
    }
    static float alike(const std::vector<Cx>& a, const std::vector<Cx>& b) { double ab = 0, aa = 1e-12, bb = 1e-12; for (int k = 1; k < H; ++k) { ab += (a[(size_t) k] * std::conj(b[(size_t) k])).real(); aa += std::norm(a[(size_t) k]); bb += std::norm(b[(size_t) k]); } return float(ab / std::sqrt(aa * bb)); }
    static float apart(const std::vector<Cx>& a, const std::vector<Cx>& b) { // how different two cycles sound, by their outline in third octaves
        double d = 0, w = 1e-9; int k = 1; double pa = 1e-12, pb = 1e-12; for (int i = 1; i < H; ++i) { pa += std::norm(a[(size_t) i]); pb += std::norm(b[(size_t) i]); } for (float edge = 1.5f; k < H; edge *= 1.26f) { double x = 0, y = 0; for (; k < H && k < edge; ++k) { x += std::norm(a[(size_t) k]); y += std::norm(b[(size_t) k]); } x = std::sqrt(x / pa); y = std::sqrt(y / pb); if (x + y < 1e-9) continue; const double lx = 20 * std::log10(x + 1e-3), ly = 20 * std::log10(y + 1e-3), m = x + y + .05; d += std::abs(lx - ly) * m; w += m; } return float(d / w); }
    dsp::FFT fftS { 11 }, big { 11 }, wide { 12 };
    static String noteName(float hz) { const float n = 69 + 12 * std::log2(jmax(1.f, hz) / 440); const int k = roundToInt(n); static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return String(names[(k % 12 + 12) % 12]) + String((int) std::floor(k / 12.f) - 1); }
    static int centsOff(float hz) { const float n = 69 + 12 * std::log2(jmax(1.f, hz) / 440); return roundToInt((n - std::round(n)) * 100); }

    std::shared_ptr<WaveResult> make(std::shared_ptr<const WaveSource> src, const WaveSettings& set, const WavePitch* heard = nullptr) {
        auto r = std::make_shared<WaveResult>(); r->source = src; if (src == nullptr || src->x.size() < 64 || src->peak < 1.0e-5f) { r->error = "This recording is silent"; return r; }
        const auto& s = *src; r->pitch = heard != nullptr ? *heard : listen(s); if (stop()) return r; auto& p = r->pitch; const double len = (double) s.x.size();
        r->from = set.start >= 0 ? set.start * len : p.from; r->to = set.end >= 0 ? set.end * len : p.to; if (r->to - r->from < 64) { r->from = jmax(0., jmin(r->from, len - 64)); r->to = r->from + 64; }
        if (s.knownHz > 0) { // it played this note itself, so the pitch can only be that note, a neat fraction or multiple of it, or an oscillator's own tuning. The one whose cycles repeat best wins
            const auto repeats = [&](const std::function<double(double)>& hz) { double sum = 0, w = 1e-12; for (int c = 0; c < 72; ++c) { const double t = r->from + (r->to - r->from) * (c + .5) / 72, T = s.sr / hz(t); if (t + T * 2 >= len) continue; double xy = 0, xx = 1e-12, yy = 1e-12; for (int i = 0; i < 256; ++i) { const double q = t + T * i / 256; const float u = between(s.x, q, 1), v = between(s.x, q + T, 1); xy += u * v; xx += u * u; yy += v * v; } sum += xy; w += std::sqrt(xx * yy); } return float(sum / w); };
            std::vector<std::pair<float, float>> tries; for (float k : { 4.f, 3.f, 2.f, 1.f, .5f, 1 / 3.f, .25f }) tries.push_back({ s.knownHz * k, 0.f }); if (p.found) { const float semi = 12 * std::log2(p.root / s.knownHz), whole = std::round(semi); if (std::abs(semi - whole) < .4f) tries.push_back({ s.knownHz * std::exp2(whole / 12), 0.f }); tries.push_back({ p.root, 0.f }); }
            float top = 0; for (auto& t : tries) { t.second = repeats([&](double) { return (double) t.first; }); top = jmax(top, t.second); } float root = s.knownHz; std::sort(tries.begin(), tries.end(), [](const auto& x, const auto& y) { return x.first > y.first; }); for (auto& t : tries) if (t.second > top - .02f - .15f * (1 - top)) { root = t.first; break; }
            for (auto& t : tries) if (std::abs(12 * std::log2(t.first / root)) < .2f && t.second > top - .03f && std::abs(12 * std::log2(t.first / s.knownHz) - std::round(12 * std::log2(t.first / s.knownHz))) < .001f) root = t.first; // an exact semitone beats one that was measured
            const float moving = p.found && p.sure > .6f ? repeats([&](double t) { return (double) p.at(t); }) : 0.f;
            if (! s.bends || moving < top + .015f) { if (top < .25f) { p.found = false; } else { p.hz.assign(jmax<size_t>(1, p.hz.size()), root); if (p.clear.size() != p.hz.size()) { p.clear.assign(p.hz.size(), 1.f); p.level.assign(p.hz.size(), 1.f); } p.root = root; p.found = true; p.notes = 1; p.sure = jmax(p.sure, top); }
                if (set.start < 0 && set.end < 0 && ! p.level.empty()) { int a = 0, b = (int) p.level.size() - 1; while (a < b && p.level[(size_t) a] < .06f) ++a; while (b > a && p.level[(size_t) b] < .03f) --b; r->from = a == 0 ? jmin(len * .1, s.sr * .004) : a * p.hop; r->to = b == (int) p.level.size() - 1 ? len : jmin(len, b * p.hop + p.mid * 2); } } // the whole note, since the pitch is known all the way
        }
        // the pitch to cut at
        float times = set.pitchTimes, fixed = 0; const bool lone = ! p.found && set.pitchHz <= 0 && len <= 4096 && set.method != 3, tracked = p.found || lone; if (lone) { r->from = 0; r->to = len; p.root = float(s.sr / len); p.hz.assign(1, p.root); p.clear.assign(1, 1.f); p.level.assign(1, 1.f); p.sure = 1; p.notes = 1; } if (set.pitchHz > 0) { const float ratio = tracked ? set.pitchHz / p.root : 0.f; const float whole = ratio >= 1 ? std::round(ratio) : ratio > 0 ? 1 / std::round(1 / ratio) : 0.f; if (whole > 0 && std::abs(12 * std::log2(ratio / whole)) < .6f) times *= ratio; else fixed = set.pitchHz; }
        double rs = 0, rw = 1e-9; for (size_t f = 0; f < p.hz.size(); ++f) { const double at = f * p.hop + p.mid; if (at >= r->from - p.hop && at <= r->to + p.hop) { const double w = .01 + p.level[f] * p.clear[f]; rs += w * std::log2(jmax(1.f, p.hz[f])); rw += w; } } const float here = tracked && rw > 1e-6 ? (float) std::exp2(rs / rw) : s.knownHz > 0 ? s.knownHz : 65.41f;
        r->root = fixed > 0 ? fixed * (set.pitchHz > 0 ? set.pitchTimes : 1.f) : here * times; const auto hzAt = [&](double at) { return jlimit(8.f, 6000.f, fixed > 0 || ! tracked ? r->root : p.at(at) * times); };
        double wob = 0, ww = 1e-9; if (tracked) for (size_t f = 0; f < p.hz.size(); ++f) { const double at = f * p.hop + p.mid; if (at >= r->from + p.mid * .5 && at <= r->to - p.mid * .5) { const double w = p.level[f], c = 1200 * std::log2(p.hz[f] / here); wob += w * c * c; ww += w; } } const float wobble = (float) std::sqrt(wob / ww);
        int method = set.method; if (method == 0) method = ! tracked && set.pitchHz <= 0 ? 3 : p.sure > .9f ? 1 : 2; r->method = method; // 1 detailed, 2 smooth, 3 texture
        // where each cycle starts
        std::vector<double> marks; { double at = r->from; while (at < r->to + 1 && marks.size() < 400000) { marks.push_back(at); at += lone ? len : s.sr / hzAt(at); } } const int cycles = (int) marks.size() - 1; r->cycles = cycles; if (cycles < 1 && method != 3) { r->error = "That part is shorter than one cycle of the note"; return r; }
        if (method != 3) { // noise against real movement: movement carries on in one direction from cycle to cycle, noise doesn't
            double rough = 0, all = 1e-12; for (int c = 0, skip = jmax(1, cycles / 60); c + 2 < cycles; c += skip) { const double a = marks[(size_t) c], b = marks[(size_t) c + 1], d = marks[(size_t) c + 2], e = marks[(size_t) c + 3 < marks.size() ? (size_t) c + 3 : (size_t) c + 2]; const int n = jlimit(32, 1024, int(b - a)); for (int i = 0; i < n; ++i) { const double q = i / (double) n; const float u = between(s.x, a + (b - a) * q, 1), v = between(s.x, b + (d - b) * q, 1), z = between(s.x, d + (e > d ? e - d : d - b) * q, 1); const double bend = u - 2. * v + z; rough += bend * bend / 6; all += (u * u + v * v + z * z) / 3.; } }
            r->steady = cycles > 2 ? (float) jlimit(0., 1., 1 - rough / all) : p.sure; if (set.method == 0) r->method = method = r->steady > (s.own ? .6f : .8f) ? 1 : 2; }
        const int reach = method == 1 ? (cycles >= 2 ? 2 : 1) : jlimit(1, 8, cycles / 2 * 2 >= 2 ? cycles / 2 * 2 : 1); int want = set.frames; if (want <= 0) want = method == 3 ? jlimit(1, 128, int((r->to - r->from) / s.sr * 40)) : jlimit(1, 256, cycles - reach + 1); if (method != 3) want = jmin(want, jmax(1, cycles - reach + 1)); want = jlimit(1, 256, want);
        const int many = set.spread == 1 && want > 2 ? jlimit(want, 384, method == 3 ? want * 3 : jmin(want * 3, cycles - reach + 1)) : want; std::vector<Frame> all((size_t) many); const int topH = jlimit(1, H - 1, int(s.sr * .5 / r->root)); std::vector<float> io((size_t) N * 2);
        for (int f = 0; f < many; ++f) {
            if (stop()) return r; progress(.35f + .45f * f / many); const double place = many > 1 ? f / double(many - 1) : .5; auto& h = all[(size_t) f].h;
            if (method == 3) texture(s, r->from + place * (r->to - r->from), r->root, h);
            else {
                const int first = roundToInt(place * jmax(0, cycles - reach)); std::fill(io.begin(), io.end(), 0.f); // overlapping neighbours fade into each other, so the cycle meets itself exactly at the join
                for (int i = 0; i < N; ++i) { float y = 0; for (int k = 0; k < reach; ++k) { const double u = i / double(N) + k; const int c = first + k; const double a = marks[(size_t) jmin(c, cycles)], b = marks[(size_t) jmin(c + 1, cycles)], step = b > a ? b - a : s.sr / r->root, at = a + i / double(N) * step; const float w = reach == 1 ? 1.f : (.5f - .5f * (float) std::cos(MathConstants<double>::twoPi * u / reach)) * 2 / reach; if (w > 1e-6f) y += w * between(s.x, at, (float) jmin(1., N / step)); } io[(size_t) i] = y; }
                if (reach == 1) { const float a = io[0], b = 2 * io[(size_t) N - 1] - io[(size_t) N - 2], jump = b - a; for (int i = 0; i < N; ++i) io[(size_t) i] -= jump * (i / float(N) - .5f); } // a lone cycle: level the ends instead
                fftS.performRealOnlyForwardTransform(io.data(), true); for (int k = 1; k < H; ++k) h[(size_t) k] = k <= topH ? Cx(io[(size_t) k * 2], io[(size_t) k * 2 + 1]) * (2.f / N) : Cx();
            }
            all[(size_t) f].rms = energy(h);
        }
        float loudest = 1e-9f; for (auto& f : all) loudest = jmax(loudest, f.rms);
        // line every cycle up with the ones before it
        if (method != 3) {
            size_t lead = 0; for (size_t f = 0; f < all.size(); ++f) if (all[f].rms > all[lead].rms) lead = f; { int strong = 1; float e1 = std::abs(all[lead].h[1]); float most = 0; for (int k = 1; k <= 8; ++k) most = jmax(most, std::abs(all[lead].h[(size_t) k])); if (e1 < most * .05f) for (int k = 2; k <= 8; ++k) if (std::abs(all[lead].h[(size_t) k]) >= most * .5f) { strong = k; break; } const float ph = std::arg(all[lead].h[(size_t) strong]); turn(all[lead].h, (-.25f - ph / TAU) / strong); }
            for (int way : { 1, -1 }) { std::vector<Cx> ref = all[lead].h; const float scale = 1 / jmax(1e-9f, all[lead].rms); for (auto& v : ref) v *= scale; for (int f = (int) lead + way; f >= 0 && f < (int) all.size(); f += way) { auto& fr = all[(size_t) f]; if (fr.rms < loudest * 1e-4f) continue; turn(fr.h, fit(fr.h, ref)); const float g = 1 / fr.rms; for (int k = 1; k < H; ++k) ref[(size_t) k] = ref[(size_t) k] * .6f + fr.h[(size_t) k] * (.4f * g); } }
        }
        // spread the frames by how much the sound changes instead of by the clock
        std::vector<Frame> out; if (many > want) { std::vector<double> along((size_t) many, 0.); for (int f = 1; f < many; ++f) along[(size_t) f] = along[(size_t) f - 1] + apart(all[(size_t) f].h, all[(size_t) f - 1].h); const double total = along.back(); for (int f = 0; f < many; ++f) along[(size_t) f] = (total > 1e-6 ? .85 * along[(size_t) f] / total : 0) + (total > 1e-6 ? .15 : 1.) * f / (many - 1); size_t at = 0; for (int f = 0; f < want; ++f) { const double goal = f / double(want - 1); while (at + 1 < (size_t) many && std::abs(along[at + 1] - goal) <= std::abs(along[at] - goal)) ++at; out.push_back(all[at]); } } else out = std::move(all);
        // phases: keep the real ones while neighbours agree, otherwise give every frame the same ones so nothing cancels in between
        std::vector<float> agree; for (size_t f = 1; f < out.size(); ++f) if (jmin(out[f].rms, out[f - 1].rms) > loudest * .003f) agree.push_back(alike(out[f].h, out[f - 1].h)); std::sort(agree.begin(), agree.end()); const float low = agree.empty() ? 1.f : agree[agree.size() / 12];
        r->phase = method == 3 ? 2 : set.phase != 0 ? set.phase : low < .8f ? 2 : 1;
        if (r->phase == 2 && method != 3 && out.size() > 1) { std::vector<Cx> sum((size_t) H); std::vector<float> amount((size_t) H, 1e-9f); for (auto& f : out) { const float g = 1 / jmax(loudest * .01f, f.rms); for (int k = 1; k < H; ++k) { const auto v = f.h[(size_t) k] * g; const float a = std::abs(v); sum[(size_t) k] += v * a; amount[(size_t) k] += a * a; } } // the phase each harmonic has most of the time
            for (int k = 1; k < H; ++k) { Cx d = sum[(size_t) k]; if (std::abs(d) < amount[(size_t) k] * .02f) { const float q = -MathConstants<float>::pi * std::fmod(k * (float) k / 64.f, 2.f); d = Cx(std::cos(q), std::sin(q)); } d /= jmax(1e-20f, std::abs(d)); for (auto& f : out) f.h[(size_t) k] = d * std::abs(f.h[(size_t) k]); } }
        // level
        if (set.level == 0) for (auto& f : out) { const float q = f.rms / loudest, g = q < 1e-4f ? 0.f : jmin(40.f, 1 / q) * jlimit(0.f, 1.f, (q - .001f) / .004f) / loudest; for (auto& v : f.h) v *= g; }
        for (size_t f = 1; f < out.size(); ++f) { const float ea = energy(out[f].h), eb = energy(out[f - 1].h); if (jmin(ea, eb) < 1e-5f) continue; double mid = 0; for (int k = 1; k < H; ++k) mid += std::norm((out[f].h[(size_t) k] + out[f - 1].h[(size_t) k]) * .5f); r->dip = jmin(r->dip, float(10 * std::log10(mid / (.5 * (ea * ea + eb * eb)) + 1e-9))); r->moved += apart(out[f].h, out[f - 1].h) * .25f; } if (out.size() > 1) { float span = 0; for (size_t f = 0; f < out.size(); f += jmax<size_t>(1, out.size() / 12)) for (size_t g = f + 1; g < out.size(); g += jmax<size_t>(1, out.size() / 12)) span = jmax(span, apart(out[f].h, out[g].h)); r->moved = span; }
        std::vector<float> raw(out.size() * (size_t) N); for (size_t f = 0; f < out.size(); ++f) { std::fill(io.begin(), io.end(), 0.f); for (int k = 1; k < H; ++k) { io[(size_t) k * 2] = out[f].h[(size_t) k].real(); io[(size_t) k * 2 + 1] = out[f].h[(size_t) k].imag(); } fftS.performRealOnlyInverseTransform(io.data()); std::copy(io.begin(), io.begin() + N, raw.begin() + (long) f * N); }
        if (stop()) return r; progress(.85f); r->table = std::make_shared<const Table>(raw); r->frames = (int) out.size();
        { double e = 0; float top = 1e-6f; const int a = (int) r->from, b = jmin((int) s.x.size(), (int) r->to); for (int i = a; i < b; ++i) { e += s.x[(size_t) i] * s.x[(size_t) i]; top = jmax(top, std::abs(s.x[(size_t) i])); } r->recGain = (float) jmin(.16 / std::sqrt(e / jmax(1, b - a) + 1e-12), .8 / top); double t = 0; for (int f = 0; f < r->frames; ++f) for (int i = 0; i < N; i += 4) t += r->table->at(f, 0)[i] * r->table->at(f, 0)[i]; r->tabGain = (float) jmin(.16 / std::sqrt(t / (r->frames * (N / 4)) + 1e-12), .8); } // so the two can be compared at the same loudness
        judge(*r, wobble, topH, tracked); progress(1); return r;
    }
    void texture(const WaveSource& s, double centre, float root, std::vector<Cx>& h) { // no single pitch: the strength of each region of the sound, hung on the harmonics of a note
        const int T = 4096; std::vector<float> b((size_t) T * 2); const auto& w = SpecClip::hann(); std::vector<double> e((size_t) H, 0.); const int jump = T / 4;
        for (int pass = -1; pass <= 1; ++pass) { const int from = int(centre) - T / 2 + pass * jump; std::fill(b.begin(), b.end(), 0.f); for (int i = 0; i < T; ++i) { const int at = from + i; if (at >= 0 && at < (int) s.x.size()) b[(size_t) i] = s.x[(size_t) at] * w[(size_t) i]; } wide.performRealOnlyForwardTransform(b.data(), true);
            const double bin = s.sr / T; for (int k = 1; k < T / 2; ++k) { const double place = k * bin / root, share = std::norm(Cx(b[(size_t) k * 2], b[(size_t) k * 2 + 1])) * (pass == 0 ? 2. : 1.); const int lo = (int) place; const double f = place - lo; if (lo >= 1 && lo < H) e[(size_t) lo] += share * (1 - f); if (lo + 1 < H) e[(size_t) lo + 1] += share * f; } }
        for (int k = 1; k < H; ++k) { const float a = (float) std::sqrt(e[(size_t) k]) / T, q = -MathConstants<float>::pi * std::fmod(k * (float) k / 48.f, 2.f); h[(size_t) k] = Cx(std::cos(q), std::sin(q)) * a; }
    }
    void judge(WaveResult& r, float wobble, int topH, bool tracked) const {
        const auto& s = *r.source; const auto& p = r.pitch; auto& c = r.checks; const double secs = (r.to - r.from) / s.sr;
        bool chord = false; if (tracked && p.sure < .965f && ! s.own) { const auto* t = r.table->at(r.frames / 2, 0); std::vector<float> b((size_t) N * 2); std::copy(t, t + N, b.begin()); fftS.performRealOnlyForwardTransform(b.data(), true); double low = 0, all = 1e-12; for (int k = 1; k < H; ++k) { const double e = b[(size_t) k * 2] * b[(size_t) k * 2] + b[(size_t) k * 2 + 1] * b[(size_t) k * 2 + 1]; all += e; if (k <= 2) low += e; } chord = low / all < .01 && r.root < 140; }
        if (! tracked) c.push_back({ 2, "Pitch", "No clear note, so its tone is used. Best with one held note" }); else if (chord) c.push_back({ 2, "Pitch", "This sounds like a chord. Use a single note" }); else if (p.notes > 1) c.push_back({ 1, "Pitch", "Several notes: the best one is used" }); else if (wobble > 35) c.push_back({ 1, "Pitch", "Moves by " + String(roundToInt(wobble)) + " cents, flattened for you" }); else c.push_back({ 0, "Pitch", "One steady note, " + noteName(r.root) });
        if (tracked) c.push_back(topH >= 150 ? WaveCheck { 0, "Brightness", "Low enough to keep " + String(topH) + " harmonics" } : topH >= 70 ? WaveCheck { 1, "Brightness", String(topH) + " harmonics. A lower note keeps more" } : WaveCheck { 2, "Brightness", "High note, only " + String(topH) + " harmonics. Play it 2 octaves lower" }); else c.push_back({ 0, "Brightness", "Up to " + String(topH) + " harmonics" });
        if (r.method == 3) c.push_back({ secs > .3 ? 0 : 1, "Length", String(secs, 2) + " seconds" }); else c.push_back(r.cycles >= 48 ? WaveCheck { 0, "Length", String(secs, 1) + " s, " + String(r.cycles) + " cycles to choose from" } : WaveCheck { 1, "Length", "Only " + String(r.cycles) + " cycles. 1 to 4 seconds is ideal" });
        if (tracked && s.own) c.push_back(r.steady > .6f ? WaveCheck { 0, "Clean", r.steady > .93f ? "Dry and clear" : "Clear, and changing quickly" } : WaveCheck { 1, "Clean", "Noisy, so neighbouring cycles are averaged" }); else if (tracked && ! chord) c.push_back(r.steady > .93f ? WaveCheck { 0, "Clean", "Dry and clear" } : r.steady > .75f ? WaveCheck { 1, "Clean", "Some noise, detune or reverb. Smooth reduces it" } : WaveCheck { 2, "Clean", "A lot of noise or reverb. Turn effects off if you can" });
        if (s.clipped) c.push_back({ 2, "Level", "Clipped. Turn the sound down and try again" }); else if (s.peak < .02f) c.push_back({ 1, "Level", "Very quiet, turned up for you" }); else c.push_back({ 0, "Level", "Good" });
        if (s.cancels) c.push_back({ 1, "Stereo", "Left and right cancel out, so one side is used" }); else if (s.width > .12f) c.push_back({ 1, "Stereo", "Wide, mixed to mono. Wavetables are mono" });
        if (r.frames > 1) c.push_back(r.moved < 1.5f ? WaveCheck { 1, "Movement", "Barely changes, so Position will do little" } : r.dip < -2.5f ? WaveCheck { 1, "Movement", "Some thin spots. Set Phases to Matched" } : WaveCheck { 0, "Movement", "Sweeps smoothly" }); else c.push_back({ 1, "Movement", "One frame, so Position does nothing" });
    }
    // ---- a file other synths understand: 2048 samples a frame, 32-bit, with the label Serum writes ----
    static bool write(const File& file, const Table& t) {
        file.getParentDirectory().createDirectory(); MemoryOutputStream o; const int frames = jmin(256, t.frames); const uint32 bytes = (uint32) (frames * N * 4); const String label = "<!>2048 10000000 wavetable (Crimson)"; MemoryBlock tag(48, true); std::memcpy(tag.getData(), label.toRawUTF8(), (size_t) jmin(47, label.length()));
        o.write("RIFF", 4); o.writeInt((int) (4 + 26 + 12 + 56 + 8 + bytes)); o.write("WAVE", 4); o.write("fmt ", 4); o.writeInt(18); o.writeShort(3); o.writeShort(1); o.writeInt(44100); o.writeInt(44100 * 4); o.writeShort(4); o.writeShort(32); o.writeShort(0); o.write("fact", 4); o.writeInt(4); o.writeInt(frames * N);
        o.write("clm ", 4); o.writeInt(48); o.write(tag.getData(), 48); o.write("data", 4); o.writeInt((int) bytes); for (int f = 0; f < frames; ++f) for (int i = 0; i < N; ++i) o.writeFloat(t.at(f, 0)[i]); return file.replaceWithData(o.getData(), o.getDataSize());
    }
};

struct Crimson : AudioProcessor {
    HarmonicTuner colour; Widener widener;
    // ---- making wavetables: a recorder, and a player that compares a recording with the table made from it ----
    struct Tape { std::vector<float> L, R; std::atomic<int> state { 0 }, size { 0 }; int quiet = 0; double sr = 44100; std::atomic<bool> after { true }; } tape; // state: 0 idle, 1 waiting for sound, 2 recording, 3 done
    struct Making { std::shared_ptr<const WaveSource> source; std::shared_ptr<const WavePitch> heard; std::shared_ptr<const WaveResult> result, savedOf; WaveSettings set; File file, saved; String name, given, savedAs; bool wasOwn = false; int note = 2, length = 2, effects = 1; } making; // kept here so that closing the window loses nothing
    void startTape() { const double sr = getSampleRate() > 0 ? getSampleRate() : 44100; std::vector<float> a((size_t) (sr * 20)), b((size_t) (sr * 20)); { const ScopedLock lock(getCallbackLock()); tape.L.swap(a); tape.R.swap(b); tape.size = 0; tape.quiet = 0; tape.sr = sr; tape.state = 1; } }
    void stopTape() { const ScopedLock lock(getCallbackLock()); if (tape.state == 1) tape.state = 0; if (tape.state == 2) tape.state = 3; }
    void feedTape(const AudioBuffer<float>& b) {
        const int st = tape.state.load(); if (st != 1 && st != 2) return; const int n = b.getNumSamples(); const float peak = b.getMagnitude(0, n); if (st == 1) { if (peak < .004f) return; tape.state = 2; }
        int at = tape.size.load(); const int room = jmin(n, (int) tape.L.size() - at); for (int i = 0; i < room; ++i) { tape.L[(size_t) (at + i)] = b.getSample(0, i); tape.R[(size_t) (at + i)] = b.getSample(1, i); } tape.size = at + room; tape.quiet = peak < .0015f ? tape.quiet + n : 0;
        if (at + room >= (int) tape.L.size() || tape.quiet > int(.6 * tape.sr)) tape.state = 3;
    }
    struct Listen { std::shared_ptr<const WaveResult> made; int what = 0; double at = 0, phase = 0; float fade = 0; bool leaving = false; } hear; std::atomic<float> hearAt { -1 }; std::atomic<int> hearing { 0 }; // what: 1 the recording, 2 the wavetable
    void listenTo(std::shared_ptr<const WaveResult> r, int what, bool keepPlace = false) { { const ScopedLock lock(getCallbackLock()); if (what == 0) hear.leaving = true; else { hear.made.swap(r); hear.what = what; hear.leaving = false; if (! keepPlace) { hear.at = 0; hear.phase = 0; hear.fade = 0; } hearing = what; } } } // r, now holding the old one, is freed here and not by the audio thread
    void addListen(AudioBuffer<float>& b) {
        if (hearing.load() == 0 || hear.made == nullptr || hear.made->table == nullptr) return; const auto& m = *hear.made; const double sr = getSampleRate(), secs = hear.what == 2 ? jmax(1., m.seconds()) : m.seconds(); const auto& x = m.source->x; const int l = Table::level(m.root, sr); const float step = float(1 / (.008 * sr));
        for (int i = 0; i < b.getNumSamples(); ++i) {
            const bool ending = hear.leaving || hear.at > secs - .008; hear.fade = jlimit(0.f, 1.f, hear.fade + (ending ? -step : step)); if (ending && hear.fade <= 0) { hearing = 0; hearAt = -1; hear.leaving = false; return; }
            float y; if (hear.what == 1) { const double p = m.from + hear.at * m.source->sr; const size_t k = (size_t) p; const float f = float(p - k); y = k + 1 < x.size() ? (x[k] + f * (x[k + 1] - x[k])) * m.recGain : 0.f; } else { y = m.table->get((float) jlimit(0., 1., hear.at / secs), l, (float) hear.phase) * m.tabGain; hear.phase += m.root / sr; hear.phase -= std::floor(hear.phase); }
            y *= hear.fade; b.addSample(0, i, y); b.addSample(1, i, y); hear.at += 1 / sr;
        }
        hearAt = (float) jlimit(0., 1., hear.at / secs);
    }
    // ---- this sound, played as one clean note by a silent copy of Crimson ----
    std::unique_ptr<Crimson> makeTwin(int effects) { // effects: 0 all, 1 everything but echoes, 2 none
        auto t = std::make_unique<Crimson>(); MemoryBlock m; getStateInformation(m); t->setStateInformation(m.getData(), (int) m.getSize()); const auto put = [&](int i, float v) { auto* q = t->s.param[(size_t) i]; q->setValueNotifyingHost(q->convertTo0to1(v)); };
        for (int o = 0; o < 4; ++o) { t->s.user[o] = s.user[o]; t->s.clip[o] = s.clip[o]; t->s.clipSpec[o] = s.clipSpec[o]; t->s.clipSr[o] = s.clipSr[o]; t->s.clipRoot[o] = s.clipRoot[o]; } t->s.sample = s.sample; t->s.sampleSr = s.sampleSr;
        put(AMODE, 0); put(GLIDE, 0); put(SON, 0); for (int r = GAIN; r < ROUTES; r += NUM) t->setRoute(r, 0, 0); put(GAIN, .2f); t->bypass = effects == 2 ? 511u : t->bypass.load() | (effects == 1 ? (1u << 4) | (1u << 5) : 0u);
        t->s.bpm = s.bpm; const double sr = getSampleRate() > 8000 ? getSampleRate() : 44100; t->setPlayConfigDetails(0, 2, sr, 256); t->prepareToPlay(sr, 256); return t;
    }
    std::shared_ptr<WaveSource> perform(int note, double secs, const std::function<bool()>& stop, const std::function<void(float)>& progress) {
        const double sr = getSampleRate(); const int len = int(secs * sr) + 256; AudioBuffer<float> out(2, len), b(2, 256); out.clear(); for (int at = 0; at < len; at += 256) { if (stop()) return nullptr; MidiBuffer m; if (at == 0) m.addEvent(MidiMessage::noteOn(1, note, .8f), 0); processBlock(b, m); const int n = jmin(256, len - at); for (int c = 0; c < 2; ++c) out.copyFrom(c, at, b, c, 0, n); progress(at / (float) len); }
        const int late = getLatencySamples(); AudioBuffer<float> cut(2, len - late); for (int c = 0; c < 2; ++c) cut.copyFrom(c, 0, out, c, late, len - late); auto w = WaveSource::from(cut, len - late, sr, "My sound"); if (w != nullptr) { w->own = true; for (int o = 0; o < 4; ++o) w->bends = w->bends || s.isRouted(oscBase(o) + 4) || s.isRouted(FINE + o); for (int l = 0; l < LFOS; ++l) w->bends = w->bends || (int) s.v(lfoP(l) + 1) == 4; w->knownHz = 440 * std::exp2((note - 69) / 12.f); w->clipped = false; } return w;
    }
    static std::shared_ptr<WaveSource> openAudio(const File& file) {
        AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<AudioFormatReader> in(fm.createReaderFor(file)); if (in == nullptr || in->lengthInSamples < 32) return nullptr; const int len = (int) std::min<int64>(in->lengthInSamples, int64(in->sampleRate * 30)); AudioBuffer<float> b(jlimit(1, 2, (int) in->numChannels), len); in->read(&b, 0, len, 0, true, b.getNumChannels() > 1); return WaveSource::from(b, len, in->sampleRate, file.getFileNameWithoutExtension());
    }
    static bool readyMade(const File& file) { // already a wavetable, so it only needs loading
        AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<AudioFormatReader> in(fm.createReaderFor(file)); if (in == nullptr) return false; if (in->lengthInSamples <= 4096) return true; if (in->lengthInSamples > 256 * 8192) return false; const int len = (int) in->lengthInSamples; AudioBuffer<float> b(1, len); in->read(&b, 0, len, 0, true, false); bool sure = false; const int n = frameSize(file, b.getReadPointer(0), len, &sure); return sure && (n != 2048 || len % 2048 == 0);
    }
    static File freeName(const File& dir, String name) { name = File::createLegalFileName(name.trim()); if (name.isEmpty()) name = "My wavetable"; File f = dir.getChildFile(name + ".wav"); for (int i = 2; f.existsAsFile(); ++i) f = dir.getChildFile(name + " " + String(i) + ".wav"); return f; }
    static int semisFor(const WaveResult& r) { return r.source == nullptr || r.source->knownHz <= 0 || r.method == 4 ? 0 : jlimit(-24, 24, roundToInt(12 * std::log2(r.root / r.source->knownHz))); } // how far the table has to be tuned for the keys to play what they played before
    void useTable(int o, const File& file, double secs, bool moving, const WaveResult* own = nullptr) { // puts a table on an oscillator and, if wanted, moves through it in the time the recording took
        const auto put = [&](int i, float v) { auto* q = s.param[(size_t) i]; q->setValueNotifyingHost(q->convertTo0to1(v)); }; if (! loadTable(o, file)) return; if (o < 3) put(TYPE + o, 0); put(oscBase(o), 25); if (s.v(oscBase(o) + 7) < .05f) put(oscBase(o) + 7, .8f); const int pos = oscBase(o) + 2;
        if (own != nullptr) { put(oscBase(o) + 1, 0); put(oscBase(o) + 5, 1); put(TMODE + o, 0); put(FINE + o, 0); put(oscBase(o) + 4, (float) semisFor(*own)); } // warp, unison and tuning are part of the recording already
        if (! moving) return;
        int l = -1; for (int r = pos; r < ROUTES; r += NUM) { const int k = lfoOf(s.src[r].load()); if (k >= 0 && (int) s.v(lfoP(k)) == 5 && (int) s.v(modeP(k)) == 1) l = k; } const bool again = l >= 0; if (! again) { if (s.isRouted(pos)) return; for (int k = LFOS; --k >= 0 && l < 0; ) { bool busy = s.v(lfoP(k) + 1) > .5f; for (auto& x : s.src) busy = busy || x.load() == lfoSource(k); for (int i : { lfoP(k) + 2, lfoP(k) + 3 }) busy = busy || s.isRouted(i); if (! busy) l = k; } } if (l < 0) return;
        put(pos, 0); setCurve(l, { { 0, -1, 0 }, { 1, 1, 0 } }); put(lfoP(l), 5); put(modeP(l), 1); put(syncP(l), 0); put(lfoP(l) + 2, (float) jlimit(.02, 30., 1 / jmax(.05, secs))); put(lfoP(l) + 3, 1); if (! again) addRoute(pos, lfoSource(l), 1);
    }
    ModDelay chorus, flanger; float apz[2][12] {}, phz = 0, phb[2] {}, hold[2] {}, holdT = 0, kEnv[4] {}, kGain[3] {}, kLo[2][2] {}, kMid[2][2] {}, chS = 0, flS = 0, phS = 0, midS = 0; std::atomic<float> reduction { 0 };
    dsp::StateVariableTPTFilter<float> bellF; AudioBuffer<float> dryBuf;
    // chain: nine 4-bit slots holding the module numbers, and one bit per module that is switched off
    static constexpr int FXS = 9; static constexpr uint64 defaultChain = 0x765432180ull; std::atomic<uint64> chain { defaultChain }; std::atomic<uint32> bypass { 0 }; uint64 playing_ = defaultChain; float onS[FXS] { 1, 1, 1, 1, 1, 1, 1, 1, 1 }; 
    // when an effect starts, stops or moves, its input is bridged so no step gets into its echoes or tail
    // ---- last line of defence: nothing may keep sounding by itself, and broken numbers never reach the speakers ----
    std::atomic<bool> clearSoon { false }; int trips = 0, windowAt = 0, stubborn = 0; float windowPeak = 0, windowWas = 0;
    void clearEffects() { // empties every echo, tail and feedback loop; sizes stay the same, so nothing is allocated
        const double sr = getSampleRate(); delay.clear(); reverb.reset(); verb.prepare(sr); chorus.prepare(sr); flanger.prepare(sr); delayCut = {}; verbCut = {}; bellF.reset();
        for (auto& c : echoDiff) for (auto& d : c) d.size((double) d.buf.size());
        for (int c = 0; c < 2; ++c) { std::fill(apz[c], apz[c] + 12, 0.f); phb[c] = hold[c] = tone[c] = damp[c] = eqL[c] = eqH[c] = 0; for (int k = 0; k < 2; ++k) kLo[c][k] = kMid[c][k] = 0; }
        for (auto& x : kEnv) x = 0; for (auto& x : kGain) x = 0; colour.sleeping = false; colour.rest(); widener.prepare(sr); limiter.prepare(sr); for (auto& j : joint) j.rest(); outJoint.rest(); windowAt = stubborn = 0; windowPeak = windowWas = 0;
    }
    void guard(AudioBuffer<float>& b, bool notes) {
        const int n = b.getNumSamples(); bool broken = false; float peak = 0; for (int c = 0; c < 2; ++c) { const float* x = b.getReadPointer(c); for (int i = 0; i < n; ++i) { if (! (std::abs(x[i]) < 1000.f)) broken = true; peak = jmax(peak, std::abs(x[i])); } }
        if (broken) { b.clear(); clearEffects(); for (int i = 0; i < synth.getNumVoices(); ++i) synth.getVoice(i)->stopNote(0, false); ++trips; return; }
        if (notes) { windowAt = stubborn = 0; windowPeak = windowWas = 0; return; }
        // with no notes left, every tail has to be fading; one that isn't gets faded out and emptied
        windowPeak = jmax(windowPeak, peak); if ((windowAt += n) < int(2 * getSampleRate())) return;
        stubborn = windowPeak > .02f && windowPeak > windowWas * .97f && windowWas > 0 ? stubborn + 1 : 0; windowWas = windowPeak; windowPeak = 0; windowAt = 0;
        if (stubborn >= 2) { b.applyGainRamp(0, n, 1, 0); clearEffects(); ++trips; }
    }
    SafetyLimiter limiter;
    int restFor = 0; AudioBuffer<float> wetBuf;
    struct Joint { float last[2] {}, off[2] {}; bool fresh = true; void run(AudioBuffer<float>& b) {
        const int n = b.getNumSamples(); if (n == 0) return;
        for (int c = 0; c < 2; ++c) { auto* w = b.getWritePointer(c); if (fresh) off[c] = last[c] - w[0]; if (std::abs(off[c]) > 1.0e-6f) for (int i = 0; i < n; ++i) { w[i] += off[c]; off[c] *= .998f; } last[c] = w[n - 1]; }
        fresh = false; } void rest() { last[0] = last[1] = off[0] = off[1] = 0; fresh = true; } };
    Joint joint[FXS], outJoint;
    void setChain(uint64 order, uint32 off) { chain = order; bypass = off; state.state.setProperty("chain", String::toHexString((int64) order) + "," + String((int) off), nullptr); }
    void loadChain() {
        auto t = StringArray::fromTokens(state.state.getProperty("chain").toString(), ",", ""); uint64 c = 0; uint32 seen = 0, eight = 0;
        if (t.size() == 2) { c = (uint64) t[0].getHexValue64(); for (int i = 0; i < FXS; ++i) { const uint32 bit = 1u << ((c >> (4 * i)) & 15); seen |= bit; if (i < 8) eight |= bit; } }
        if (seen != 511 && eight == 255) { uint64 wide = 0; int at = 0; for (int i = 0; i < 8; ++i) { const uint64 which = (c >> (4 * i)) & 15; wide |= which << (4 * at++); if (which == 0) wide |= (uint64) 8 << (4 * at++); } c = wide; seen = 511; } // older sound: Colour goes in after distortion
        const bool ok = seen == 511; chain = ok ? c : (uint64) defaultChain; bypass = ok ? (uint32) t[1].getIntValue() : 0u;
    }
    template <class F> void runEffect(int which, AudioBuffer<float>& buf, F& fx) {
        const int num = buf.getNumSamples(); const float sr = (float) getSampleRate(), tau = MathConstants<float>::twoPi;
        auto* L = buf.getWritePointer(0); auto* R = buf.getWritePointer(1); auto pole = [sr, tau](float hz) { return 1 - std::exp(-tau * hz / sr); };
        if (which == 0) { // distortion with bit depth and sample-rate reduction
            const float amount = fx(DRIVE), xm = fx(XMIX), tc = pole(fx(XTONE)), bits = fx(XBITS), down = fx(XDOWN); const int dt = (int) fx(DTYPE);
            const bool crush = bits < 15.95f || down > 1.02f; if (amount < .001f && ! crush && fx(XTONE) > 19900) return;
            const float levels = std::pow(2.f, bits - 1);
            for (int i = 0; i < num; ++i) {
                holdT += 1; const bool take = holdT >= down; if (take) holdT = jmax(0.f, holdT - down);
                for (int c = 0; c < 2; ++c) {
                    float& x = (c ? R : L)[i]; float y = amount > .001f ? distort(dt, x, amount) : x;
                    if (down > 1.02f) { if (take) hold[c] = y; y = hold[c]; }
                    if (bits < 15.95f) y = std::round(y * levels) / levels;
                    tone[c] += tc * (y - tone[c]); x += xm * (tone[c] - x);
                }
            }
        }
        if (which == 8) {
            const float mix = fx(HMIX); colour.keys(synth.down); if (mix < .0005f && colour.mix < .0005f) { colour.rest(); return; }
            colour.run(L, R, num, mix, fx(HTUNE), fx(HFROM), fx(HRING), fx(HTILT), (int) fx(HKEY), (int) fx(HSCALE));
        }
        if (which == 1 || which == 2) {
            const bool ch = which == 1; auto& unit = ch ? chorus : flanger; float& ms = ch ? chS : flS; const float mix = fx(ch ? CHORUS : FLANGE); if (mix < .0005f && ms < .0005f) return;
            const int type = (int) fx(ch ? CTYPE : FLTYPE); const float rate = fx(ch ? CRATE : FRATE), depth = fx(ch ? CDEPTH : FDEPTH), wid = ch ? fx(CWID) : 1.f, man = fx(FMAN);
            float fb = fx(ch ? CFB : FFB); int taps = 1; float base = 7, dep = depth * 9, spread = .25f, second = 0, sign = 1;
            if (ch) { if (type == 0) taps = 2; if (type == 1) { taps = 2; base = 5; dep = depth * 4; spread = .5f; } if (type == 2) { taps = 3; base = 9; second = .12f; spread = .17f; } if (type == 3) { base = 2; dep = depth * 5; spread = 0; } }
            else { base = man; dep = depth * 5; spread = 0; if (type == 1) { dep = depth * 10; fb = jlimit(-.96f, .96f, fb * 1.25f); } if (type == 2) spread = .5f; if (type == 3) { fb = -fb; sign = -1; } }
            for (int i = 0; i < num; ++i) {
                ms += .002f * (mix - ms); const float in[2] = { L[i], R[i] }; float w[2]; unit.run(in, w, sr, rate, fb, taps, base, dep, spread, second);
                const float m = (w[0] + w[1]) * .5f, d = (w[0] - w[1]) * .5f * wid; w[0] = m + d; w[1] = m - d;
                if (ch && type == 3) { L[i] += ms * (w[0] - L[i]); R[i] += ms * (w[1] - R[i]); }
                else { const float dry = 1 - ms * .4f, wet = ms * .6f * sign; L[i] = L[i] * dry + w[0] * wet; R[i] = R[i] * dry + w[1] * wet; }
            }
        }
        if (which == 3) {
            const float mix = fx(PHASER); if (mix < .0005f && phS < .0005f) return;
            const int type = (int) fx(PTYPE), counts[5] = { 4, 6, 8, 12, 6 }, stages = counts[jlimit(0, 4, type)]; const float rate = fx(PRATE), depth = fx(PDEPTH), fb = fx(PFB), centre = fx(PFREQ); float a[2] {};
            for (int i = 0; i < num; ++i) {
                phz += rate / sr; phz -= std::floor(phz); phS += .002f * (mix - phS);
                if (i % 8 == 0) for (int c = 0; c < 2; ++c) { const float f = jlimit(30.f, sr * .42f, centre * std::pow(2.f, 2.4f * depth * std::sin(tau * (phz + (type == 4 ? c * .5f : c * .08f))))), t = std::tan(MathConstants<float>::pi * f / sr); a[c] = (t - 1) / (t + 1); }
                for (int c = 0; c < 2; ++c) {
                    float& x = (c ? R : L)[i]; float y = x + std::tanh(phb[c]) * fb;
                    for (int k = 0; k < stages; ++k) { const float o = a[c] * y + apz[c][k]; apz[c][k] = y - a[c] * o; y = o; }
                    phb[c] = y; x = x * (1 - phS * .5f) + y * phS * .5f;
                }
            }
        }
        if (which == 4) {
            const float mix = fx(DMIX), fb = fx(DFB), dc = pole(fx(DDAMP)), dlc = pole(fx(DLO)), dhc = pole(fx(DHI)), warm = pole(3200);
            const int div = (int) fx(DSYNC), size = delay.getNumSamples(), dm = (int) fx(DMODE); const float secs = div > 0 ? 1 / s.rateHz(div, 1) : fx(DTIME);
            const int time = jlimit(1, size - 1, int(secs * sr)), revLen = jlimit(64, size / 2 - 4, time);
            for (int i = 0; i < num; ++i) {
                float x[2] = { L[i], R[i] }, d[2], send[2];
                wow += 1 / (double) sr; if (wow > 100) wow = 0; revPos = (revPos + 1) % revLen;
                const float drift = dm == 2 ? sr * (.0011f * (1 + (float) std::sin(wow * 3.9)) + .00011f * (float) std::sin(wow * 39)) : dm == 3 ? sr * .0004f * (1 + (float) std::sin(wow * 5)) : 0.f;
                for (int c = 0; c < 2; ++c) {
                    send[c] = delayCut.run(c, x[c], dlc, dhc); float e = 0;
                    if (dm == 4) for (int h = 0; h < 2; ++h) { const float p = std::fmod(revPos / (float) revLen + h * .5f, 1.f), w = std::sin(MathConstants<float>::pi * p); e += echo(c, 1 + 2 * p * revLen) * w * w; }
                    else e = echo(c, time + drift);
                    if (dm == 5) for (auto& f : echoDiff[c]) e = f.run(e, .6f);
                    damp[c] += (dm == 3 ? jmin(dc, warm) : dc) * (e - damp[c]); d[c] = dm == 2 || dm == 3 ? std::tanh(damp[c] * 1.4f) / 1.4f : damp[c];
                }
                mixS += .002f * (mix - mixS);
                for (int c = 0; c < 2; ++c) { delay.setSample(c, writePos, dm == 1 ? (c == 0 ? (send[0] + send[1]) * .5f : 0.f) + d[1 - c] * fb : send[c] + d[c] * fb); (c ? R : L)[i] = x[c] + d[c] * mixS; }
                writePos = (writePos + 1) % size;
            }
        }
        if (which == 5) {
            const int vt = (int) fx(VTYPE); const float vlc = pole(fx(VLO)), vhc = pole(fx(VHI)), vm = fx(VERB), vs = fx(VSIZE), vd = fx(VDAMP), vw = fx(VWIDTH);
            if (vm < .0005f && verbS < .0005f) return;
            Reverb::Parameters rp; rp.wetLevel = .3125f; rp.dryLevel = 0; rp.roomSize = vs; rp.damping = vd; rp.width = vw; reverb.setParameters(rp);
            wetBuf.setSize(2, num, false, false, true); float* wl = wetBuf.getWritePointer(0); float* wr = wetBuf.getWritePointer(1);
            for (int i = 0; i < num; ++i) { wl[i] = verbCut.run(0, L[i], vlc, vhc); wr[i] = verbCut.run(1, R[i], vlc, vhc); }
            if (vt == 0) reverb.processStereo(wl, wr, num);
            else for (int i = 0; i < num; ++i) { verb.run(vt, wl[i], wr[i], vs, vd); const float mid = (wl[i] + wr[i]) * .5f, side = (wl[i] - wr[i]) * .5f * vw; wl[i] = mid + side; wr[i] = mid - side; }
            for (int i = 0; i < num; ++i) { verbS += .002f * (vm - verbS); L[i] += wl[i] * verbS; R[i] += wr[i] * verbS; }
        }
        if (which == 6) {
            const float cm = fx(COMP); compIn = Decibels::gainToDecibels(buf.getMagnitude(0, num), -60.f);
            if (cm < .001f && compS < 1.001f) { reduction = 0; return; }
            const int type = (int) fx(KTYPE); const float ratio = type == 3 ? 40.f : fx(CRATIO), thr = -30 * cm, slope = 1 - 1 / ratio, km = fx(KMIX);
            const float atk = type == 3 ? .3f : type == 2 ? fx(CATK) * 2 + 12 : fx(CATK), rel = fx(CREL) * (type == 1 ? 1.6f : 1.f), ak = 1 - std::exp(-1000 / (atk * sr)), rk = 1 - std::exp(-1000 / (rel * sr));
            const float c1 = pole(150), c2 = pole(2600); float worst = 0;
            auto db = [](float x) { return 20 * std::log10(x + 1.0e-6f); }; auto lin = [](float x) { return std::pow(10.f, x / 20); };
            for (int i = 0; i < num; ++i) {
                compS += .002f * (1 + cm - compS); const float in[2] = { L[i], R[i] }; float y[2] {};
                if (type == 4) { // three bands, squeezed from above and lifted from below
                    float band[3][2];
                    for (int c = 0; c < 2; ++c) { float a1 = in[c]; for (int k = 0; k < 2; ++k) { kLo[c][k] += c1 * (a1 - kLo[c][k]); a1 = kLo[c][k]; } band[0][c] = a1; float a2 = in[c] - a1; const float rest = a2; for (int k = 0; k < 2; ++k) { kMid[c][k] += c2 * (a2 - kMid[c][k]); a2 = kMid[c][k]; } band[1][c] = a2; band[2][c] = rest - a2; }
                    for (int b = 0; b < 3; ++b) {
                        const float lev = jmax(std::abs(band[b][0]), std::abs(band[b][1])); float& e = kEnv[1 + b]; e += (lev > e ? ak : rk) * (lev - e);
                        const float d = db(e), raw = jlimit(-24.f, 18.f, (-22 - d) * slope * cm); // quiet tails are lifted less, so silence stays silent
                        float& g = kGain[b]; g += (raw < g ? .02f : .0012f) * ((raw > 0 ? raw * jlimit(0.f, 1.f, (d + 64) / 24) : raw) - g); worst = jmin(worst, g);
                        for (int c = 0; c < 2; ++c) y[c] += band[b][c] * lin(g);
                    }
                } else {
                    const float lev = jmax(std::abs(in[0]), std::abs(in[1])); float& e = kEnv[0]; e += (lev > e ? ak : rk) * (lev - e);
                    const float over = db(e) - thr, knee = type == 1 ? 12.f : 2.f, k2 = over <= -knee * .5f ? 0.f : over >= knee * .5f ? over : (over + knee * .5f) * (over + knee * .5f) / (2 * knee), g = -k2 * slope; worst = jmin(worst, g);
                    for (int c = 0; c < 2; ++c) { y[c] = in[c] * lin(g) * compS; if (type == 1) y[c] = std::tanh(y[c] * 1.1f) / 1.1f; }
                }
                L[i] = in[0] + km * (y[0] - in[0]); R[i] = in[1] + km * (y[1] - in[1]);
            }
            reduction = worst;
        }
        if (which == 7) {
            const float lo = Decibels::decibelsToGain(fx(EQLO)) - 1, hi = Decibels::decibelsToGain(fx(EQHI)) - 1, md = Decibels::decibelsToGain(fx(EQMID)) - 1, wide = fx(SWIDTH), lc = pole(250), hc = pole(4000);
            if (lo == 0 && hi == 0 && md == 0 && wide == 1 && std::abs(loS) + std::abs(hiS) + std::abs(midS) + std::abs(wideS - 1) < 1.0e-4f) return;
            bellF.setCutoffFrequency(jlimit(40.f, sr * .45f, fx(EQMF)));
            for (int i = 0; i < num; ++i) {
                float y[2]; loS += .002f * (lo - loS); hiS += .002f * (hi - hiS); midS += .002f * (md - midS); wideS += .002f * (wide - wideS);
                for (int c = 0; c < 2; ++c) { const float x = (c ? R : L)[i]; eqL[c] += lc * (x - eqL[c]); eqH[c] += hc * (x - eqH[c]); y[c] = x + loS * eqL[c] + hiS * (x - eqH[c]) + midS * bellF.processSample(c, x) / .9f; }
                const float mid = (y[0] + y[1]) * .5f, side = (y[0] - y[1]) * .5f * wideS; L[i] = mid + side; R[i] = mid - side;
            }
        }
    }
    float gainS = -1, compS = 1, mixS = 0, verbS = 0, loS = 0, hiS = 0, wideS = 1;
    Verb verb; BandCut delayCut, verbCut; Diffuser echoDiff[2][3]; double wow = 0; int revPos = 0;
    float echo(int c, float back) const {
        const int n = delay.getNumSamples(); float p = writePos - jlimit(1.f, n - 2.f, back); if (p < 0) p += n;
        const int i = (int) p % n; const float f = p - std::floor(p); return delay.getSample(c, i) * (1 - f) + delay.getSample(c, (i + 1) % n) * f;
    }
    int uiWidth = 0, uiLines = -1; // lines: 0 always, 1 when hovering, 2 off
    float tone[2] {}, damp[2] {}, eqL[2] {}, eqH[2] {}; std::atomic<float> compIn { -60 };
    AudioProcessorValueTreeState state; Shared s; SpectralEngine engine { s }; SpectralEngine::Note idle[4]; PolySynth synth { s }; Env shared[3]; int phrase = 0; Reverb reverb;
    SortedSet<int> held; int arpNote = -1, arpPos = 0, arpStep = 0, arpMode = 0;
    void arpeggiate(MidiBuffer& midi, int num) {
        const int mode = (int) s.gv(AMODE);
        MidiBuffer out;
        for (const auto meta : midi) {
            const auto msg = meta.getMessage();
            if (msg.isNoteOn()) held.add(msg.getNoteNumber());
            else if (msg.isNoteOff()) held.removeValue(msg.getNoteNumber());
            else { if (msg.isAllNotesOff()) held.clear(); out.addEvent(msg, meta.samplePosition); }
        }
        if (mode != arpMode) { synth.allNotesOff(0, true); arpMode = mode; arpNote = -1; arpPos = arpStep = 0; }
        if (mode == 0) return;
        const int len = jmax(1, int(getSampleRate() / s.rateHz((int) s.gv(ASYNC), s.gv(ARATE))));
        for (int i = 0; i < num; ++i) {
            if (arpNote >= 0 && (held.isEmpty() || arpPos >= int(len * s.gv(AGATE)))) { out.addEvent(MidiMessage::noteOff(1, arpNote), i); arpNote = -1; }
            if (held.isEmpty()) { arpPos = arpStep = 0; continue; }
            if (arpPos == 0) {
                const int size = held.size(), count = size * (int) s.gv(AOCT), cycle = mode == 3 ? jmax(1, 2 * count - 2) : count;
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
    AudioBuffer<float> delay; int writePos = 0; float gPh[LFOS] {}, gHeld[LFOS] {}; Random rng; MidiKeyboardState keys;
    Crimson() : AudioProcessor(FXONLY ? BusesProperties().withInput("In", AudioChannelSet::stereo(), true).withOutput("Out", AudioChannelSet::stereo(), true) : BusesProperties().withOutput("Out", AudioChannelSet::stereo(), true)),
                state(*this, nullptr, "STATE", layout()) {
        for (auto& d : defs()) { s.p.push_back(state.getRawParameterValue(d.id)); s.param.push_back(state.getParameter(d.id)); }
        if (! FXONLY) for (int i = 0; i < 16; ++i) synth.addVoice(new Voice(s, engine));
        synth.addSound(new Sound()); builtIn(0); loadDrawn(); loadHarm();
        for (int i = 0; i < LFOS; ++i) bake(i, getCurve(i));
    }
    // ---- shapes: kept as points from 0 to 1 across and -1 to 1 up, like the LFO curves ----
    std::map<int, std::vector<Node>> shapes;
    static std::vector<Node> straight() { return { { 0, -1, 0 }, { 1, 1, 0 } }; }
    std::vector<Node> getShape(int i) const { const auto it = shapes.find(i); return it == shapes.end() ? straight() : it->second; }
    void bakeShape(int i) {
        const auto it = shapes.find(i); if (it == shapes.end()) { s.shaped[i] = false; return; }
        for (int k = 0; k <= Shared::SHAPE; ++k) s.shapeOf[i][k] = (curveAt(it->second, k / (float) Shared::SHAPE) + 1) * .5f;
        s.shaped[i] = true;
    }
    void setShape(int i, const std::vector<Node>& n) {
        const bool plain = n.size() == 2 && std::abs(n[0].c) < .01f && n[0].y < -.999f && n[1].y > .999f;
        if (plain) shapes.erase(i); else shapes[i] = n; bakeShape(i);
        String text; for (auto& e : shapes) { text << e.first % NUM; if (e.first >= NUM) text << "@" << e.first / NUM; text << ":"; for (auto& p : e.second) text << p.x << "," << p.y << "," << p.c << ";"; text << "|"; }
        state.state.setProperty("shapes", text, nullptr);
    }
    void loadShapes() {
        shapes.clear(); for (auto& x : s.shaped) x = false;
        for (auto& item : StringArray::fromTokens(state.state.getProperty("shapes").toString(), "|", "")) {
            const int slot = item.upToFirstOccurrenceOf(":", false, false).fromFirstOccurrenceOf("@", false, false).getIntValue(), i = item.getIntValue() + jlimit(0, SLOTS - 1, slot) * NUM; std::vector<Node> n; if (! item.containsChar(':') || item.getIntValue() < 0 || item.getIntValue() >= NUM) continue;
            for (auto& point : StringArray::fromTokens(item.fromFirstOccurrenceOf(":", false, false), ";", "")) { auto v = StringArray::fromTokens(point, ",", ""); if (v.size() == 3) n.push_back({ v[0].getFloatValue(), v[1].getFloatValue(), v[2].getFloatValue() }); }
            if (n.size() >= 2) { shapes[i] = n; bakeShape(i); }
        }
    }
    // connects another source to a control and returns its route, or -1 when all four slots are taken
    int addRoute(int i, int source, float amount = .5f) {
        int spare = -1;
        for (int r = i; r < ROUTES; r += NUM) { if (s.src[r].load() == source) return r; if (spare < 0 && s.src[r].load() == 0) spare = r; }
        if (spare >= 0) { setRoute(spare, source, amount); setPolarity(spare, false); }
        return spare;
    }
    void clearRoutes(int i) { for (int r = i; r < ROUTES; r += NUM) setRoute(r, 0, 0); }
    void setRoute(int i, int source, float amount) {
        if (source == 0 && shapes.count(i) > 0) setShape(i, straight());
        if (s.src[i].load() != source) s.flip[i] = false;
        s.depth[i] = amount; s.src[i] = source;
        String text;
        for (int k = 0; k < ROUTES; ++k) if (s.src[k] > 0) text << k % NUM << "," << s.src[k].load() << "," << s.depth[k].load() << "," << (s.flip[k].load() ? 1 : 0) << "," << k / NUM << ";";
        state.state.setProperty("routes", text, nullptr);
    }
    void setPolarity(int i, bool bipolar) {
        s.flip[i] = Shared::nativeBipolar(s.src[i].load()) != bipolar;
        setRoute(i, s.src[i].load(), s.depth[i].load());
    }
    void loadRoutes() {
        loadShapes();
        for (auto& x : s.src) x = 0;
        for (auto& item : StringArray::fromTokens(state.state.getProperty("routes").toString(), ";", "")) {
            auto t = StringArray::fromTokens(item, ",", "");
            if (t.size() < 3 || t[0].getIntValue() < 0 || t[0].getIntValue() >= NUM) continue; const int k = t[0].getIntValue() + jlimit(0, SLOTS - 1, t[4].getIntValue()) * NUM; // older sounds have no slot number, which means the first
            { s.flip[k] = t.size() > 3 && t[3].getIntValue() == 1; s.depth[k] = t[2].getFloatValue(); s.src[k] = t[1].getIntValue(); }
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
    std::atomic<float> ring[4096] {}; std::atomic<int> ringPos { 0 };
    void loadDrawn() {
        for (int k = 0; k < 3; ++k) for (int j = 0; j < 2; ++j) {
            auto v = StringArray::fromTokens(state.state.getProperty((j ? "drawnB" : "drawn") + String(k)).toString(), ",", ""); v.removeEmptyStrings();
            for (int i = 0; i < BANDS; ++i) {
                float h = i < 24 ? .8f : jmax(0.f, .8f - (i - 23) * .07f);
                if (v.size() == BANDS) h = v[i].getFloatValue();
                else if (v.size() == 24) { const float at = jlimit(0.f, 22.999f, std::log2(bandHz(i) / 30) / .4f); const int n = (int) at; h = v[n].getFloatValue() + (at - n) * (v[n + 1].getFloatValue() - v[n].getFloatValue()); }
                else if (j == 1) h = s.drawn[k][0][i]; // no second shape yet: same as the first, so Reso changes nothing
                s.drawn[k][j][i] = jlimit(0.f, 1.f, h);
            }
            Multi::solve(s.drawn[k][j], s.solved[k][j]);
        }
    }
    bool hasShapeB(int k) const { return state.state.hasProperty("drawnB" + String(k)); }
    void saveDrawn(int k, int j = 0) {
        if (j == 0 && ! hasShapeB(k)) for (int i = 0; i < BANDS; ++i) s.drawn[k][1][i] = s.drawn[k][0][i].load();
        for (int n = 0; n < 2; ++n) Multi::solve(s.drawn[k][n], s.solved[k][n]);
        String t; for (auto& x : s.drawn[k][j]) t << x.load() << ","; state.state.setProperty((j ? "drawnB" : "drawn") + String(k), t, nullptr);
    }
    void loadHarm() {
        for (int o = 0; o < 4; ++o) {
            auto v = StringArray::fromTokens(state.state.getProperty(slot("harm", o)).toString(), ",", "");
            for (int i = 0; i < 32; ++i) s.harm[o][i] = i < v.size() && v[i].isNotEmpty() ? v[i].getFloatValue() : .8f;
            ++s.harmVer[o];
        }
    }
    void saveHarm(int o) { String t; for (auto& x : s.harm[o]) t << x.load() << ","; state.state.setProperty(slot("harm", o), t, nullptr); }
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
        const double sr = in->sampleRate; const int len = (int) std::min<int64>(in->lengthInSamples, int64(sr * 30));
        auto b = std::make_shared<AudioBuffer<float>>(1, len); in->read(b.get(), 0, len, 0, true, false);
        auto at = [&](int i) { return i >= 0 && i < len ? b->getSample(0, i) : 0.f; };
        // find the pitch, or assume middle C when there isn't a clear one
        float root = 261.63f, best = .8f; const int mid = jmax(0, len / 3 - 2048);
        for (int lag = int(sr / 1000); lag < int(sr / 50); ++lag) {
            float xy = 0, xx = 1.0e-6f, yy = 1.0e-6f;
            for (int i = 0; i < 3000; i += 2) { const float x = at(mid + i), y = at(mid + i + lag); xy += x * y; xx += x * x; yy += y * y; }
            const float c = xy / std::sqrt(xx * yy); if (c > best + .02f) { best = c; root = float(sr / lag); }
        }
        useClip(o, b, sr, root);
        state.state.setProperty(slot("clip", o), file.getFullPathName(), nullptr);
    }
    void useClip(int o, std::shared_ptr<AudioBuffer<float>> b, double sr, float root) {
        auto t = std::make_shared<const SpecClip>(*b, sr, root); std::shared_ptr<const AudioBuffer<float>> nb = b; // the old ones are freed after the lock, not by the audio thread
        { const ScopedLock lock(getCallbackLock()); s.clip[o].swap(nb); s.clipSpec[o].swap(t); s.clipSr[o] = sr; s.clipRoot[o] = root; }
    }
    void loadClipPath(int o, const String& path) { if (path.startsWith("builtin:")) loadBuiltin(o, path.fromFirstOccurrenceOf(":", false, false).getIntValue()); else if (path.isNotEmpty()) loadClip(o, File(path)); }
    // ---- samples that come with Crimson, worked out when you pick one ----
    static const StringArray& builtins() { static const StringArray n { "Talking Voice", "Drum Loop", "Metal Bell", "Glass Choir", "Growl", "Riser", "Plucked Strings" }; return n; }
    void loadBuiltin(int o, int which) {
        which = jlimit(0, builtins().size() - 1, which); const double sr = 44100; const float secs[7] = { 3.2f, 2, 3, 4, 2, 4, 2 }, roots[7] = { 130.81f, 261.63f, 261.63f, 261.63f, 65.41f, 261.63f, 261.63f }; const int len = int(secs[which] * sr);
        auto b = std::make_shared<AudioBuffer<float>>(1, len); b->clear(); float* out = b->getWritePointer(0); Random r(11 + which); const float tau = MathConstants<float>::twoPi;
        static const float vowels[5][3] = { { 300, 870, 2240 }, { 500, 900, 2450 }, { 760, 1220, 2600 }, { 530, 1840, 2480 }, { 280, 2250, 2950 } };
        const auto voiced = [&](float root, float detune, float gain, const std::vector<int>& said, float vibrato) { // harmonics whose loudness follows a mouth
            for (int h = 1; h * root < 7000; ++h) { double ph = r.nextFloat(); float amp = 0; for (int i = 0; i < len; ++i) {
                if (i % 64 == 0) { const float t = i / (float) len * (said.size() - 1), e = jlimit(0.f, 1.f, (t - std::floor(t) - .5f) * 3 + .5f); const auto& a = vowels[said[(size_t) t]]; const auto& z = vowels[said[jmin(said.size() - 1, (size_t) t + 1)]]; amp = .01f; for (int k = 0; k < 3; ++k) { const float d = std::log2(h * root / (a[k] * std::pow(z[k] / a[k], e))) * 4.5f; amp += (k == 0 ? 1.f : k == 1 ? .6f : .35f) * std::exp(-d * d); } amp *= gain / std::sqrt((float) h); }
                out[i] += amp * std::sin(tau * (float) ph); ph += h * root * detune * (1 + vibrato * std::sin(i * 5.2f * tau / 44100)) / sr; if (ph >= 1) ph -= 1; } }
        };
        const auto hit = [&](float at, float from, float to, float fall, float decay, float gain, float noise, float bright) { float ph = 0, low = 0; const int start = int(at * sr); for (int i = start; i < jmin(len, start + int(decay * 6 * sr)); ++i) { const float t = float((i - start) / sr), e = std::exp(-t / decay) * jmin(1.f, t * 2000); ph += float((to + (from - to) * std::exp(-t / fall)) / sr); const float n = r.nextFloat() * 2 - 1; low += bright * (n - low); out[i] += gain * e * (std::sin(tau * ph) * (1 - noise) + (n - low) * noise); } };
        if (which == 0) { voiced(130.81f, 1, .5f, { 2, 4, 1, 0, 3, 4, 2, 0 }, .006f); for (int i = 0; i < len; ++i) { const float t = std::fmod(i / (float) len * 7, 1.f); out[i] = out[i] * jlimit(0.f, 1.f, jmin(t * 9, (1 - t) * 6)) + (t < .07f ? (r.nextFloat() - .5f) * .12f * (1 - t / .07f) : 0.f); } }
        if (which == 1) for (int i = 0; i < 16; ++i) { const float at = i * .125f; if (i == 0 || i == 6 || i == 8 || i == 11) hit(at, 190, 46, .035f, .13f, .9f, .02f, .5f); if (i == 4 || i == 12) { hit(at, 260, 175, .02f, .07f, .5f, .2f, .3f); hit(at, 200, 200, .02f, .09f, .6f, 1, .25f); } hit(at, 200, 200, .02f, i % 4 == 2 ? .07f : .018f, i % 2 ? .16f : .28f, 1, .85f); }
        if (which == 2) { const float ratio[11] = { .5f, 1, 1.19f, 1.56f, 2, 2.51f, 2.66f, 3.01f, 4.1f, 5.43f, 6.8f }; for (int k = 0; k < 11; ++k) { const float f = 261.63f * ratio[k], d = 1.5f / std::sqrt(ratio[k]), a = .3f / (1 + k * .35f); for (int i = 0; i < len; ++i) { const float t = float(i / sr); out[i] += a * std::exp(-t / d) * jmin(1.f, t * 900) * std::sin(tau * std::fmod(f * t, 1.f)); } } }
        if (which == 3) { for (float d : { .995f, 1.f, 1.006f }) voiced(261.63f, d, .22f, { 0, 1, 2, 1, 4, 3, 0 }, .004f); for (int i = 0; i < len; ++i) out[i] += .1f * std::sin(tau * std::fmod(1046.5f * i / 44100.f, 1.f)) * (.5f + .5f * std::sin(i * tau / 30000)); }
        if (which == 4) for (int i = 0; i < len; ++i) { const float t = float(i / sr), p = std::fmod(65.41f * t, 1.f) * tau, w = .5f - .5f * std::cos(tau * t * 2), m = std::sin(p * 2 + 6 * w * std::sin(p)); out[i] = .6f * std::tanh(2.5f * std::sin(p + (1 + 5 * w) * m)) * (.65f + .35f * std::sin(tau * t * 8)); }
        if (which == 5) { float ph[5] {}, low = 0; for (int i = 0; i < len; ++i) { const float t = i / (float) len, n = r.nextFloat() * 2 - 1; low += (.02f + .7f * t * t) * (n - low); float y = low * .5f; for (int k = 0; k < 5; ++k) { ph[k] += float(130.8f * (1 + k * .502f) * std::exp2(t * 3) / sr); ph[k] -= std::floor(ph[k]); y += .11f * (ph[k] * 2 - 1); } out[i] = y * (.15f + .85f * t); } }
        if (which == 6) { const float notes[8] = { 261.63f, 311.13f, 392, 523.25f, 466.16f, 392, 311.13f, 392 }; for (int k = 0; k < 8; ++k) { const int start = k * len / 8, n = roundToInt(sr / notes[k]); std::vector<float> ks((size_t) n); for (auto& x : ks) x = r.nextFloat() * 2 - 1; for (int i = 0; i < len / 3 && start + i < len; ++i) { auto& x = ks[(size_t) (i % n)]; const float y = x; x = .497f * (x + ks[(size_t) ((i + 1) % n)]); out[start + i] += y * .4f; } } }
        const int edge = 200; for (int i = 0; i < edge; ++i) out[len - 1 - i] *= i / (float) edge;
        useClip(o, b, sr, roots[which]); state.state.setProperty(slot("clip", o), "builtin:" + String(which), nullptr);
    }
    String clipName(int o) const { const String p = state.state.getProperty(slot("clip", o)).toString(); return p.startsWith("builtin:") ? builtins()[p.fromFirstOccurrenceOf(":", false, false).getIntValue()] : p.isEmpty() ? String() : File(p).getFileNameWithoutExtension(); }
    // the first sample plays by itself at the speed it was recorded; after that, swapping samples keeps your settings
    void playSpectral(int o) { const auto set = [&](int i, float v) { auto* q = s.param[(size_t) i]; q->setValueNotifyingHost(q->convertTo0to1(v)); }; if ((o == 3 || s.kind(o) == 1) && (int) s.v(oscBase(o)) == 25) return; set(oscBase(o), 25); set(oscBase(o) + 2, 0); set(oscBase(o) + 3, 0); set(SA2 + o, 0); set(SSC + o, .5f); set(SST + o, 0); set(SEN + o, 1); if (o < 3) set(TYPE + o, 1); }
    static File presetRoot() { auto f = File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("Crimson").getChildFile(FXONLY ? "FX Presets" : "Presets"); f.createDirectory(); return f; }
    String presetPath() const { return state.state.getProperty("preset").toString(); }
    bool savePreset(const File& file) {
        file.getParentDirectory().createDirectory(); state.state.setProperty("preset", file.getFullPathName(), nullptr);
        auto x = state.copyState().createXml(); return x != nullptr && x->writeTo(file);
    }
    bool openPreset(const File& file) {
        auto x = XmlDocument::parse(file); if (x == nullptr || ! x->hasTagName(state.state.getType().toString())) return false;
        apply(*x); state.state.setProperty("preset", file.getFullPathName(), nullptr); return true;
    }
    void initPatch() {
        clearSoon = true; // tails from the old sound don't carry over
        for (auto* q : s.param) q->setValueNotifyingHost(q->getDefaultValue());
        auto set = [this](int i, float v) { auto* q = s.param[(size_t) i]; q->setValueNotifyingHost(q->convertTo0to1(v)); };
        set(OSC + 5, 1); set(CUT, 20000); set(RES, 0); set(FENV, 0); set(VERB, 0);
        for (auto& x : s.src) x = 0;
        for (auto id : { "shapes", "preset", "chain", "routes", "drawn0", "drawn1", "drawn2", "drawnB0", "drawnB1", "drawnB2", "userA", "userB", "userC", "userD", "clipA", "clipB", "clipC", "clipD", "harmA", "harmB", "harmC", "harmD", "editA", "editB", "editC", "editD", "sample", "curve0", "curve1", "curve2", "curve3", "curve4", "curve5" })
            state.state.removeProperty(id, nullptr);
        for (int i = 0; i < LFOS; ++i) bake(i, getCurve(i));
        loadShapes(); loadChain(); loadHarm(); loadDrawn();
        const ScopedLock lock(getCallbackLock());
        for (auto& t : s.user) t = nullptr;
        s.sample = nullptr;
        for (int o = 0; o < 4; ++o) { s.clip[o] = nullptr; s.clipSpec[o] = nullptr; }
    }
    void loadSample(const File& file) {
        AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> in(fm.createReaderFor(file));
        if (in == nullptr || in->lengthInSamples < 2) return;
        const int len = (int) std::min<int64>(in->lengthInSamples, 30 * (int64) in->sampleRate);
        auto b = std::make_shared<AudioBuffer<float>>(1, len); in->read(b.get(), 0, len, 0, true, false);
        { const ScopedLock lock(getCallbackLock()); s.sample = b; s.sampleSr = in->sampleRate; }
        state.state.setProperty("sample", file.getFullPathName(), nullptr);
    }
    static File library() { auto f = File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("Crimson").getChildFile("Wavetables"); f.createDirectory(); return f; }
    // how many samples make one frame: from the file's own label, its name, or by listening for the repeat
    static int frameSize(const File& file, const float* x, int len, bool* sure = nullptr) {
        if (sure != nullptr) *sure = true;
        FileInputStream in(file); MemoryBlock head; if (in.openedOk()) { in.readIntoMemoryBlock(head, 8192); const int64 rest = in.getTotalLength() - 8192; if (rest > 8192) { in.setPosition(rest); in.readIntoMemoryBlock(head, 8192); } }
        const auto* bytes = static_cast<const char*>(head.getData());
        for (size_t i = 0; i + 16 < head.getSize(); ++i) if (std::memcmp(bytes + i, "clm ", 4) == 0) {
            const int n = String::fromUTF8(bytes + i + 8, 8).upToFirstOccurrenceOf(" ", false, false).retainCharacters("0123456789").getIntValue(); if (n >= 64 && n <= 8192 && n <= len) return n;
        }
        static const int sizes[] = { 256, 512, 600, 1024, 2048 };
        const String name = file.getFileNameWithoutExtension().toLowerCase();
        for (int n : sizes) for (auto* tag : { "wt", "frame", "size", "len" }) if (len >= n && (name.contains(tag + String(n)) || name.contains(tag + String("_") + String(n)) || name.contains(tag + String("-") + String(n)))) return n;
        double step = 1.0e-9; for (int i = 1; i < len; ++i) step += std::abs(x[i] - x[i - 1]); step /= len;
        double best = .4; int bestSize = jmin(len, 2048);
        for (int n : sizes) {
            const int frames = len / n; if (frames < 2 || len % n > n / 4) continue;
            double xy = 0, xx = 1.0e-9, yy = 1.0e-9, gap = 0; const int skip = jmax(1, frames / 48); int used = 0;
            for (int f = 0; f < frames; f += skip, ++used) {
                const float* a = x + f * n; if (f + 1 < frames) for (int i = 0; i < n; ++i) { xy += a[i] * a[i + n]; xx += a[i] * a[i]; yy += a[i + n] * a[i + n]; }
                const float into = a[1] - a[0], outOf = a[n - 1] - a[n - 2]; gap += std::abs(a[0] - a[n - 1] - (into + outOf) * .5f) + std::abs(into - outOf); // does the frame join up with itself?
            }
            const double match = xy / std::sqrt(xx * yy);
            if (match > .8 || gap / used < step * .7) { if (sure != nullptr && n != 2048) *sure = false; return n; }
            if (match > best + .05) { best = match; bestSize = n; }
        }
        if (sure != nullptr) *sure = false;
        if (len >= 8192 && len % 2048 == 0) return 2048;
        return bestSize; // nothing certain: the closest repeat, or the usual 2048
    }
    static std::shared_ptr<const Table> readTable(const File& file) {
        AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> in(fm.createReaderFor(file));
        if (in == nullptr || in->lengthInSamples < 2) return nullptr;
        const int len = (int) std::min<int64>(in->lengthInSamples, 256 * Table::N);
        AudioBuffer<float> b(1, len); in->read(&b, 0, len, 0, true, false); const float* x = b.getReadPointer(0);
        const int size = frameSize(file, x, len), frames = jlimit(1, 256, len / size), N = Table::N; std::vector<float> raw((size_t) (frames * N));
        for (int f = 0; f < frames; ++f) for (int i = 0; i < N; ++i) {
            if (size == N) { raw[(size_t) (f * N + i)] = x[f * N + i]; continue; }
            const double p = double(i) * size / N; const int k = (int) p; const float m = float(p - k); // smooth resize that wraps around the frame
            auto at = [&](int j) { return x[f * size + (j + size) % size]; };
            const float a = at(k - 1), c = at(k), d = at(k + 1), e = at(k + 2);
            raw[(size_t) (f * N + i)] = c + .5f * m * (d - a + m * (2 * a - 5 * c + 4 * d - e + m * (3 * (c - d) + e - a)));
        }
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
        limiter.prepare(sr); if (FXONLY) { for (auto& j : joint) { j.rest(); j.fresh = false; } outJoint.rest(); outJoint.fresh = false; gainS = wetS = -1; roof = .94f; heard = 0; } colour.prepare(sr); widener.prepare(sr); for (auto& e : shared) e.setSampleRate(sr); setLatencySamples(SafetyLimiter::N - 1); chorus.prepare(sr); flanger.prepare(sr); bellF.prepare({ sr, (uint32) jmax(1, block), 2 }); bellF.setType(dsp::StateVariableTPTFilterType::bandpass); bellF.setResonance(.9f); dryBuf.setSize(2, jmax(1, block)); wetBuf.setSize(2, jmax(1, block)); restFor = 0;
        for (int i = 0; i < synth.getNumVoices(); ++i) static_cast<Voice*>(synth.getVoice(i))->prepare(sr);
        delay.setSize(2, int(sr * 2)); delay.clear(); writePos = 0; verb.prepare(sr);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 3; ++i) echoDiff[c][i].size(sr * (7.1 + i * 6.3 + c * 1.7) / 1000);
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override { const auto in = b.getMainInputChannelSet(); return b.getMainOutputChannelSet() == AudioChannelSet::stereo() && (! FXONLY || in == AudioChannelSet::stereo() || in == AudioChannelSet::mono()); }
    AudioBuffer<float> dryIn; double hostBeat = -1; float heard = 0, wetS = -1, roof = .94f; // hostBeat: where the song is, or -1 when it is stopped
    void processBlock(AudioBuffer<float>& buf, MidiBuffer& midi) override {
        if (! FXONLY) { run(buf, midi); return; }
        if (getTotalNumInputChannels() == 1) buf.copyFrom(1, 0, buf, 0, 0, buf.getNumSamples());
        double beat = -1; if (auto* head = getPlayHead()) if (auto info = head->getPosition()) if (info->getIsPlaying()) if (auto q = info->getPpqPosition()) beat = *q;
        for (int at = 0, n = buf.getNumSamples(); at < n; ) { // short pieces keep LFO movement smooth however long the host's blocks are
            const int k = jmin(64, n - at); float* part[2] = { buf.getWritePointer(0) + at, buf.getWritePointer(1) + at }; AudioBuffer<float> piece(part, 2, k); hostBeat = beat < 0 ? -1 : beat + at / getSampleRate() * s.bpm / 60; run(piece, midi); at += k;
        }
    }
    void run(AudioBuffer<float>& buf, MidiBuffer& midi) {
        ScopedNoDenormals nd; if (! FXONLY) buf.clear();
        keys.processNextMidiBuffer(midi, 0, buf.getNumSamples(), true);
        if (auto* head = getPlayHead()) if (auto info = head->getPosition()) if (auto t = info->getBpm()) s.bpm = (float) *t;
                if (clearSoon.exchange(false)) clearEffects();
        s.refresh(); float incoming = 0; if (FXONLY) { incoming = buf.getMagnitude(0, buf.getNumSamples()); if (! (incoming < 1000.f)) { buf.clear(); incoming = 0; } dryIn.makeCopyOf(buf, true); } else { synth.update(); arpeggiate(midi, buf.getNumSamples()); }
        { bool found = false; Voice* any = nullptr; for (int i = 0; i < synth.getNumVoices(); ++i) { auto* x = static_cast<Voice*>(synth.getVoice(i)); if (x->isVoiceActive()) { any = x; found = found || x == s.newest; } } if (! found && any != nullptr) s.newest = any; }
        if (! FXONLY) synth.renderNextBlock(buf, midi, 0, buf.getNumSamples());
        
        float* lv = s.live; bool playing = false;
        for (int i = 0; i < synth.getNumVoices(); ++i) playing = playing || synth.getVoice(i)->isVoiceActive();
        if (FXONLY) { playing = incoming > 1.0e-5f; const float secs = float(buf.getNumSamples() / getSampleRate()); heard += (jmin(1.f, incoming) - heard) * (1 - std::exp(-secs / (incoming > heard ? .006f : .14f))); lv[9] = heard; }
        // effects are shared by every note, so their envelopes start with a phrase and are never restarted by notes inside it
        if (phrase != s.noteStamp) { phrase = s.noteStamp; for (auto& e : shared) e.noteOn(); lv[9] = synth.phraseVel; lv[10] = (synth.phraseNote - 60) / 48.f; lv[11] = rng.nextFloat(); }
        if (synth.down.isEmpty()) for (auto& e : shared) e.noteOff();
        for (int k = 0; k < 3; ++k) {
            const int b = k == 0 ? ENV + 4 : E3 + (k - 1) * 4; auto& e = shared[k]; e.setParameters({ s.mv(b, lv), s.mv(b + 1, lv), s.mv(b + 2, lv), s.mv(b + 3, lv), s.v(CRV + 3 + k * 3), s.v(CRV + 4 + k * 3), s.v(CRV + 5 + k * 3) });
            for (int i = 0; i < buf.getNumSamples(); ++i) lv[k == 0 ? 8 : 11 + k] = e.getNextSample();
        }
        for (int k = 0; k < 4; ++k) lv[4 + k] = s.mv(MACRO + k, lv);
        for (int i = 0; i < LFOS; ++i) {
            const int o = lfoP(i), sh = (int) s.mv(o, lv);
            auto& ch = s.freeChaos[i]; if (sh > 5) ch.follow(sh, i);
            const float val = sh > 5 ? ch.value() : sh == 4 ? gHeld[i] : sh == 5 ? s.curve[i][jlimit(0, 255, int(gPh[i] * 256))].load() : shape(sh, gPh[i]);
            if (s.tracks(i)) { lv[lfoSource(i) - 1] = 0; if (! playing) { s.visLfo[i] = 0; s.visPh[i] = -1; } continue; } const float level = s.mv(o + 3, lv), hz = s.rateHz((int) s.mv(syncP(i), lv), s.mv(o + 2, lv)); lv[lfoSource(i) - 1] = val * level;
            const float move = float(hz * buf.getNumSamples() / getSampleRate()); if (sh > 5) ch.advance(move); if (! playing || FXONLY) s.visLfo[i] = val;
            gPh[i] += move;
            if (const int div = (int) s.mv(syncP(i), lv); FXONLY && hostBeat >= 0 && div > 0) { // tempo-synced LFOs follow the song, so they land the same every time it plays
                const double turns = (hostBeat + buf.getNumSamples() / getSampleRate() * s.bpm / 60) * hz * 60 / s.bpm; float now = float(turns - std::floor(turns)); if (now < gPh[i] - std::floor(gPh[i]) - .5f) now += 1; gPh[i] = now;
            }
            if (gPh[i] >= 1) { gPh[i] -= std::floor(gPh[i]); gHeld[i] = rng.nextFloat() * 2 - 1; }
            s.freePh[i] = gPh[i];
        }
        auto fx = [&](int i) { return s.fast(i, lv); };
        for (int k = 0; k < SRCS; ++k) s.visFx[k] = lv[k];
        if (! playing || FXONLY) {
            for (int k = 0; k < SRCS; ++k) s.visSrc[k] = lv[k];
            float c = 0; for (int i = 0; i < LFOS; ++i) { if ((int) s.v(lfoP(i) + 1) == 3) c += lv[lfoSource(i) - 1]; if (! s.tracks(i)) s.visPh[i] = gPh[i]; if (i < 4) s.visEnv[i] = 0; }
            s.visCut[0] = jlimit(20.f, 20000.f, fx(CUT) * std::pow(2.f, c * 4)); s.visRes[0] = fx(RES);
            s.visCut[1] = fx(F2CUT); s.visRes[1] = fx(F2RES); s.visCut[2] = fx(F3CUT); s.visRes[2] = fx(F3RES);
        }
        if (! playing && ! FXONLY) for (int o = 0; o < 4; ++o) {
            float p = fx(oscBase(o) + 2), w = fx(oscBase(o) + 3);
            for (int i = 0; i < LFOS; ++i) {
                const int dest = (int) s.v(lfoP(i) + 1), at = lfoSource(i) - 1;
                if (o < 2 && dest == 1 + o) p += lv[at];
                if (o < 2 && dest == 5 + o) w += lv[at];
            }
            p = jlimit(0.f, 1.f, p); w = jlimit(0.f, 1.f, w); if (s.kind(o) != 1) { s.visPos[o] = p; s.visWarp[o] = w; continue; }
            if (s.sampled(o)) { const float held = s.scrub[o]; s.visPos[o] = held >= 0 ? held : p; s.visWarp[o] = w; for (auto& x : s.bars[o]) x.store(x.load(std::memory_order_relaxed) * .85f, std::memory_order_relaxed); continue; }
            engine.update(idle[o], o, 0, p, w, fx, getSampleRate(), true); idle[o].age = jmin(idle[o].age + buf.getNumSamples(), 1 << 20);
        }
        // with no notes and every echo gone, the effects have nothing to do
        if (playing || hearing.load() != 0) restFor = 0;
        else if (restFor > int(3 * getSampleRate())) { buf.clear(); if (ringPos >= 0) { int at = ringPos.load(); for (int i = 0; i < buf.getNumSamples(); ++i) { ring[at].store(0, std::memory_order_relaxed); at = (at + 1) % 4096; } ringPos = at; } return; }
        const int num = buf.getNumSamples(); const uint32 off = bypass.load(); const uint64 wanted = chain.load(); dryBuf.setSize(2, num, false, false, true);
        if (wanted != playing_) { playing_ = wanted; for (auto& j : joint) j.fresh = true; outJoint.fresh = true; }
        for (int slot = 0; slot < FXS; ++slot) {
            const int which = (int) (playing_ >> (4 * slot)) & 15; const float want = (off >> which) & 1 ? 0.f : 1.f; if (want == 0 && onS[which] == 0) { joint[which].rest(); continue; }
            if (want != onS[which]) for (int c = 0; c < 2; ++c) dryBuf.copyFrom(c, 0, buf, c, 0, num);
            joint[which].run(buf);
            runEffect(which, buf, fx);
            if (want != onS[which]) { for (int c = 0; c < 2; ++c) { buf.applyGainRamp(c, 0, num, onS[which], want); buf.addFromWithRamp(c, 0, dryBuf.getReadPointer(c), num, 1 - onS[which], 1 - want); } onS[which] = want; }
        }
        outJoint.run(buf);
        if (FXONLY) { // the whole chain against the untouched sound
            const float wet = fx(WET); if (wetS < 0) wetS = wet; if (wet < .9999f || wetS < .9999f) { buf.applyGainRamp(0, num, wetS, wet); for (int c = 0; c < 2; ++c) buf.addFromWithRamp(c, 0, dryIn.getReadPointer(c), num, 1 - wetS, 1 - wet); } wetS = wet;
            roof = jmax(.94f, incoming, roof * (1 - num / float(getSampleRate()))); limiter.top = roof; // never louder than full scale, or than what came in
        }
        widener.run(buf.getWritePointer(0), buf.getWritePointer(1), num, (int) fx(SON) > 0 ? fx(SAMT) : 0.f);
        const float gainNow = FXONLY ? 4 * fx(GAIN) * fx(GAIN) : (s.noteGain() ? 1.f : fx(GAIN)) * 2.4f; if (gainS < 0) gainS = gainNow;
        buf.applyGainRamp(0, buf.getNumSamples(), gainS, gainNow); gainS = gainNow;
        feedTape(FXONLY && ! tape.after.load() ? dryIn : buf); addListen(buf);
        guard(buf, playing || hearing.load() != 0); limiter.run(buf);
        int at = ringPos.load(); const float* first = buf.getReadPointer(0); for (int i = 0; i < num; ++i) { ring[at].store(first[i], std::memory_order_relaxed); at = (at + 1) % 4096; } ringPos = at;
        restFor = buf.getMagnitude(0, num) < 3.0e-6f ? restFor + num : 0;
    }
    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const String getName() const override { return FXONLY ? "Crimson FX" : "Crimson"; }
    bool acceptsMidi() const override { return ! FXONLY; }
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
        state.replaceState(ValueTree::fromXml(x)); clearSoon = true;
        { const ScopedLock lock(getCallbackLock()); s.sample = nullptr; for (int o = 0; o < 4; ++o) { s.clip[o] = nullptr; s.clipSpec[o] = nullptr; s.user[o] = nullptr; } } // nothing left over from the last sound
        for (int i = 0; i < LFOS; ++i) bake(i, getCurve(i));
        loadRoutes(); loadDrawn(); loadChain();
        const String smpPath = state.state.getProperty("sample").toString();
        if (smpPath.isNotEmpty()) loadSample(File(smpPath));
        loadEdited();
        loadHarm();
        for (int o = 0; o < 4; ++o) { const String path = state.state.getProperty(slot("clip", o)).toString(); loadClipPath(o, path); }
        for (int o = 0; o < 4; ++o) {
            const String path = state.state.getProperty(slot("user", o)).toString();
            if (path.isNotEmpty()) loadTable(o, File(path));
        }
    }
};

// ---- the typeface: Inter, medium and semibold, cut down to the letters used here and with digits of equal width ----
/*
Copyright 2020 The Inter Project Authors (https://github.com/rsms/inter)

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is copied below, and is also available with a FAQ at:
https://scripts.sil.org/OFL


-----------------------------------------------------------
SIL OPEN FONT LICENSE Version 1.1 - 26 February 2007
-----------------------------------------------------------

PREAMBLE
The goals of the Open Font License (OFL) are to stimulate worldwide
development of collaborative font projects, to support the font creation
efforts of academic and linguistic communities, and to provide a free and
open framework in which fonts may be shared and improved in partnership
with others.

The OFL allows the licensed fonts to be used, studied, modified and
redistributed freely as long as they are not sold by themselves. The
fonts, including any derivative works, can be bundled, embedded, 
redistributed and/or sold with any software provided that any reserved
names are not used by derivative works. The fonts and derivatives,
however, cannot be released under any other type of license. The
requirement for fonts to remain under this license does not apply
to any document created using the fonts or their derivatives.

DEFINITIONS
"Font Software" refers to the set of files released by the Copyright
Holder(s) under this license and clearly marked as such. This may
include source files, build scripts and documentation.

"Reserved Font Name" refers to any names specified as such after the
copyright statement(s).

"Original Version" refers to the collection of Font Software components as
distributed by the Copyright Holder(s).

"Modified Version" refers to any derivative made by adding to, deleting,
or substituting -- in part or in whole -- any of the components of the
Original Version, by changing formats or by porting the Font Software to a
new environment.

"Author" refers to any designer, engineer, programmer, technical
writer or other person who contributed to the Font Software.

PERMISSION & CONDITIONS
Permission is hereby granted, free of charge, to any person obtaining
a copy of the Font Software, to use, study, copy, merge, embed, modify,
redistribute, and sell modified and unmodified copies of the Font
Software, subject to the following conditions:

1) Neither the Font Software nor any of its individual components,
in Original or Modified Versions, may be sold by itself.

2) Original or Modified Versions of the Font Software may be bundled,
redistributed and/or sold with any software, provided that each copy
contains the above copyright notice and this license. These can be
included either as stand-alone text files, human-readable headers or
in the appropriate machine-readable metadata fields within text or
binary files as long as those fields can be easily viewed by the user.

3) No Modified Version of the Font Software may use the Reserved Font
Name(s) unless explicit written permission is granted by the corresponding
Copyright Holder. This restriction only applies to the primary font name as
presented to the users.

4) The name(s) of the Copyright Holder(s) or the Author(s) of the Font
Software shall not be used to promote, endorse or advertise any
Modified Version, except to acknowledge the contribution(s) of the
Copyright Holder(s) and the Author(s) or with their explicit written
permission.

5) The Font Software, modified or unmodified, in part or in whole,
must be distributed entirely under this license, and must not be
distributed under any other license. The requirement for fonts to
remain under this license does not apply to any document created
using the Font Software.

TERMINATION
This license becomes null and void if any of the above conditions are
not met.

DISCLAIMER
THE FONT SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO ANY WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT
OF COPYRIGHT, PATENT, TRADEMARK, OR OTHER RIGHT. IN NO EVENT SHALL THE
COPYRIGHT HOLDER BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
INCLUDING ANY GENERAL, SPECIAL, INDIRECT, INCIDENTAL, OR CONSEQUENTIAL
DAMAGES, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
FROM, OUT OF THE USE OR INABILITY TO USE THE FONT SOFTWARE OR FROM
OTHER DEALINGS IN THE FONT SOFTWARE.
*/
static const char* const interMedium[] = {
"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AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/4AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/7sAAAAAAAAAAAAAAAD/gP+YAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/7sAAAAAAAAAAP+7AAD/Rv71AAAAAAAAAAD/rwAAAAAAAP+7AAAAAP+A/7sAAP+7/4wAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAP91AAAAAAAAAAAAAAAAAAAAAAAAAAAAAP9GAAAAAAAA/1oAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/8YAAP/1/28AAP/pAAAAAAAA/+n/7wAAAAAAAAAAAAD/8gAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAD/bwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA//YAAAAAAAAAAAAAAAAAAP/0AAAAAAAAAAD/6gAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAXQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAD/jP+YAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/84AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAFAAAAAAAAAAUAAAAAAAD/gAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgANAAEATAAAAE4AUQBMAFMAcgBQAHQAdgBwAI4AlgBzAJkAmgB8AJwAnQB+AKAArACAAK8AsACNALMAuQCPALwAwwCWAMUAxQCeANwA3ACfAAEAAQDcAAUABQAFAAUABQAFAAUABwASABkAGQAEAAcABwAHAAcABwArAB0AAAAAABgAAAAAABgACAAVABoAAAAAAAAABAAEAAQABAAEAAQABAAlAAQAFAARAA0ACAAIAAgACAAIACQAIgAXAAwADAAeAAIAAgACAAIAAgACAAIAJwABAAEAAQABAAAAAQABAAEAAQABAB8AHAACAAkAAAAmAAkACQAJAAAACQAWAAAAAgACAAIAAQABAAEAAQABAAEAAQABABwACgAOABIABgADAAMAPAADAAMAAwALACEAIAALAAsACwATAAAAAQA7ADEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAADUAOAAzADQAMwA0ADMANAAuAAAAAAA9ACMAAAAqAA8AAAAAABsAMAAsAC0ALQAwACwAKQApACkAKAAoAA8AAAAAADYANwAAAAAAEAAPAA8AGwAPABAADwAAAAAAMgAyADoALgAyAC8ALwAjAAAAOQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAQAAQABANwABQAFAAUABQAFAAUABQAFAAEABAAEAAEAAQABAAEAAQABAAEABAABAAEAFAABAAEAFAAhAAEAAQABAAEAAQAEAAQABAAEAAQABAAEAAEABAABABEADQAJAAkACQAJAAkAGQAdABIADAAMABYABwAHAAcABwAHAAcABwAHAAEAAQACAAIAAgACAAIAAgACAAIAIgACAAEADwAAAB4ADwAPAA8AAAAYAAEAAQADAAMAAwACAAIAAgACAAIAAgACAAMAAgADAAsAAQAGAAgACAA0AAgACAAIAAoAHAAaAAoACgAKABcAAQACADMAJwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAKwAuACkAKgApACoAKQAqAB8AAAAAADUAEwAAADIADgAAAAAAFQAmACMAJAAkACYAIwAgACAAIAAbABsADgAAAAAALAAtAAAAAAAQAA4ADgAVAA4AEAAOAA4AAAAoACgAMAAfACgAJQAlAC8AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAMQABAAAACgAmACgAAkRGTFQADmxhdG4AGAAEAAAAAP//AAAAAAAAAAAAAAAAAAEAAQAIAAMAAAAUAAMAAAAsAAJvcHN6ATgAAHdnaHQBAQABaXRhbAFAAAIABgASAB4AAQAAAAIBOQAOAAAAAQABAAABMwH0AAAAAwACAAIBQQAAAAAAAQAAAAA=", nullptr };
static const char* const interBold[] = {
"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AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAD/OwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAZAAAAAAAAAAAAAAAZ//EAGQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAJQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/4AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/7sAAAAAAAAAAAAAAAD/gP+YAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/7sAAAAAAAAAAP+7AAD/Rv71AAAAAAAAAAD/rwAAAAAAAP+7AAAAAP+A/7sAAP+7/4wAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAP91AAAAAAAAAAAAAAAAAAAAAAAAAAAAAP8rAAAAAAAA/0oAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/8YAAP/1/28AAP/pAAAAAAAA/+n/7wAAAAAAAAAAAAD/8gAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAD/bwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/+sAAAAAAAAAAAAAAAAAAP/yAAAAAAAAAAD/6AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAXQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAD/jP+YAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/84AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAKAAAAAAAAAAoAAAAAAAD/gAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgANAAEATAAAAE4AUQBMAFMAcgBQAHQAdgBwAI4AlgBzAJkAmgB8AJwAnQB+AKAArACAAK8AsACNALMAuQCPALwAwwCWAMUAxQCeANwA3ACfAAEAAQDcAAUABQAFAAUABQAFAAUABwASABkAGQAEAAcABwAHAAcABwArAB0AAAAAABgAAAAAABgACAAVABoAAAAAAAAABAAEAAQABAAEAAQABAAlAAQAFAARAA0ACAAIAAgACAAIACQAIgAXAAwADAAeAAIAAgACAAIAAgACAAIAJwABAAEAAQABAAAAAQABAAEAAQABAB8AHAACAAkAAAAmAAkACQAJAAAACQAWAAAAAgACAAIAAQABAAEAAQABAAEAAQABABwACgAOABIABgADAAMAPAADAAMAAwALACEAIAALAAsACwATAAAAAQA7ADEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAADUAOAAzADQAMwA0ADMANAAuAAAAAAA9ACMAAAAqAA8AAAAAABsAMAAsAC0ALQAwACwAKQApACkAKAAoAA8AAAAAADYANwAAAAAAEAAPAA8AGwAPABAADwAAAAAAMgAyADoALgAyAC8ALwAjAAAAOQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAQAAQABANwABQAFAAUABQAFAAUABQAFAAEABAAEAAEAAQABAAEAAQABAAEABAABAAEAFAABAAEAFAAhAAEAAQABAAEAAQAEAAQABAAEAAQABAAEAAEABAABABEADQAJAAkACQAJAAkAGQAdABIADAAMABYABwAHAAcABwAHAAcABwAHAAEAAQACAAIAAgACAAIAAgACAAIAIgACAAEADwAAAB4ADwAPAA8AAAAYAAEAAQADAAMAAwACAAIAAgACAAIAAgACAAMAAgADAAsAAQAGAAgACAA0AAgACAAIAAoAHAAaAAoACgAKABcAAQACADMAJwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAKwAuACkAKgApACoAKQAqAB8AAAAAADUAEwAAADIADgAAAAAAFQAmACMAJAAkACYAIwAgACAAIAAbABsADgAAAAAALAAtAAAAAAAQAA4ADgAVAA4AEAAOAA4AAAAoACgAMAAfACgAJQAlAC8AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAMQABAAAACgAmACgAAkRGTFQADmxhdG4AGAAEAAAAAP//AAAAAAAAAAAAAAAAAAEAAQAIAAMAAAAUAAMAAAAsAAJvcHN6ATgAAHdnaHQBAQABaXRhbAFAAAIABgASAB4AAQAAAAIBOQAOAAAAAQABAAABNAJYAAAAAwACAAIBQQAAAAAAAQAAAAA=", nullptr };
struct Faces { // loaded while any window is open
    Typeface::Ptr medium, bold; Faces() : medium(load(interMedium)), bold(load(interBold)) {}
    static Typeface::Ptr load(const char* const* parts) { String all; for (; *parts != nullptr; ++parts) all << *parts; MemoryOutputStream out; Base64::convertFromBase64(out, all); return Typeface::createSystemTypefaceFor(out.getData(), out.getDataSize()); }
};
static Font face(float size, bool bold = false) { SharedResourcePointer<Faces> f; if (auto t = bold ? f->bold : f->medium) return Font(FontOptions(t).withHeight(size)); return bold ? face(size, true) : Font(FontOptions(size)); } // falls back to the computer's own typeface

// ---- the look: flat surfaces, one accent colour, light or dark ----
// The names are roles: red = accent, cyan = accent for text and small marks, onRed = text on the accent, white = strongest text, ink = text, grey = quiet text,
// back = window, card = panels, paper = displays, field = buttons and dropdowns, pale = lines and empty tracks
static Colour red, white, paper, pale, ink, grey, card, cyan, onRed, wireRed, wireDeep, back, field;
struct Skin { const char* name; uint32 night, nightText, nightOn, day, dayText, dayOn; float hue, tone; };
static const std::array<Skin, 4>& skins() {
    static const std::array<Skin, 4> all { { { "Red", 0xfff0465a, 0xffff8794, 0xffffffff, 0xffd92b3c, 0xffb01a2c, 0xffffffff, .64f, .07f }, { "Blue", 0xff4f8ff7, 0xff93bbff, 0xff08111f, 0xff2a6be0, 0xff1b4fb0, 0xffffffff, .615f, .26f },
        { "Yellow", 0xfff4c04a, 0xffffd98a, 0xff1f1703, 0xffe3a400, 0xff8a5e00, 0xff241a00, .11f, .10f }, { "Green", 0xff3fc98b, 0xff86e3ba, 0xff05170f, 0xff158a59, 0xff0c6a43, 0xffffffff, .45f, .17f } } }; return all;
}
static int skinNow = 0; static bool dark = true;
static int lookNow() { return skinNow + (dark ? 0 : 16); }
static void setSkin(int i, bool night = dark) {
    skinNow = jlimit(0, (int) skins().size() - 1, i); dark = night; const auto& k = skins()[(size_t) skinNow];
    const auto tone = [&](float brightness, float amount = 1.f) { return Colour::fromHSV(k.hue, k.tone * amount, brightness, 1.f); };
    red = Colour(dark ? k.night : k.day); cyan = Colour(dark ? k.nightText : k.dayText); onRed = Colour(dark ? k.nightOn : k.dayOn); wireRed = red; wireDeep = cyan;
    if (dark) { back = tone(.075f); card = tone(.118f); paper = tone(.082f); field = tone(.18f); pale = tone(.255f); grey = tone(.6f, .6f); ink = tone(.84f, .25f); white = tone(.97f, .1f); }
    else { back = tone(.9f, .22f); card = tone(.985f, .06f); paper = tone(.945f, .16f); field = tone(.915f, .2f); pale = tone(.82f, .3f); grey = tone(.45f, .5f); ink = tone(.22f, .6f); white = tone(.1f, .7f); }
}
static const bool skinReady = (setSkin(0), true);
static void glow(Graphics& g, const Path& p, float w = 2) { g.setColour(red); g.strokePath(p, PathStrokeType(w, PathStrokeType::curved, PathStrokeType::rounded)); } // a display's main line
static void under(Graphics& g, Path p, float x0, float x1, float top, float base) {
    p.lineTo(x1, base); p.lineTo(x0, base); p.closeSubPath();
    g.setGradientFill(ColourGradient(red.withAlpha(.24f), 0, top, red.withAlpha(.04f), 0, base, false)); g.fillPath(p);
}
static void dot(Graphics& g, float x, float y, float r) { g.setColour(paper); g.fillEllipse(x - r - 1.5f, y - r - 1.5f, r * 2 + 3, r * 2 + 3); g.setColour(white); g.fillEllipse(x - r, y - r, r * 2, r * 2); }

static const Identifier hovId("hov"), posId("pos"), flashId("flash");
static float prop(const Component& c, const Identifier& id) { return (float) (double) c.getProperties().getWithDefault(id, 0.0); }
static void appear(Component& c) { Desktop::getInstance().getAnimator().fadeIn(&c, 170); }
template <class F> static void animate(Component& parent, F& mark) { // eases hover, knob position and drop flashes, and reports whatever moved
    for (auto* c : parent.getChildren()) {
        if (! c->isVisible()) continue;
        auto* slider = dynamic_cast<Slider*>(c);
        if (slider != nullptr || dynamic_cast<Button*>(c) != nullptr || dynamic_cast<ComboBox*>(c) != nullptr) {
            auto& pr = c->getProperties(); bool moved = false; const auto ease = [&](const Identifier& id, float now, float next) { if (next != now || ! pr.contains(id)) { pr.set(id, next); moved = true; } };
            const float h = prop(*c, hovId), target = c->isEnabled() && (c->isMouseOver(true) || c->isMouseButtonDown(true)) ? 1.f : 0.f, nh = std::abs(target - h) < .02f ? target : h + (target - h) * .3f;
            if (nh != h || (slider != nullptr && ! pr.contains(hovId))) { ease(hovId, h, nh); if (slider != nullptr) for (auto* child : slider->getChildren()) if (dynamic_cast<Label*>(child) != nullptr) child->setAlpha(.78f + .22f * nh); }
            const float f = prop(*c, flashId); if (f > 0) ease(flashId, f, f < .02f ? 0.f : f * .87f);
            if (slider != nullptr) {
                const float want = (float) slider->valueToProportionOfLength(slider->getValue()), now = prop(*c, posId);
                ease(posId, now, ! pr.contains(posId) || slider->isMouseButtonDown(true) || std::abs(want - now) < .002f ? want : now + (want - now) * .38f);
            }
            if (moved) mark(*c);
        }
        else animate(*c, mark);
    }
}

static const Identifier tabId("tab"); // buttons that switch between views are drawn as text with a line under the chosen one
static Colour lift(Colour c, float by) { return c.interpolatedWith(white, by); }
struct Flat : LookAndFeel_V4 {
    Flat() {
        setColour(Label::textColourId, grey); setColour(TextEditor::textColourId, ink); setColour(Label::textWhenEditingColourId, white); setColour(TextEditor::highlightColourId, red.withAlpha(.35f)); setColour(TextEditor::highlightedTextColourId, white); setColour(CaretComponent::caretColourId, red);
        setColour(Slider::textBoxTextColourId, ink); setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack); setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack); setColour(Slider::textBoxHighlightColourId, red.withAlpha(.35f));
        setColour(ComboBox::backgroundColourId, field); setColour(ComboBox::textColourId, ink); setColour(ComboBox::outlineColourId, pale); setColour(ComboBox::arrowColourId, grey);
        setColour(PopupMenu::backgroundColourId, field); setColour(PopupMenu::textColourId, ink); setColour(PopupMenu::headerTextColourId, grey); setColour(PopupMenu::highlightedBackgroundColourId, red); setColour(PopupMenu::highlightedTextColourId, onRed);
        setColour(TextButton::buttonColourId, field); setColour(TextButton::textColourOffId, ink);
    }
    void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& sl) override {
        if (sl.getProperties().contains(posId)) pos = prop(sl, posId);
        const float hv = prop(sl, hovId), r = jmin(w, h) * .5f - 5, cx = x + w * .5f, cy = y + h * .5f, a = a0 + pos * (a1 - a0), line = jlimit(2.6f, 5.f, r * .15f), in = r - line - jlimit(1.8f, 5.f, r * .12f);
        const float from = sl.getMinimum() < 0 && sl.getMaximum() > 0 ? a0 + (float) sl.valueToProportionOfLength(0) * (a1 - a0) : a0; // settings that go both ways start from their middle
        Path track, value; track.addCentredArc(cx, cy, r, r, 0, a0, a1, true); g.setColour(pale); g.strokePath(track, PathStrokeType(line, PathStrokeType::curved, PathStrokeType::rounded));
        if (std::abs(a - from) > .01f) { value.addCentredArc(cx, cy, r, r, 0, jmin(a, from), jmax(a, from), true); g.setColour(red); g.strokePath(value, PathStrokeType(line, PathStrokeType::curved, PathStrokeType::rounded)); }
        g.setColour(lift(field, .05f + hv * .1f)); g.fillEllipse(cx - in, cy - in, in * 2, in * 2);
        Path hand; hand.startNewSubPath(cx + std::sin(a) * in * .42f, cy - std::cos(a) * in * .42f); hand.lineTo(cx + std::sin(a) * (in - 1.5f), cy - std::cos(a) * (in - 1.5f)); g.setColour(white); g.strokePath(hand, PathStrokeType(jlimit(1.8f, 3.f, r * .1f), PathStrokeType::curved, PathStrokeType::rounded));
    }
    Label* createSliderTextBox(Slider& s) override { auto* l = LookAndFeel_V4::createSliderTextBox(s); l->setFont(face(11.5f)); l->setBorderSize({}); return l; }
    void drawComboBox(Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box) override {
        const float hv = prop(box, hovId); const auto r = Rectangle<float>((float) w, (float) h);
        g.setColour(lift(field, hv * .09f)); g.fillRoundedRectangle(r, 4); if (box.findColour(ComboBox::outlineColourId) == red) { g.setColour(red); g.drawRoundedRectangle(r.reduced(.6f), 4, 1.2f); }
        Path p; const float x = w - 11.f, y = h * .5f; p.startNewSubPath(x - 3, y - 1.5f); p.lineTo(x, y + 1.5f); p.lineTo(x + 3, y - 1.5f);
        g.setColour(grey.interpolatedWith(white, hv)); g.strokePath(p, PathStrokeType(1.4f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    void positionComboBoxText(ComboBox& box, Label& l) override { l.setBounds(4, 0, box.getWidth() - 22, box.getHeight()); l.setFont(getComboBoxFont(box)); l.setMinimumHorizontalScale(.82f); }
    Font getComboBoxFont(ComboBox&) override { return face(12); }
    Font getTextButtonFont(TextButton&, int h) override { return face(jmin(12.f, h * .64f)); }
    Font getPopupMenuFont() override { return face(13); }
    void drawPopupMenuBackground(Graphics& g, int w, int h) override { g.fillAll(field); g.setColour(pale); g.drawRect(0, 0, w, h, 1); }
    void drawPopupMenuSectionHeader(Graphics& g, const Rectangle<int>& r, const String& t) override { g.setColour(grey); g.setFont(face(11.5f, true)); g.drawFittedText(t, r.getX() + 12, r.getY(), r.getWidth() - 16, r.getHeight() - 2, Justification::bottomLeft, 1); }
    static TextLayout tipText(const String& t) { AttributedString a; a.setJustification(Justification::centredLeft); a.append(t, face(12.5f), ink); TextLayout l; l.createLayoutWithBalancedLineLengths(a, 300.f); return l; }
    Rectangle<int> getTooltipBounds(const String& t, juce::Point<int> p, Rectangle<int> area) override { const auto l = tipText(t); const int w = (int) std::ceil(l.getWidth()) + 20, h = (int) std::ceil(l.getHeight()) + 14; return Rectangle<int>(p.x > area.getCentreX() ? p.x - w - 10 : p.x + 20, p.y > area.getCentreY() ? p.y - h - 6 : p.y + 8, w, h).constrainedWithin(area); }
    void drawTooltip(Graphics& g, const String& t, int w, int h) override { g.fillAll(field); g.setColour(pale); g.drawRect(0, 0, w, h, 1); tipText(t).draw(g, Rectangle<float>(10, 7, w - 20.f, h - 14.f)); }
    void drawButtonBackground(Graphics& g, Button& b, const Colour& c, bool, bool down) override {
        const float hv = prop(b, hovId); if (c.isTransparent()) return; const auto r = b.getLocalBounds().toFloat(); const bool lit = c == red;
        if (b.getProperties().contains(tabId)) { if (lit) { g.setColour(red); g.fillRoundedRectangle(r.getX() + 4, r.getBottom() - 2, r.getWidth() - 8, 2, 1); } return; }
        g.setColour(lift(lit ? red : field, (lit ? .12f : .09f) * hv + (down ? .05f : 0.f))); g.fillRoundedRectangle(r, 4);
    }
    void drawButtonText(Graphics& g, TextButton& b, bool, bool) override {
        const float hv = prop(b, hovId); const bool tab = b.getProperties().contains(tabId), on = b.getToggleState(), lit = b.findColour(TextButton::buttonColourId) == red;
        g.setFont(tab ? face(jmin(12.f, b.getHeight() * .64f), lit) : getTextButtonFont(b, b.getHeight())); g.setColour((tab ? (lit ? white : grey.interpolatedWith(white, hv * .6f)) : b.findColour(on ? TextButton::textColourOnId : TextButton::textColourOffId)).withMultipliedAlpha(b.isEnabled() ? 1.f : .45f));
        g.drawFittedText(b.getButtonText(), b.getLocalBounds().reduced(3, 0), Justification::centred, 2, .8f);
    }
};
// a flat keyboard
struct Keys : MidiKeyboardComponent {
    using MidiKeyboardComponent::MidiKeyboardComponent;
    static Colour ivory() { return dark ? Colour(0xffd6d9de) : Colour(0xffffffff); }
    void drawWhiteNote(int n, Graphics& g, Rectangle<float> r, bool down, bool over, Colour, Colour) override {
        r = r.reduced(.75f, 0); const Colour c = down ? red : over ? ivory().interpolatedWith(red, .22f) : ivory(); g.setColour(c); g.fillRoundedRectangle(r.withTrimmedTop(-4), 3);
        if (n % 12 == 0) { g.setColour(down ? onRed : Colour(0xff70757e)); g.setFont(face(9)); g.drawText(getWhiteNoteText(n), r.withTrimmedBottom(3), Justification::centredBottom, false); }
    }
    void drawBlackNote(int, Graphics& g, Rectangle<float> r, bool down, bool over, Colour) override { const Colour c = dark ? back : Colour(0xff24262b); g.setColour(back); g.fillRect(r.expanded(.75f, 0)); g.setColour(down ? red : over ? c.interpolatedWith(red, .4f) : c.interpolatedWith(Colours::white, .06f)); g.fillRoundedRectangle(r.withTrimmedTop(-4), 2.5f); }
};

struct CurveEditor : Component {
    Crimson& proc; int lfo = 0, route = -1, point = -1, segment = -1; float startC = 0;
    String title; std::function<void()> onShape; std::vector<Node> n; TextButton close { "Close" }, reset { "Reset" };
    CurveEditor(Crimson& c) : proc(c) {
        addAndMakeVisible(close); addAndMakeVisible(reset);
        close.onClick = [this] { setVisible(false); };
        reset.onClick = [this] { if (route >= 0) n = Crimson::straight(); else n = { { 0, -1, 0 }, { .5f, 1, 0 }, { 1, -1, 0 } }; changed(); };
    }
    void openShape(int i, const String& t) { route = i; title = t; n = proc.getShape(i); appear(*this); toFront(false); repaint(); }
    void open(int i) { lfo = i; route = -1; n = proc.getCurve(i); appear(*this); toFront(false); repaint(); }
    void changed() { if (route >= 0) { proc.setShape(route, n); if (onShape) onShape(); } else proc.setCurve(lfo, n); repaint(); }
    Rectangle<float> graph() const { return getLocalBounds().toFloat().reduced(28).withTrimmedTop(34); }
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
        g.setColour(card); g.fillRoundedRectangle(getLocalBounds().toFloat(), 10); g.setColour(pale); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f), 10, 1.f);
        const auto area = graph(); g.setColour(paper); g.fillRoundedRectangle(area.expanded(8), 5); g.setColour(white); g.setFont(face(17, true)); g.drawText(route >= 0 ? title : "LFO " + String(lfo + 1) + " shape", 20, 10, getWidth() - 200, 26, Justification::centredLeft);
        g.setFont(face(12)); g.setColour(grey); if (route >= 0) g.drawText("Across: the source, low to high. Up: what comes out. Double-click for points, drag lines to bend.", 20, 34, 620, 16, Justification::centredLeft); else g.drawText("Double-click adds or removes a point. Drag a line to bend it.", 130, 11, 420, 26, Justification::centredLeft);
        g.setColour(pale.withAlpha(.55f)); for (int i = 0; i <= 8; ++i) g.drawLine({ screen(i / 8.f, 1), screen(i / 8.f, -1) }, 1.f); for (int i = -2; i <= 2; ++i) g.drawLine({ screen(0, i / 2.f), screen(1, i / 2.f) }, 1.f);
        Path path; path.startNewSubPath(screen(n.front().x, n.front().y));
        for (int i = 1; i <= 400; ++i) path.lineTo(screen(i / 400.f, curveAt(n, i / 400.f)));
        { Path fill(path); const auto r = graph(); under(g, fill, r.getX(), r.getRight(), r.getY(), r.getBottom()); } glow(g, path, 2.5f); g.setColour(white);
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
static Array<File> byName(Array<File> f) { std::stable_sort(f.begin(), f.end(), [](const File& a, const File& b) { return a.getFileNameWithoutExtension().compareNatural(b.getFileNameWithoutExtension()) < 0; }); return f; }
struct Overlay : Component {
    Crimson& proc; int osc = 0; TextButton close { "Close" };
    Overlay(Crimson& c) : proc(c) { addAndMakeVisible(close); close.onClick = [this] { setVisible(false); }; }
    void pick(int i) { param()->setValueNotifyingHost(param()->convertTo0to1((float) i)); }
    void show(int o) { osc = o; appear(*this); toFront(false); repaint(); }
    RangedAudioParameter* param() const { return proc.s.param[(size_t) oscBase(osc)]; }
    void frame(Graphics& g, const String& title) {
        g.setColour(card); g.fillRoundedRectangle(getLocalBounds().toFloat(), 10);
        g.setColour(pale); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f), 10, 1.f);
        g.setColour(white); g.setFont(face(17.f, true));
        g.drawText(title + (osc == 3 ? String("Spectral") : "Oscillator " + String::charToString((juce_wchar) ('A' + osc))), 22, 14, 400, 26, Justification::centredLeft);
    }
};
struct Browser : Overlay, Timer {
    struct Item { String name; int index; File file; };
    TextButton importer { "Import" }, edit { "Edit table" }, folder { "Open folder" }, make { "Make from a sound" }, tab[4]; std::function<void(int, const File&)> onMake; std::function<void(const Array<File>&, const File&)> onConvert; String status; int bank = 0, hover = -1, scroll = 0;
    // user bank: folders on the left, the chosen folder's tables beside them
    struct Folder { File dir; String name; int count; }; std::vector<Folder> folders; int folderSel = 0, folderHover = -1, folderScroll = 0, dragBar = 0; String signature;
    static Array<File> tablesIn(const File& dir, bool deep) { auto f = dir.findChildFiles(File::findFiles, deep, "*.wav;*.aif;*.aiff"); return byName(f); }
    File folderDir() const { return folderSel < (int) folders.size() ? folders[(size_t) folderSel].dir : Crimson::library(); }
    void scanFolders() {
        const File keep = folderDir(), root = Crimson::library(); folders.clear(); folders.push_back({ root, "My tables", tablesIn(root, false).size() });
        auto dirs = root.findChildFiles(File::findDirectories, false); dirs = byName(dirs); for (auto& d : dirs) folders.push_back({ d, d.getFileName(), tablesIn(d, true).size() });
        folderSel = 0; for (int i = 0; i < (int) folders.size(); ++i) if (folders[(size_t) i].dir == keep) folderSel = i;
    }
    String listing() const { String t; const File root = Crimson::library(); for (auto& f : root.findChildFiles(File::findFilesAndDirectories, true)) t << f.getFullPathName() << "|"; return t; }
    void timerCallback() override { // notice folders and files added while the browser is open
        if (! isVisible() || bank != 2) { stopTimer(); return; }
        const String now = listing(); if (now != signature) { const int a = scroll, b = folderScroll; setBank(2); scroll = jmin(a, maxScroll()); folderScroll = jmin(b, maxFolderScroll()); repaint(); }
    }
    int maxScroll() const { return jmax(0, bank == 2 ? (int) items.size() - 15 : ((int) items.size() + 1) / 2 - 15); }
    int maxFolderScroll() const { return jmax(0, (int) folders.size() - 15); }
    Rectangle<int> folderCell(int i) const { return { 18, 90 + (i - folderScroll) * 33, 168, 30 }; }
    int hitFolder(juce::Point<int> p) const { if (bank == 2) for (int i = folderScroll; i < jmin((int) folders.size(), folderScroll + 15); ++i) if (folderCell(i).contains(p)) return i; return -1; }
    void scrollBarAt(Graphics& g, float x, int total, int pos) {
        if (total <= 15) return; const float h = 492, thumb = jmax(28.f, h * 15 / total), y = 90 + (h - thumb) * pos / float(total - 15);
        g.setColour(pale.withAlpha(.6f)); g.fillRoundedRectangle(x, 90, 5, h, 2.5f); g.setColour(red); g.fillRoundedRectangle(x, y, 5, thumb, 2.5f);
    }
    std::vector<Item> items; std::map<String, std::shared_ptr<const Table>> cache;
    std::function<void(int)> onEdit; std::unique_ptr<FileChooser> chooser;
    Browser(Crimson& c) : Overlay(c) {
        const char* titles[4] = { "Simple Shapes", "Complex Tables", "User", "Gritty Tables" };
        for (int i = 0; i < 4; ++i) { tab[i].setButtonText(titles[i]); addAndMakeVisible(tab[i]); tab[i].onClick = [this, i] { setBank(i); }; }
        addAndMakeVisible(edit); addAndMakeVisible(make); addChildComponent(importer); addChildComponent(folder); make.onClick = [this] { setVisible(false); onMake(osc, {}); }; make.setTooltip("Turn this sound, or any recording, into a wavetable"); importer.setTooltip("Adds wavetables. Ordinary recordings are turned into wavetables for you");
        edit.onClick = [this] { setVisible(false); onEdit(osc); };
        folder.onClick = [] { Crimson::library().revealToUser(); };
        importer.onClick = [this] {
            chooser = std::make_unique<FileChooser>("Import wavetables", File(), "*.wav;*.aif;*.aiff;*.flac");
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems, [this](const FileChooser& fc) {
                Array<File> raw; int ready = 0; for (auto& f : fc.getResults()) {
                    if (f.hasFileExtension("flac") || ! Crimson::readyMade(f)) { raw.add(f); continue; } ++ready; const File to = folderDir().getChildFile(f.getFileName());
                    if (f != to && Crimson::readTable(f) != nullptr) { f.copyFileTo(to); cache.erase(to.getFullPathName()); }
                }
                setBank(2); if (raw.size() == 1 && ready == 0) { setVisible(false); onMake(osc, raw[0]); return; } if (! raw.isEmpty()) { status = "Converting " + String(raw.size()) + (raw.size() == 1 ? " recording..." : " recordings..."); onConvert(raw, folderDir()); repaint(); }
            });
        };
    }
    void open(int o) { osc = o; status = {}; const int c = current(); if (c == 25) { // go straight to the folder the current table came from
            scanFolders(); const File used(proc.state.state.getProperty(Crimson::slot("user", o)).toString().isNotEmpty() ? File(proc.state.state.getProperty(Crimson::slot("user", o)).toString()) : Crimson::library());
            folderSel = 0; for (int i = 1; i < (int) folders.size(); ++i) if (used.isAChildOf(folders[(size_t) i].dir)) folderSel = i;
        }
        setBank(c == 25 ? 2 : c > 55 ? 3 : c > 25 ? 1 : 0); show(o); }
    void setBank(int b) {
        make.setTopLeftPosition(getWidth() - (b == 2 ? 516 : 320), 15);
        bank = b; hover = -1; scroll = 0; items.clear(); const auto& names = defs()[0].choices;
        if (b == 0) for (int i = 0; i < 25; ++i) items.push_back({ names[i], i, {} });
        if (b == 1) for (int i = 26; i < 56; ++i) items.push_back({ names[i], i, {} });
        if (b == 3) for (int i = 56; i < 86; ++i) items.push_back({ names[i], i, {} });
        if (b == 2) {
            scanFolders(); signature = listing(); startTimer(1000);
            if (folderSel == 0 && proc.state.state.hasProperty(Crimson::slot("edit", osc))) items.push_back({ "Drawn table", 25, {} });
            for (auto& f : tablesIn(folderDir(), folderSel > 0)) items.push_back({ f.getFileNameWithoutExtension(), 25, f });
        }
        importer.setVisible(b == 2); folder.setVisible(b == 2);
        for (int i = 0; i < 4; ++i) { tab[i].getProperties().set(tabId, 1); tab[i].setColour(TextButton::buttonColourId, i == b ? red : paper); tab[i].setColour(TextButton::textColourOffId, i == b ? onRed : grey); }
        repaint();
    }
    const Table* tableFor(const Item& it) {
        if (it.file == File()) return &proc.s.table(osc, it.index);
        auto& t = cache[it.file.getFullPathName()]; if (t == nullptr) t = Crimson::readTable(it.file);
        return t.get();
    }
    void resized() override {
        close.setBounds(getWidth() - 86, 15, 66, 24); edit.setBounds(getWidth() - 184, 15, 90, 24);
        for (int i = 0; i < 4; ++i) { const int place = i == 2 ? 3 : i == 3 ? 2 : i, x[4] = { 18, 118, 222, 320 }, w[4] = { 96, 100, 94, 68 }; tab[i].setBounds(x[place], 52, w[place], 26); }
        importer.setBounds(getWidth() - 282, 15, 90, 24); folder.setBounds(getWidth() - 380, 15, 90, 24); make.setBounds(getWidth() - 516, 15, 128, 24);
    }
    Rectangle<int> cell(int i) const { if (bank == 2) return { 204, 90 + (i - scroll) * 33, 180, 30 }; const int k = i - scroll * 2; return { 18 + k % 2 * 188, 90 + k / 2 * 33, 182, 30 }; }
    bool visible(int i) const { return bank == 2 ? i >= scroll && i < scroll + 15 : i >= scroll * 2 && i < scroll * 2 + 30; }
    int current() const { return (int) proc.s.v(oscBase(osc)); }
    bool isCurrent(const Item& it) const { return it.index == current() && (it.file == File() || proc.state.state.getProperty(Crimson::slot("user", osc)).toString() == it.file.getFullPathName()); }
    int hit(juce::Point<int> p) const { for (int i = 0; i < (int) items.size(); ++i) if (visible(i) && cell(i).contains(p)) return i; return -1; }
    void mouseMove(const MouseEvent& e) override { const int h = hit(e.getPosition()), f = hitFolder(e.getPosition()); if (h != hover || f != folderHover) { hover = h; folderHover = f; repaint(); } }
    void mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& w) override {
        const int step = w.deltaY < 0 ? 1 : -1;
        if (bank == 2 && e.x < 196) folderScroll = jlimit(0, maxFolderScroll(), folderScroll + step); else scroll = jlimit(0, maxScroll(), scroll + step);
        hover = hit(e.getPosition()); folderHover = hitFolder(e.getPosition()); repaint();
    }
    void mouseDown(const MouseEvent& e) override {
        dragBar = 0; if (bank == 2 && e.y >= 90 && e.y < 584) { if (e.x >= 186 && e.x < 202 && maxFolderScroll() > 0) dragBar = 1; if (e.x >= 384 && e.x < 402 && maxScroll() > 0) dragBar = 2; }
        mouseDrag(e);
    }
    void mouseDrag(const MouseEvent& e) override {
        const float part = jlimit(0.f, 1.f, (e.position.y - 110) / 452);
        if (dragBar == 1) folderScroll = roundToInt(part * maxFolderScroll()); if (dragBar == 2) scroll = roundToInt(part * maxScroll());
        if (dragBar > 0) repaint();
    }
    void mouseUp(const MouseEvent& e) override {
        if (dragBar > 0) { dragBar = 0; return; }
        const int fo = hitFolder(e.getPosition()); if (fo >= 0) { folderSel = fo; const int keep = folderScroll; setBank(2); folderScroll = jmin(keep, maxFolderScroll()); return; }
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
            g.setFont(face(13.f)); g.setColour(on || i == hover ? white : grey); g.drawText(it.name, r.withTrimmedLeft(50), Justification::centredLeft);
        }
        if (bank == 2) {
            for (int i = folderScroll; i < jmin((int) folders.size(), folderScroll + 15); ++i) {
                const auto f = folderCell(i).toFloat(); const bool on = i == folderSel; const auto& fd = folders[(size_t) i];
                g.setColour(on ? red : i == folderHover ? white.withAlpha(.09f) : white.withAlpha(.03f)); g.fillRoundedRectangle(f, 6);
                Path icon; icon.addRoundedRectangle(f.getX() + 10, f.getY() + 10, 15, 10, 1.5f); icon.addRoundedRectangle(f.getX() + 10, f.getY() + 8, 7, 4, 1); // folder shape
                g.setColour(on ? onRed : cyan); g.fillPath(icon);
                g.setFont(face(13.f)); g.setColour(on ? onRed : i == folderHover ? white : ink); g.drawText(fd.name, f.withTrimmedLeft(32).withTrimmedRight(30), Justification::centredLeft);
                g.setFont(face(11.f)); g.setColour(on ? onRed.withAlpha(.8f) : grey); g.drawText(String(fd.count), f.withTrimmedRight(9), Justification::centredRight);
            }
            scrollBarAt(g, 191, (int) folders.size(), folderScroll); scrollBarAt(g, 392, (int) items.size(), scroll);
        }
        const Rectangle<float> r(410, 52, (float) getWidth() - 430, 531); g.setColour(paper); g.fillRoundedRectangle(r, 8);
        if (items.empty()) { g.setColour(grey); g.setFont(face(14.f)); g.drawFittedText(folderSel > 0 ? "This folder is empty.\nClick Import to add tables." : "No tables here yet.\nClick Import to add some, or Open folder to add folders of your own.", 204, 96, 180, 90, Justification::centred, 5); return; }
        if (show < 0) show = 0;
        if (auto* t = tableFor(items[(size_t) show])) stack(g, *t, r.reduced(24, 60), 16);
        g.setColour(white); g.setFont(face(20.f)); g.drawText(items[(size_t) show].name, r.reduced(20, 14), Justification::topLeft);
        g.setColour(grey); g.setFont(face(12.f)); g.drawText("Click to use, double-click to use and close", r.reduced(20, 14), Justification::bottomLeft); if (status.isNotEmpty()) { g.setColour(cyan); g.drawText(status, r.reduced(20, 14), Justification::bottomRight); g.setColour(grey); }
        if (auto* t = tableFor(items[(size_t) show])) g.drawText(t->frames == 1 ? String("1 frame: Position has no effect") : String(t->frames) + " frames", r.reduced(20, 19), Justification::topRight);
    }
};
struct PresetBrowser : Overlay, Timer {
    struct Bank { File dir; String name; int count; };
    std::vector<Bank> banks; Array<File> files; int bank = 0, hover = -1, hoverBank = -1, scroll = 0, bankScroll = 0, bar = 0, mode = 0; File target; String signature, note; int noteTime = 0;
    TextButton action { "Save" }, newBank { "+ New bank" }, bringIn { "Import" }, folder { "Open folder" }; TextEditor name; std::function<void()> onLoad; std::unique_ptr<FileChooser> chooser;
    PresetBrowser(Crimson& c) : Overlay(c) {
        for (auto* b : { &action, &newBank, &bringIn, &folder }) addAndMakeVisible(b); addAndMakeVisible(name);
        name.setFont(face(14.f)); name.setInputRestrictions(60); name.setIndents(9, 6); name.setSelectAllWhenFocused(true); name.setEscapeAndReturnKeysConsumed(true);
        name.setColour(TextEditor::backgroundColourId, paper); name.setColour(TextEditor::textColourId, white); name.setColour(TextEditor::outlineColourId, pale); name.setColour(TextEditor::focusedOutlineColourId, red); name.setColour(TextEditor::highlightColourId, red.withAlpha(.3f)); name.setColour(TextEditor::highlightedTextColourId, white); name.setColour(CaretComponent::caretColourId, red);
        name.onReturnKey = [this] { commit(); }; name.onEscapeKey = [this] { setMode(0); }; name.onTextChange = [this] { refreshAction(); };
        action.onClick = [this] { commit(); }; newBank.onClick = [this] { setMode(mode == 2 ? 0 : 2); };
        folder.onClick = [] { Crimson::presetRoot().revealToUser(); };
        bringIn.onClick = [this] {
            chooser = std::make_unique<FileChooser>("Import presets", File(), "*.crimson");
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems, [this](const FileChooser& fc) {
                int n = 0; for (auto& f : fc.getResults()) if (f.copyFileTo(dir().getNonexistentChildFile(f.getFileNameWithoutExtension(), ".crimson", true))) ++n;
                rescan(); if (n > 0) say("Imported " + String(n)); });
        };
    }
        static Array<File> presetsIn(const File& d, bool deep) { auto f = d.findChildFiles(File::findFiles, deep, "*.crimson"); return byName(f); }
    File dir() const { return bank < (int) banks.size() ? banks[(size_t) bank].dir : Crimson::presetRoot(); }
    void say(const String& t) { note = t; noteTime = 3; repaint(); }
    void rescan() {
        const File keep = dir(), root = Crimson::presetRoot(); banks.clear(); banks.push_back({ root, "My presets", presetsIn(root, false).size() });
        auto dirs = root.findChildFiles(File::findDirectories, false); dirs = byName(dirs); for (auto& d : dirs) banks.push_back({ d, d.getFileName(), presetsIn(d, true).size() });
        bank = 0; for (int i = 0; i < (int) banks.size(); ++i) if (banks[(size_t) i].dir == keep) bank = i;
        files = presetsIn(dir(), bank > 0); scroll = jlimit(0, maxScroll(), scroll); bankScroll = jlimit(0, maxBankScroll(), bankScroll); signature = listing(); refreshAction(); repaint();
    }
    void showCurrent() { rescan(); const File f = current(); if (f != File()) for (int i = 1; i < (int) banks.size(); ++i) if (f.isAChildOf(banks[(size_t) i].dir)) { bank = i; rescan(); } }
    File current() const { const String p = proc.presetPath(); return p.isEmpty() ? File() : File(p); }
    void open(bool saving) {
        note = {}; noteTime = 0; showCurrent(); setMode(0); name.setText(current() == File() ? "" : current().getFileNameWithoutExtension(), dontSendNotification); refreshAction();
        const int at = files.indexOf(current()); if (at >= 0) scroll = jlimit(0, maxScroll(), at / 2 - 6);
        startTimer(1000); show(0); if (saving) name.grabKeyboardFocus();
    }
    static String listing() { String t; for (auto& f : Crimson::presetRoot().findChildFiles(File::findFilesAndDirectories, true)) t << f.getFullPathName() << "|"; return t; }
    void timerCallback() override { if (! isVisible()) { stopTimer(); return; } if (noteTime > 0 && --noteTime == 0) { note = {}; repaint(); } if (listing() != signature) rescan(); }
    // the bar at the bottom does three jobs: 0 save, 1 rename, 2 new bank
    void setMode(int m) { mode = m; newBank.setButtonText(m == 0 ? "+ New bank" : "Cancel"); if (m == 2) name.setText("", dontSendNotification); if (m == 1) name.setText(target.getFileNameWithoutExtension(), dontSendNotification); refreshAction(); if (m > 0 && isShowing()) name.grabKeyboardFocus(); repaint(); }
    String typed() const { return File::createLegalFileName(name.getText().trim()).trim(); }
    File typedFile() const { return dir().getChildFile(typed() + ".crimson"); }
    void refreshAction() { action.setButtonText(mode == 2 ? "Create" : mode == 1 ? "Rename" : typed().isNotEmpty() && typedFile().existsAsFile() ? "Replace" : "Save"); action.setEnabled(typed().isNotEmpty()); }
    void commit() {
        const String t = typed(); if (t.isEmpty()) return;
        if (mode == 2) { const File d = Crimson::presetRoot().getChildFile(t); d.createDirectory(); rescan(); for (int i = 0; i < (int) banks.size(); ++i) if (banks[(size_t) i].dir == d) bank = i; mode = 0; newBank.setButtonText("+ New bank"); name.setText(current().getFileNameWithoutExtension(), dontSendNotification); scroll = 0; bankScroll = jlimit(0, maxBankScroll(), bank - 6); rescan(); say("Bank created"); return; }
        if (mode == 1) { const File to = target.getSiblingFile(t + ".crimson"); if (to != target && to.existsAsFile()) { say("That name is taken"); return; } const bool was = target == current(); if (target.moveFileTo(to)) { if (was) proc.state.state.setProperty("preset", to.getFullPathName(), nullptr); } setMode(0); rescan(); onLoad(); say("Renamed"); return; }
        const bool ok = proc.savePreset(typedFile()); rescan(); onLoad(); say(ok ? "Saved" : "Couldn't save here"); giveAwayKeyboardFocus();
    }
    void load(const File& f) { if (proc.openPreset(f)) { name.setText(f.getFileNameWithoutExtension(), dontSendNotification); refreshAction(); onLoad(); repaint(); } else say("That file couldn't be read"); }
    void step(int by) { showCurrent(); if (files.isEmpty()) return; const int at = files.indexOf(current()); load(files[at < 0 ? (by > 0 ? 0 : files.size() - 1) : (at + by + files.size()) % files.size()]); }
    int maxScroll() const { return jmax(0, (files.size() + 1) / 2 - 13); } int maxBankScroll() const { return jmax(0, (int) banks.size() - 13); }
    Rectangle<int> cell(int i) const { return { 226 + i % 2 * 292, 58 + (i / 2 - scroll) * 36, 284, 32 }; }
    Rectangle<int> bankCell(int i) const { return { 18, 58 + (i - bankScroll) * 36, 184, 32 }; }
    int hit(juce::Point<int> p) const { for (int i = scroll * 2; i < jmin(files.size(), scroll * 2 + 26); ++i) if (cell(i).contains(p)) return i; return -1; }
    int hitBank(juce::Point<int> p) const { for (int i = bankScroll; i < jmin((int) banks.size(), bankScroll + 13); ++i) if (bankCell(i).contains(p)) return i; return -1; }
    void resized() override { close.setBounds(getWidth() - 86, 15, 66, 24); bringIn.setBounds(getWidth() - 184, 15, 90, 24); folder.setBounds(getWidth() - 292, 15, 100, 24); newBank.setBounds(18, 548, 184, 30); name.setBounds(226, 548, 460, 30); action.setBounds(696, 548, 114, 30); }
    void mouseMove(const MouseEvent& e) override { const int h = hit(e.getPosition()), b = hitBank(e.getPosition()); if (h != hover || b != hoverBank) { hover = h; hoverBank = b; repaint(); } }
    void mouseExit(const MouseEvent&) override { hover = hoverBank = -1; repaint(); }
    void mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& w) override { const int d = w.deltaY < 0 ? 1 : -1; if (e.x < 214) bankScroll = jlimit(0, maxBankScroll(), bankScroll + d); else scroll = jlimit(0, maxScroll(), scroll + d); mouseMove(e); repaint(); }
    void mouseDown(const MouseEvent& e) override { bar = 0; if (e.y >= 58 && e.y < 526) { if (e.x >= 203 && e.x < 218 && maxBankScroll() > 0) bar = 1; if (e.x >= 804 && maxScroll() > 0) bar = 2; } mouseDrag(e); }
    void mouseDrag(const MouseEvent& e) override { const float p = jlimit(0.f, 1.f, (e.position.y - 80) / 424); if (bar == 1) bankScroll = roundToInt(p * maxBankScroll()); if (bar == 2) scroll = roundToInt(p * maxScroll()); if (bar > 0) repaint(); }
    void mouseUp(const MouseEvent& e) override {
        if (bar > 0) { bar = 0; return; } const int b = hitBank(e.getPosition()), i = hit(e.getPosition());
        if (b >= 0) { bank = b; scroll = 0; if (e.mods.isPopupMenu() && b > 0) bankMenu(); rescan(); return; }
        if (i >= 0) { if (e.mods.isPopupMenu()) presetMenu(files[i]); else load(files[i]); }
    }
    void mouseDoubleClick(const MouseEvent& e) override { if (hit(e.getPosition()) >= 0) setVisible(false); }
    void presetMenu(const File& f) {
        PopupMenu m, move; for (int i = 0; i < (int) banks.size(); ++i) move.addItem(100 + i, banks[(size_t) i].name, banks[(size_t) i].dir != f.getParentDirectory());
        m.addItem(1, "Load"); m.addItem(2, "Rename"); m.addSubMenu("Move to bank", move); PopupMenu sure; sure.addItem(3, "Yes, delete \"" + f.getFileNameWithoutExtension() + "\""); m.addSeparator(); m.addSubMenu("Delete", sure);
        m.showMenuAsync(PopupMenu::Options(), [safe = Component::SafePointer<PresetBrowser>(this), f](int id) { if (safe != nullptr) safe->menuChoice(f, id); });
    }
    void menuChoice(const File& f, int id) {
        const bool was = f == current();
        if (id == 1) load(f); if (id == 2) { target = f; setMode(1); } if (id == 3) { const bool done = f.moveToTrash() || f.deleteFile(); rescan(); say(done ? "Deleted" : "Couldn't delete that"); }
        if (id >= 100 && id - 100 < (int) banks.size()) { const File to = banks[(size_t) (id - 100)].dir.getNonexistentChildFile(f.getFileNameWithoutExtension(), ".crimson", true); if (f.moveFileTo(to)) { if (was) proc.state.state.setProperty("preset", to.getFullPathName(), nullptr); rescan(); say("Moved to " + banks[(size_t) (id - 100)].name); } }
    }
    void bankMenu() {
        const File d = dir(); PopupMenu m, sure; sure.addItem(1, "Yes, delete the bank and its presets"); m.addSubMenu("Delete bank", sure);
        m.showMenuAsync(PopupMenu::Options(), [safe = Component::SafePointer<PresetBrowser>(this), d](int id) { if (safe != nullptr && id == 1 && d != Crimson::presetRoot() && d.moveToTrash()) { safe->bank = 0; safe->rescan(); safe->say("Bank deleted"); } });
    }
    static void barAt(Graphics& g, float x, int total, int pos) { if (total <= 13) return; const float h = 464, thumb = jmax(28.f, h * 13 / total), y = 58 + (h - thumb) * pos / float(total - 13); g.setColour(pale.withAlpha(.6f)); g.fillRoundedRectangle(x, 58, 5, h, 2.5f); g.setColour(red); g.fillRoundedRectangle(x, y, 5, thumb, 2.5f); }
    void paint(Graphics& g) override {
        g.setColour(card); g.fillRoundedRectangle(getLocalBounds().toFloat(), 10); g.setColour(pale); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f), 10, 1.f);
        g.setColour(white); g.setFont(face(17.f, true)); g.drawText("Presets", 22, 14, 200, 26, Justification::centredLeft);
        g.setColour(cyan); g.setFont(face(13.f)); g.drawText(note, 226, 14, 300, 26, Justification::centredLeft);
        for (int i = bankScroll; i < jmin((int) banks.size(), bankScroll + 13); ++i) {
            const auto r = bankCell(i).toFloat(); const bool on = i == bank; const auto& b = banks[(size_t) i];
            g.setColour(on ? red : i == hoverBank ? white.withAlpha(.09f) : white.withAlpha(.03f)); g.fillRoundedRectangle(r, 6);
            Path icon; icon.addRoundedRectangle(r.getX() + 10, r.getY() + 11, 15, 10, 1.5f); icon.addRoundedRectangle(r.getX() + 10, r.getY() + 9, 7, 4, 1); g.setColour(on ? onRed : cyan); g.fillPath(icon);
            g.setFont(face(13.f)); g.setColour(on ? onRed : ink); g.drawText(b.name, r.withTrimmedLeft(33).withTrimmedRight(32), Justification::centredLeft); g.setFont(face(11.f)); g.setColour(on ? onRed.withAlpha(.8f) : grey); g.drawText(String(b.count), r.withTrimmedRight(10), Justification::centredRight);
        }
        barAt(g, 207, (int) banks.size(), bankScroll); barAt(g, 811, (files.size() + 1) / 2, scroll); const File now = current();
        for (int i = scroll * 2; i < jmin(files.size(), scroll * 2 + 26); ++i) {
            const auto r = cell(i).toFloat(); const bool on = files[i] == now; g.setColour(on ? red.withAlpha(.35f) : i == hover ? white.withAlpha(.09f) : white.withAlpha(.03f)); g.fillRoundedRectangle(r, 6);
            if (on) dot(g, r.getX() + 15, r.getCentreY(), 3); g.setFont(face(14.f)); g.setColour(on || i == hover ? white : ink); g.drawText(files[i].getFileNameWithoutExtension(), r.withTrimmedLeft(28).withTrimmedRight(8), Justification::centredLeft);
        }
        g.setColour(grey); g.setFont(face(14.f)); if (files.isEmpty()) g.drawFittedText("No presets in this bank yet.\nType a name below and click Save to store the sound you have now.", 226, 200, 576, 60, Justification::centred, 3);
        g.setFont(face(11.f)); g.drawText(mode == 2 ? "NAME FOR THE NEW BANK" : mode == 1 ? "NEW NAME" : "SAVE THIS SOUND IN \"" + (bank < (int) banks.size() ? banks[(size_t) bank].name : String()).toUpperCase() + "\"", 228, 530, 460, 15, Justification::centredLeft);
        g.drawText("Right-click a preset for more", 600, 530, 210, 15, Justification::centredRight);
    }
};
struct WaveEditor : Overlay {
    std::vector<float> d = std::vector<float>(2048); int fr = 0, lastI = -1; bool harm = false; float lastY = 0; TextButton tool[6], exporter { "Export" }; std::unique_ptr<FileChooser> chooser;
    const Rectangle<float> area { 22, 54, 796, 380 };
    WaveEditor(Crimson& c) : Overlay(c) {
        const char* names[6] = { "Harmonics", "Smooth", "Normalise", "Morph 1-8", "Copy to all", "Clear" };
        for (int i = 0; i < 6; ++i) { tool[i].setButtonText(names[i]); addAndMakeVisible(tool[i]); tool[i].onClick = [this, i] { run(i); }; }
        addAndMakeVisible(exporter); exporter.setTooltip("Save this table as a WAV that opens in Crimson, Serum, Vital and others"); exporter.onClick = [this] {
            const auto& now = proc.s.table(osc); const auto& names = defs()[(size_t) oscBase(osc)].choices; const int k = (int) proc.s.v(oscBase(osc)); const String path = proc.state.state.getProperty(Crimson::slot("user", osc)).toString(); const String called = k == 25 ? path.isNotEmpty() ? File(path).getFileNameWithoutExtension() : String("Drawn table") : names[k];
            std::vector<float> raw((size_t) now.frames * Table::N); for (int f = 0; f < now.frames; ++f) std::copy(now.at(f, 0), now.at(f, 0) + Table::N, raw.begin() + f * Table::N); auto t = std::make_shared<const Table>(raw);
            chooser = std::make_unique<FileChooser>("Export wavetable", File::getSpecialLocation(File::userDocumentsDirectory).getChildFile(File::createLegalFileName(called) + ".wav"), "*.wav"); chooser->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [t](const FileChooser& fc) { if (fc.getResult() != File()) WaveMaker::write(fc.getResult().withFileExtension("wav"), *t); });
        };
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
    void resized() override { close.setBounds(getWidth() - 86, 15, 66, 24); exporter.setBounds(getWidth() - 184, 15, 90, 24); for (int i = 0; i < 6; ++i) tool[i].setBounds(22 + i * 134, 444, 126, 26); }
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
            g.setFont(face(11.f)); g.drawText(String(i + 1), r.reduced(6, 3), Justification::topLeft);
        }
    }
};

struct FilterEditor : Component {
    using Heights = std::array<float, BANDS>;
    Crimson& proc; int k = 0, side = 0, mode = 0, last = -1, over = -1; float lastY = 0, overY = 0; bool drawing = false; const float* spectrum = nullptr;
    TextButton close { "Close" }, undo { "Undo" }, copy { "Copy A to B" }, sideButton[2], modeButton[4], tool[10]; std::vector<std::pair<int, Heights>> history; Heights before {}; std::vector<float> heard;
    const Rectangle<float> area { 56, 58, 762, 396 };
    FilterEditor(Crimson& c) : proc(c) {
        const char* shapes[10] = { "Flat", "Low Pass", "High Pass", "Band", "Notches", "Comb", "Vowel", "Stairs", "Random", "Upside down" }; const char* modes[4] = { "Pencil", "Line", "Smooth", "Flatten" };
        for (int i = 0; i < 10; ++i) { tool[i].setButtonText(shapes[i]); addAndMakeVisible(tool[i]); tool[i].onClick = [this, i] { shapeIt(i); }; }
        for (int i = 0; i < 4; ++i) { modeButton[i].setButtonText(modes[i]); addAndMakeVisible(modeButton[i]); modeButton[i].onClick = [this, i] { mode = i; light(); }; }
        for (int i = 0; i < 2; ++i) { sideButton[i].setButtonText(i ? "Shape B" : "Shape A"); addAndMakeVisible(sideButton[i]); sideButton[i].onClick = [this, i] { side = i; changed(); light(); }; }
        for (auto* b : { &close, &undo, &copy }) addAndMakeVisible(b);
        close.onClick = [this] { setVisible(false); };
        undo.onClick = [this] { if (history.empty()) return; side = history.back().first; put(history.back().second); history.pop_back(); save(); light(); };
        copy.onClick = [this] { const Heights h = get(side); side = 1 - side; remember(); put(h); save(); light(); };
        modeButton[0].setTooltip("Draw freely"); modeButton[1].setTooltip("Drag a straight line"); modeButton[2].setTooltip("Brush over bumps to soften them"); modeButton[3].setTooltip("Brush back to no change");
        sideButton[1].setTooltip("A second shape. The filter's Reso knob morphs from A to B");
    }
    std::atomic<float>* now(int j) const { return proc.s.drawn[k][j]; }
    Heights get(int j) const { Heights h; for (int i = 0; i < BANDS; ++i) h[(size_t) i] = now(j)[i].load(); return h; }
    void put(const Heights& h) { for (int i = 0; i < BANDS; ++i) now(side)[i] = jlimit(0.f, 1.f, h[(size_t) i]); }
    void remember() { history.push_back({ side, get(side) }); if (history.size() > 60) history.erase(history.begin()); undo.setEnabled(true); }
    void save() { proc.saveDrawn(k, side); changed(); }
    void changed() { heard.clear(); for (int x = 0; x <= 190; ++x) heard.push_back(Multi::drawnResponse([this](int i) { return proc.s.solved[k][side][i].load(); }, hzAt(x / 190.f))); undo.setEnabled(! history.empty()); repaint(); }
    void light() {
        for (int i = 0; i < 4; ++i) { modeButton[i].setColour(TextButton::buttonColourId, i == mode ? red : paper); modeButton[i].setColour(TextButton::textColourOffId, i == mode ? onRed : ink); }
        for (int i = 0; i < 2; ++i) { sideButton[i].setColour(TextButton::buttonColourId, i == side ? red : paper); sideButton[i].setColour(TextButton::textColourOffId, i == side ? onRed : ink); }
        copy.setButtonText(side ? "Copy B to A" : "Copy A to B"); repaint();
    }
    void open(int filter) { k = filter; side = 0; history.clear(); over = -1; changed(); light(); appear(*this); toFront(false); }
    void resized() override {
        close.setBounds(getWidth() - 86, 15, 66, 24); undo.setBounds(getWidth() - 160, 15, 66, 24);
        for (int i = 0; i < 4; ++i) modeButton[i].setBounds(56 + i * 80, 492, 76, 28); for (int i = 0; i < 2; ++i) sideButton[i].setBounds(464 + i * 88, 492, 84, 28); copy.setBounds(716, 492, 102, 28);
        for (int i = 0; i < 10; ++i) tool[i].setBounds(56 + i * 76, 548, 73, 28);
    }
    void shapeIt(int t) {
        remember(); Heights h = get(side); auto& r = Random::getSystemRandom(); float walk = .7f;
        for (int i = 0; i < BANDS; ++i) {
            const float oct = std::log2(bandHz(i) / 1000); float v = .8f; // octaves above or below 1 kHz
            if (t == 1) v = .8f - jmax(0.f, oct) * .4f; if (t == 2) v = .8f + jmin(0.f, oct + 1.5f) * .4f; if (t == 3) v = .95f - std::abs(oct) * .32f; if (t == 4) v = (i + 2) % 8 < 2 ? .05f : .8f;
            if (t == 5) v = i % 4 < 2 ? .85f : .2f; if (t == 6) v = .22f + .75f * std::exp(-8 * (oct + .5f) * (oct + .5f)) + .7f * std::exp(-9 * (oct - .3f) * (oct - .3f)) + .55f * std::exp(-9 * (oct - 1.4f) * (oct - 1.4f));
            if (t == 7) v = .95f - std::floor(i / 6.f) * .14f; if (t == 8) { walk = jlimit(.05f, .98f, walk + (r.nextFloat() - .5f) * .6f); v = walk; } if (t == 9) v = 1 - h[(size_t) i] * .9f;
            h[(size_t) i] = v;
        }
        put(h); save();
    }
    float px(float i) const { return area.getX() + (i + .5f) * area.getWidth() / BANDS; }
    float shift() const { return proc.s.v(k == 0 ? CUT : k == 1 ? F2CUT : F3CUT) / 6000; }
    float hzAt(float u) const { return 25 * std::pow(2.f, (u * BANDS - .5f) * .25f); }
    static String hzText(float hz) { return hz < 1000 ? String(roundToInt(hz)) + " Hz" : String(hz / 1000, hz < 10000 ? 2 : 1) + " kHz"; }
    void brush(int i, float y) {
        auto* h = now(side); i = jlimit(0, BANDS - 1, i); if (mode == 0) { h[i] = y; return; }
        const Heights was = get(side); for (int j = jmax(0, i - 2); j <= jmin(BANDS - 1, i + 2); ++j) { const float m = 1 - std::abs(j - i) / 3.f, goal = mode == 3 ? .8f : (was[(size_t) jmax(0, j - 1)] + was[(size_t) j] + was[(size_t) jmin(BANDS - 1, j + 1)]) / 3; h[j] = was[(size_t) j] + (goal - was[(size_t) j]) * m * (mode == 3 ? .5f : .8f); }
    }
    void mouseDown(const MouseEvent& e) override { drawing = area.expanded(10).contains(e.position); if (! drawing) return; remember(); before = get(side); last = -1; mouseDrag(e); }
    void mouseDrag(const MouseEvent& e) override {
        if (! drawing) return; const int i = jlimit(0, BANDS - 1, int((e.position.x - area.getX()) / area.getWidth() * BANDS)); const float y = jlimit(0.f, 1.f, (area.getBottom() - e.position.y) / area.getHeight()); over = i; overY = y;
        if (last < 0) { last = i; lastY = y; }
        const int n = std::abs(i - last), dir = i >= last ? 1 : -1; if (mode == 1) put(before);
        for (int j = 0; j <= n; ++j) { const float v = n == 0 ? y : lastY + (y - lastY) * j / n; if (mode == 1) now(side)[last + dir * j] = v; else brush(last + dir * j, v); }
        if (mode != 1) { last = i; lastY = y; }
        proc.saveDrawn(k, side); changed();
    }
    void mouseUp(const MouseEvent&) override { if (drawing) save(); drawing = false; }
    void mouseMove(const MouseEvent& e) override { const int i = area.contains(e.position) ? jlimit(0, BANDS - 1, int((e.position.x - area.getX()) / area.getWidth() * BANDS)) : -1; overY = (area.getBottom() - e.position.y) / area.getHeight(); if (i >= 0 || over >= 0) repaint(); over = i; setMouseCursor(i >= 0 ? MouseCursor::CrosshairCursor : MouseCursor::NormalCursor); }
    void mouseExit(const MouseEvent&) override { over = -1; repaint(); }
    Path curve(int j) const { // a smooth line through every point
        const Heights h = get(j); Path p; auto at = [&](int i) { i = jlimit(0, BANDS - 1, i); return juce::Point<float>(px((float) i), area.getBottom() - h[(size_t) i] * area.getHeight()); };
        p.startNewSubPath(area.getX(), at(0).y); p.lineTo(at(0)); for (int i = 0; i + 1 < BANDS; ++i) { const auto a = at(i), b = at(i + 1); const float lo = jmin(a.y, b.y), hi = jmax(a.y, b.y); p.cubicTo({ a.x + (b.x - a.x) / 3, jlimit(lo, hi, a.y + (b.y - at(i - 1).y) / 6) }, { b.x - (b.x - a.x) / 3, jlimit(lo, hi, b.y - (at(i + 2).y - a.y) / 6) }, b); } p.lineTo(area.getRight(), at(BANDS - 1).y); return p;
    }
    void paint(Graphics& g) override {
        g.setColour(card); g.fillRoundedRectangle(getLocalBounds().toFloat(), 10); g.setColour(pale); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f), 10, 1.f);
        g.setColour(white); g.setFont(face(17.f, true)); g.drawText("Draw filter " + String(k + 1), 22, 14, 160, 26, Justification::centredLeft);
        const float morph = proc.s.visRes[k].load(); g.setFont(face(12.f)); g.setColour(grey); // where Reso sits between the two shapes
        g.drawText("A", 196, 14, 12, 26, Justification::centred); g.drawText("B", 310, 14, 12, 26, Justification::centred); g.setColour(pale); g.fillRoundedRectangle(212, 25, 94, 4, 2); g.setColour(red); g.fillRoundedRectangle(212, 25, 94 * morph, 4, 2); dot(g, 212 + 94 * morph, 27, 3);
        g.setColour(grey); g.drawText("Reso morphs A into B", 334, 14, 150, 26, Justification::centredLeft);
        if (over >= 0) { g.setColour(cyan); g.setFont(face(13.f, true)); const float db = overY * 60 - 48; g.drawText(hzText(bandHz(over) * shift()) + "   " + (overY < .01f ? String("silent") : (db > 0 ? "+" : "") + String(db, 1) + " dB"), 500, 14, 170, 26, Justification::centredRight); }
        g.setColour(paper); g.fillRoundedRectangle(area, 8);
        Graphics::ScopedSaveState keep(g);
        for (int db : { 12, 0, -12, -24, -36 }) { const float y = area.getBottom() - (db + 48) / 60.f * area.getHeight(); g.setColour(db == 0 ? grey.withAlpha(.6f) : pale); g.drawHorizontalLine((int) y, area.getX(), area.getRight()); g.setColour(grey); g.setFont(face(11.f)); g.drawText((db > 0 ? "+" : "") + String(db), 18, (int) y - 7, 32, 14, Justification::centredRight); }
        for (float hz : { 30.f, 100.f, 300.f, 1000.f, 3000.f, 10000.f }) { const float u = (std::log2(hz / shift() / 25) * 4 + .5f) / BANDS; if (u < 0 || u > 1) continue; const float x = area.getX() + u * area.getWidth(); g.setColour(pale); g.drawVerticalLine((int) x, area.getY(), area.getBottom()); g.setColour(grey); g.drawText(hz < 1000 ? String((int) hz) : String((int) (hz / 1000)) + "k", (int) x - 24, (int) area.getBottom() + 5, 48, 14, Justification::centred); }
        g.reduceClipRegion(area.getSmallestIntegerContainer());
        if (spectrum != nullptr) { // the sound playing now, faint in the background
            Path p; p.startNewSubPath(area.getBottomLeft()); const float bin = (float) proc.getSampleRate() / 1024; for (int x = 0; x <= 127; ++x) { const float at = jlimit(1.f, 510.f, hzAt(x / 127.f) * shift() / bin); const int i = (int) at; const float v = jlimit(0.f, 1.f, std::log10(1 + spectrum[i] + (at - i) * (spectrum[i + 1] - spectrum[i])) * .42f); p.lineTo(area.getX() + x * area.getWidth() / 127, area.getBottom() - v * area.getHeight()); }
            p.lineTo(area.getBottomRight()); p.closeSubPath(); g.setColour(white.withAlpha(.07f)); g.fillPath(p);
        }
        g.setColour(grey.withAlpha(.5f)); g.strokePath(curve(1 - side), PathStrokeType(1.4f)); // the other shape, as a ghost
        const Path main = curve(side); under(g, main, area.getX(), area.getRight(), area.getY(), area.getBottom()); glow(g, main, 2.6f);
        if (heard.size() > 1) { Path p; for (size_t i = 0; i < heard.size(); ++i) { const float y = area.getBottom() - jlimit(0.f, 1.f, (20 * std::log10(heard[i] + 1.0e-5f) + 48) / 60) * area.getHeight(), x = area.getX() + i * area.getWidth() / (heard.size() - 1); if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y); } g.setColour(white.withAlpha(.55f)); g.strokePath(p, PathStrokeType(1.1f)); }
        if (over >= 0) { g.setColour(white.withAlpha(.12f)); g.drawVerticalLine((int) px((float) over), area.getY(), area.getBottom()); dot(g, px((float) over), area.getBottom() - now(side)[over].load() * area.getHeight(), 4); }
        g.setColour(grey); g.setFont(face(11.f)); g.drawText("Coloured: your drawing.  Thin line: what you'll hear.  Grey: the other shape", area.reduced(12, 8), Justification::bottomRight);
    }
};

template <class Base> struct Mod : Base, DragAndDropTarget {
    std::function<void()> menu; std::function<void(int)> drop; std::function<void(float)> changeDepth; std::function<void()> open;
    float depth = 0, startDepth = 0, low = 0, high = 0, live = -1; int index = -1; bool hover = false, editing = false, ringHover = false; // depth: the connection the ring edits; low and high: how far all of them reach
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
            const float r0 = pos + low, r1 = pos + high;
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
    void mouseDrag(const MouseEvent& e) override {
        auto* c = DragAndDropContainer::findParentDragContainerFor(this);
        if (c == nullptr || c->isDragAndDropActive() || e.getDistanceFromDragStart() < 4) return;
        Image tag(Image::ARGB, 68, 26, true);
        {
            Graphics g(tag);
            g.setColour(red); g.fillRoundedRectangle(0, 0, 68, 26, 13);
            g.setColour(onRed); g.setFont(face(13.f));
            const String name = lfoOf(lfo) >= 0 ? "LFO " + String(lfoOf(lfo) + 1) : lfo <= 8 ? "Macro " + String(lfo - 4) : FXONLY ? String("Level") : "Env " + String(lfo == 9 ? 2 : lfo - 10);
            g.drawText(name, 0, 0, 68, 26, Justification::centred);
        }
        c->startDragging("lfo" + String(lfo), this, ScaledImage(tag), false);
    }
};

// a picture of a sample: time runs across, pitch runs up, and stronger parts are deeper in colour
struct Spectrogram {
    static constexpr float LOW = 40, HIGH = 16000;
    static float hzAt(float up) { return LOW * std::pow(HIGH / LOW, up); }
    static float upOf(float hz) { return jlimit(0.f, 1.f, std::log(jmax(1.f, hz) / LOW) / std::log(HIGH / LOW)); }
    static Image draw(const SpecClip& c, int w, int h) {
        Image im(Image::RGB, w, h, true, SoftwareImageType()); Image::BitmapData px(im, Image::BitmapData::writeOnly); const float top = *std::max_element(c.top.begin(), c.top.end()); Colour ramp[256];
        for (int i = 0; i < 256; ++i) { const float v = i / 255.f; ramp[i] = v < .62f ? paper.interpolatedWith(red, v / .62f) : red.interpolatedWith(cyan, (v - .62f) / .38f); }
        for (int x = 0; x < w; ++x) { const auto* now = c.at(jlimit(0, c.frames - 1, int((x + .5f) / w * c.frames)));
            for (int y = 0; y < h; ++y) { const float scale = float(SpecClip::W / c.sr), a = hzAt(1 - (y + 1.f) / h) * scale, b = hzAt(1 - y / (float) h) * scale; float m = 0; for (int k = jmax(1, roundToInt(a)); k <= jmin(SpecClip::B - 1, jmax(roundToInt(a), (int) b)); ++k) m = jmax(m, std::abs(now[k])); const float v = (20 * std::log10(m / top + 1.0e-6f) + 62) / 62; px.setPixelColour(x, y, ramp[jlimit(0, 255, int(v * 255))]); } }
        return im;
    }
    static void head(Graphics& g, float x, float top, float bottom) { for (float w : { 9.f, 5.f }) { g.setColour(onRed.withAlpha(.16f)); g.fillRect(x - w * .5f, top, w, bottom - top); } g.setColour(white); g.fillRect(x - .9f, top, 1.8f, bottom - top); }
};
struct SpectralEditor : Overlay, FileDragAndDropTarget {
    using SA = AudioProcessorValueTreeState::SliderAttachment; using CA = AudioProcessorValueTreeState::ComboBoxAttachment; static constexpr int K = 11, M = 3;
    Mod<Slider> knob[K]; Mod<ComboBox> mode[M]; int ids[K] {}, modeIds[M] {}; std::function<void()> onOpen, onSamples; std::function<String(int)> tag; std::function<const Image&(int)> picture; TextButton load { "Samples" }, tool[5], tab[2]; int last = -1, view = 0, grab = 0; float lastY = 0; bool sounding = false;
    std::unique_ptr<SA> sa[K]; std::unique_ptr<CA> ca[M]; dsp::FFT fft { 10 };
    const Rectangle<float> area { 22, 50, 892, 216 }, spec { 22, 50, 892, 174 }, wave { 22, 228, 892, 38 };
    SpectralEditor(Crimson& c) : Overlay(c) {
        for (auto& k : knob) { k.setSliderStyle(Slider::RotaryHorizontalVerticalDrag); k.setTextBoxStyle(Slider::TextBoxBelow, false, 62, 15); addAndMakeVisible(k); }
        for (int i = 0; i < M; ++i) { mode[i].addItemList(defs()[(size_t) (i < 2 ? OD + 1 : SLP)].choices, 1); addAndMakeVisible(mode[i]); }
        const char* names[5] = { "Flat", "Tilt dark", "Tilt bright", "Odd bumps", "Smooth" };
        for (int i = 0; i < 5; ++i) { tool[i].setButtonText(names[i]); addAndMakeVisible(tool[i]); tool[i].onClick = [this, i] { shapeIt(i); }; }
        for (int i = 0; i < 2; ++i) { tab[i].setButtonText(i ? "Draw filter" : "Scrub sample"); addAndMakeVisible(tab[i]); tab[i].onClick = [this, i] { look(i); }; }
        addAndMakeVisible(load); load.onClick = [this] { onSamples(); }; load.setTooltip("Pick a built-in sample or load your own");
        const char* tips[K] = { "Where playing starts", "How much of effect 1", "How much of effect 2", "Speed and direction. In the middle the sound freezes, left plays backwards", "Turns tones into breath and noise", "Start of the part that plays", "End of the part that plays", "Moves the character up or down without changing the note", "Removes what is below", "Removes what is above", "Blends the effects with the untouched sound" }; for (int i = 0; i < K; ++i) knob[i].setTooltip(tips[i]);
    }
    ~SpectralEditor() override { letGo(); }
    bool sampled() const { return proc.s.sampled(osc); }
    void look(int v) { view = v; for (int i = 0; i < 2; ++i) { tab[i].getProperties().set(tabId, 1); tab[i].setColour(TextButton::buttonColourId, i == v ? red : paper); tab[i].setColour(TextButton::textColourOffId, i == v ? onRed : ink); } for (auto& t : tool) t.setVisible(v == 1); repaint(); }
    void open(int o) {
        const int k[K] = { oscBase(o) + 2, oscBase(o) + 3, SA2 + o, SSC + o, SNO + o, SST + o, SEN + o, STM + o, SLO + o, SHI + o, SMX + o }, m[M] = { o == 3 ? (int) OD + 1 : SPM + o, SM2 + o, SLP + o };
        osc = o; std::copy(k, k + K, ids); std::copy(m, m + M, modeIds);
        for (int i = 0; i < K; ++i) { sa[i].reset(); knob[i].index = ids[i]; knob[i].getProperties().remove(posId); sa[i] = std::make_unique<SA>(proc.state, defs()[(size_t) ids[i]].id, knob[i]); }
        knob[3].textFromValueFunction = [this](double v) { return sampled() ? String(SpectralEngine::speedOf((float) v), 2) + "x" : String(v, 2); };
        knob[3].valueFromTextFunction = [this](const String& t) { const double v = t.getDoubleValue(); return sampled() ? (v < 0 ? -1 : 1) * std::sqrt(std::abs(v) / 4) : v; }; knob[3].updateText();
        for (int i = 0; i < M; ++i) { ca[i].reset(); ca[i] = std::make_unique<CA>(proc.state, defs()[(size_t) modeIds[i]].id, mode[i]); }
        look(sampled() || (int) proc.s.v(oscBase(o)) == 25 ? 0 : 1); onOpen(); show(o);
    }
    void resized() override {
        close.setBounds(getWidth() - 86, 15, 66, 24); load.setBounds(getWidth() - 184, 15, 90, 24);
        for (int i = 0; i < 2; ++i) tab[i].setBounds(22 + i * 102, 274, 98, 22); for (int i = 0; i < 5; ++i) tool[i].setBounds(244 + i * 82, 274, 78, 22);
        mode[2].setBounds(196, 308, 122, 21); mode[0].setBounds(340, 326, 116, 22); mode[1].setBounds(474, 326, 116, 22);
        const int x[K] = { 30, 357, 491, 102, 674, 174, 246, 606, 742, 810, 846 }; for (int i = 0; i < K; ++i) knob[i].setBounds(x[i], i == 1 || i == 2 ? 350 : 348, i == 1 || i == 2 ? 82 : 66, 78);
        int at = 606; for (int i : { 7, 4, 8, 9, 10 }) { knob[i].setBounds(at, 348, 60, 78); at += 61; }
    }
    // ---- scrubbing: hold the playhead anywhere in the sample and hear that moment ----
    bool isInterestedInFileDrag(const StringArray& f) override { return accepts(f); }
    static bool accepts(const StringArray& f) { return f.size() > 0 && File(f[0]).hasFileExtension("wav;aif;aiff;flac"); }
    void filesDropped(const StringArray& f, int, int) override { proc.loadClip(osc, File(f[0])); proc.playSpectral(osc); look(0); }
    void set(int i, float v) { auto* q = proc.s.param[(size_t) i]; q->setValueNotifyingHost(q->convertTo0to1(v)); }
    static void scrubTo(Crimson& p, int o, float at, bool& sounding) {
        at = jlimit(0.f, .999f, at); auto* q = p.s.param[(size_t) oscBase(o) + 2]; q->setValueNotifyingHost(at); p.s.scrub[o] = at;
        if (! sounding) { bool any = false; for (int n = 0; n < 128; ++n) any = any || p.keys.isNoteOnForChannels(0xffff, n); if (! any) { p.keys.noteOn(1, 60, .8f); sounding = true; } } // nothing held: play middle C so there is something to hear
    }
    static void release(Crimson& p, int o, bool& sounding) { p.s.scrub[o] = -1; if (sounding) p.keys.noteOff(1, 60, 0); sounding = false; }
    void letGo() { if (grab > 0) release(proc, osc, sounding); grab = 0; }
    float cutY(int i) const { return spec.getBottom() - Spectrogram::upOf(proc.s.v(i)) * spec.getHeight(); }
    // 1 playhead, 2 start, 3 end, 4 low cut, 5 high cut
    int under(juce::Point<float> m) const {
        if (view != 0 || ! sampled() || ! area.expanded(8).contains(m)) return 0; const float a = area.getX() + proc.s.v(SST + osc) * area.getWidth(), b = area.getX() + proc.s.v(SEN + osc) * area.getWidth();
        if (m.x > area.getRight() - 30 && m.y < spec.getBottom() + 8) { if (std::abs(m.y - cutY(SLO + osc)) < 9) return 4; if (std::abs(m.y - cutY(SHI + osc)) < 9) return 5; }
        if (std::abs(m.x - a) < 8 && (m.y > wave.getY() || m.y < 64)) return 2; if (std::abs(m.x - b) < 8 && (m.y > wave.getY() || m.y < 64)) return 3; return 1;
    }
    void mouseMove(const MouseEvent& e) override { const int u = under(e.position); setMouseCursor(u == 1 ? MouseCursor::IBeamCursor : u == 2 || u == 3 ? MouseCursor::LeftRightResizeCursor : u > 3 ? MouseCursor::UpDownResizeCursor : MouseCursor::NormalCursor); }
    void done() { ++proc.s.harmVer[osc]; proc.saveHarm(osc); repaint(); }
    void shapeIt(int t) {
        auto& h = proc.s.harm[osc]; float old[32]; for (int i = 0; i < 32; ++i) old[i] = h[i].load();
        for (int i = 0; i < 32; ++i) {
            const float v = t == 0 ? .8f : t == 1 ? .95f - i * .025f : t == 2 ? .35f + i * .02f : t == 3 ? .5f + .4f * std::sin(i * 1.1f) : (old[jmax(0, i - 1)] + 2 * old[i] + old[jmin(31, i + 1)]) * .25f;
            h[i] = jlimit(0.f, 1.f, v);
        }
        done();
    }
    void mouseDown(const MouseEvent& e) override { last = -1; if (view == 0) { grab = under(e.position); if (! sampled() && area.contains(e.position)) { onSamples(); return; } } mouseDrag(e); }
    void mouseDrag(const MouseEvent& e) override {
        const float along = jlimit(0.f, 1.f, (e.position.x - area.getX()) / area.getWidth());
        if (view == 0) {
            if (grab == 1) scrubTo(proc, osc, along, sounding); if (grab == 2) set(SST + osc, jmin(along, proc.s.v(SEN + osc) - .01f)); if (grab == 3) set(SEN + osc, jmax(along, proc.s.v(SST + osc) + .01f));
            const float hz = Spectrogram::hzAt(jlimit(0.f, 1.f, (spec.getBottom() - e.position.y) / spec.getHeight())); if (grab == 4) set(SLO + osc, hz < 44 ? 20.f : jlimit(20.f, 5000.f, hz)); if (grab == 5) set(SHI + osc, hz > 15500 ? 20000.f : jlimit(100.f, 20000.f, hz)); repaint(); return;
        }
        if (! area.expanded(8).contains(e.getMouseDownPosition().toFloat())) return;
        const int i = jlimit(0, 31, int((e.position.x - area.getX()) / area.getWidth() * 32)); const float y = jlimit(0.f, 1.f, (area.getBottom() - e.position.y) / area.getHeight());
        if (last < 0) { last = i; lastY = y; }
        const int n = std::abs(i - last), dir = i >= last ? 1 : -1;
        for (int j = 0; j <= n; ++j) proc.s.harm[osc][last + dir * j] = n == 0 ? y : lastY + (y - lastY) * j / n;
        last = i; lastY = y; ++proc.s.harmVer[osc]; repaint();
    }
    void mouseUp(const MouseEvent&) override { if (view == 0) letGo(); else if (last >= 0) done(); last = -1; }
    void visibilityChanged() override { if (! isVisible()) letGo(); }
    void paintSample(Graphics& g) {
        if (! sampled()) { g.setColour(ink); g.setFont(face(16.f, true)); g.drawText("Drop a sample here", area.withTrimmedBottom(26), Justification::centred); g.setColour(grey); g.setFont(face(13.f)); g.drawText("or click to pick one. Any sound works: a voice, drums, a whole song.", area.withTrimmedTop(26), Justification::centred); return; }
        const auto clip = proc.s.clip[osc]; const auto parts = proc.s.clipSpec[osc]; if (clip == nullptr || parts == nullptr) return; Graphics::ScopedSaveState keep(g); Path round; round.addRoundedRectangle(area, 8); g.reduceClipRegion(round);
        g.drawImage(picture(osc), spec); const int len = clip->getNumSamples(); const float* d = clip->getReadPointer(0); const float loud = jmax(.01f, clip->getMagnitude(0, len));
        g.setColour(pale.withAlpha(.7f)); g.fillRect(area.getX(), spec.getBottom(), area.getWidth(), 4.f); Path w; for (int side = 0; side < 2; ++side) for (int i = 0; i <= 446; ++i) { const int x = side ? 446 - i : i; float peak = 0; const int from = int((int64) x * len / 447), n = len / 447; for (int j = 0; j < 24; ++j) peak = jmax(peak, std::abs(d[jmin(len - 1, from + j * n / 24)])); const juce::Point<float> p(wave.getX() + x * 2, wave.getCentreY() + (side ? 1 : -1) * (peak / loud * 17 + .5f)); if (i == 0 && side == 0) w.startNewSubPath(p); else w.lineTo(p); } w.closeSubPath(); g.setColour(red.withAlpha(.75f)); g.fillPath(w);
        const float a = area.getX() + jmin(proc.s.v(SST + osc), proc.s.v(SEN + osc)) * area.getWidth(), b = area.getX() + jmax(proc.s.v(SST + osc), proc.s.v(SEN + osc)) * area.getWidth(), lo = cutY(SLO + osc), hi = cutY(SHI + osc); const bool cutLo = proc.s.v(SLO + osc) > 20.5f, cutHi = proc.s.v(SHI + osc) < 19900;
        g.setColour(card.withAlpha(.72f)); g.fillRect(Rectangle<float>(area.getX(), area.getY(), a - area.getX(), area.getHeight())); g.fillRect(Rectangle<float>(b, area.getY(), area.getRight() - b, area.getHeight())); if (cutLo) g.fillRect(Rectangle<float>(a, lo, b - a, spec.getBottom() - lo)); if (cutHi) g.fillRect(Rectangle<float>(a, spec.getY(), b - a, hi - spec.getY()));
        g.setFont(face(10.f)); for (float hz : { 100.f, 1000.f, 10000.f }) { const float y = spec.getBottom() - Spectrogram::upOf(hz) * spec.getHeight(); g.setColour(white.withAlpha(.12f)); g.drawHorizontalLine((int) y, area.getX(), area.getRight()); g.setColour(ink.withAlpha(.75f)); g.drawText(hz < 1000 ? "100" : hz < 5000 ? "1k" : "10k", (int) area.getX() + 5, (int) y - 12, 30, 11, Justification::centredLeft); }
        for (float x : { a, b }) { const float side = x == a ? 1.f : -1.f; g.setColour(cyan); g.fillRect(x - (x == a ? 0.f : 2.f), area.getY(), 2.f, area.getHeight()); Path flag; flag.addTriangle(x, area.getY(), x + side * 11, area.getY(), x, area.getY() + 14); g.fillPath(flag); flag.clear(); flag.addTriangle(x, area.getBottom(), x + side * 11, area.getBottom(), x, area.getBottom() - 14); g.fillPath(flag); }
        for (float y : { lo, hi }) { const float in = jlimit(spec.getY() + 1, spec.getBottom() - 1, y); if (y == lo ? cutLo : cutHi) { g.setColour(cyan.withAlpha(.7f)); g.fillRect(a, in - .5f, b - a, 1.f); } g.setColour(cyan); g.fillRoundedRectangle(area.getRight() - 24, jlimit(spec.getY() + 2, spec.getBottom() - 8, in - 3), 20, 6, 3); }
        Spectrogram::head(g, area.getX() + proc.s.visPos[osc].load() * area.getWidth(), area.getY(), area.getBottom());
        const String name = proc.clipName(osc) + "   " + String(parts->seconds, 1) + " s"; g.setFont(face(11.f, true)); const float wide = GlyphArrangement::getStringWidth(face(11.f, true), name) + 16; const Rectangle<float> badge(area.getX() + 40, area.getY() + 7, wide, 18); g.setColour(card.withAlpha(.8f)); g.fillRoundedRectangle(badge, 5); g.setColour(ink); g.drawText(name, badge, Justification::centred);
    }
    void paint(Graphics& g) override {
        frame(g, "Spectral: "); g.setColour(paper); g.fillRoundedRectangle(area, 8);
        if (view == 0) paintSample(g);
        else {
            float f[2048] {}; const bool live = sampled(); if (! live) { for (int i = 0; i < 1024; ++i) f[i] = proc.s.spec[(size_t) osc].at(1, 0)[i * 2]; fft.performFrequencyOnlyForwardTransform(f); }
            for (int i = 0; i < 128; ++i) {
                const float lo = std::pow(2.f, i / 12.8f); float m = live ? proc.s.bars[osc][i].load() : 0.f; if (! live) for (int h = (int) lo; h <= jmin(511, (int) std::pow(2.f, (i + 1) / 12.8f)); ++h) m = jmax(m, f[h]);
                const float tall = jlimit(.004f, 1.f, (20 * std::log10(m / 500 + 1.0e-5f) + 70) / 70) * area.getHeight();
                g.setColour(red.interpolatedWith(cyan, i / 128.f).withAlpha(.55f)); g.fillRoundedRectangle(area.getX() + i * area.getWidth() / 128 + 1, area.getBottom() - tall, 5, tall, 2);
            }
            Path p; for (int i = 0; i < 32; ++i) { const float x = area.getX() + (i + .5f) * area.getWidth() / 32, y = area.getBottom() - proc.s.harm[osc][i].load() * area.getHeight(); if (i == 0) p.startNewSubPath(area.getX(), y); p.lineTo(x, y); if (i == 31) p.lineTo(area.getRight(), y); }
            glow(g, p, 2);
        }
        g.setColour(grey); g.setFont(face(12.f)); g.drawText(view == 1 ? "Low harmonics are on the left" : "Drag to scrub. Drag the flags to set start and end, or the right edge to cut lows and highs.", view == 1 ? 660 : 250, 274, view == 1 ? 254 : 664, 22, Justification::centredRight);
        const Rectangle<float> boxes[4] = { { 22, 304, 302, 126 }, { 332, 304, 132, 126 }, { 466 + 4, 304, 124, 126 }, { 602, 304, 312, 126 } }; const String heads[4] = { "SOURCE", "EFFECT 1" + tag(ids[1]), "EFFECT 2" + tag(ids[2]), "TONE" };
        for (int i = 0; i < 4; ++i) { const auto r = boxes[i]; g.setColour(white.withAlpha(.03f)); g.fillRoundedRectangle(r, 8); g.setColour(pale); g.drawRoundedRectangle(r, 8, 1); g.setColour((i == 1 && tag(ids[1]).isNotEmpty()) || (i == 2 && tag(ids[2]).isNotEmpty()) ? cyan : grey); g.setFont(face(11.f, true)); g.drawText(heads[i], (int) r.getX() + 12, i == 1 || i == 2 ? 308 : 310, 118, 14, Justification::centredLeft); }
        const char* names[K] = { "Position", "", "", "Scan", "Breath", "Start", "End", "Timbre", "Low cut", "High cut", "FX mix" }; g.setFont(face(12.f));
        for (int i = 0; i < K; ++i) if (*names[i] != 0) { const String t = tag(ids[i]); g.setColour(t.isEmpty() ? grey : cyan); g.drawFittedText(names[i] + t, knob[i].getX() - 3, 333, knob[i].getWidth() + 6, 15, Justification::centred, 1, .7f); }
    }
};
static const std::vector<int>& sourceOrder() { static const std::vector<int> a = FXONLY ? std::vector<int> { 1, 2, 3, 4, 15, 16, 10, 5, 6, 7, 8 } : std::vector<int> { 1, 2, 3, 4, 15, 16, 9, 13, 14, 5, 6, 7, 8, 10, 11, 12 }; return a; } // the order menus list them in
struct Matrix : Component {
    Crimson& proc; std::function<String(int)> name; std::function<String(int, bool)> source; std::function<void()> changed;
    TextButton lines, addNew { "+ Add connection" }; void nameLines() { const char* n[3] = { "Lines: always", "Lines: on hover", "Lines: off" }; lines.setButtonText(n[jlimit(0, 2, proc.uiLines)]); }
    int scroll = 0, dragRow = -1, shapeRow = -1; float dragFrom = 0; std::vector<Node> bendFrom; std::function<void(int)> drawShape;
    struct Preset { const char* name; std::vector<Node> n; };
    static const std::vector<Preset>& presets() {
        static const std::vector<Preset> all = [] {
            auto stairs = [](int count) { std::vector<Node> n; for (int i = 0; i < count; ++i) { const float y = -1 + 2.f * i / (count - 1); n.push_back({ i / (float) count, y, 0 }); n.push_back({ (i + 1) / (float) count, y, 0 }); } return n; };
            return std::vector<Preset> { { "Straight", Crimson::straight() }, { "Slow start", { { 0, -1, .4f }, { 1, 1, 0 } } }, { "Fast start", { { 0, -1, -.4f }, { 1, 1, 0 } } }, { "S curve", { { 0, -1, .25f }, { .5f, 0, -.2f }, { 1, 1, 0 } } },
                { "Up and down", { { 0, -1, 0 }, { .5f, 1, 0 }, { 1, -1, 0 } } }, { "Two hills", { { 0, -1, 0 }, { .25f, 1, 0 }, { .5f, -1, 0 }, { .75f, 1, 0 }, { 1, -1, 0 } } }, { "Late", { { 0, -1, 0 }, { .6f, -1, 0 }, { 1, 1, 0 } } }, { "On / off", { { 0, -1, 0 }, { .5f, -1, 0 }, { .5f, 1, 0 }, { 1, 1, 0 } } },
                { "4 steps", stairs(4) }, { "8 steps", stairs(8) }, { "Upside down", { { 0, 1, 0 }, { 1, -1, 0 } } } }; }();
        return all;
    }
    void shapeMenu(int row) {
        PopupMenu m; int k = 1; for (auto& p : presets()) { m.addItem(k++, p.name); if (k == 5 || k == 9) m.addSeparator(); } m.addSeparator(); m.addItem(100, "Draw your own...");
        m.showMenuAsync(PopupMenu::Options(), [safe = Component::SafePointer<Matrix>(this), row](int id) { if (safe != nullptr && id > 0) safe->chooseShape(row, id); });
    }
    void chooseShape(int row, int id) { if (id == 100) { drawShape(row); return; } proc.setShape(row, presets()[(size_t) id - 1].n); changed(); repaint(); }
    Matrix(Crimson& c) : proc(c) { addAndMakeVisible(addNew); addNew.setBounds(778, 10, 142, 22); addAndMakeVisible(lines); lines.setBounds(646, 10, 124, 22); nameLines(); lines.onClick = [this] { proc.uiLines = (jmax(0, proc.uiLines) + 1) % 3; nameLines(); }; lines.setTooltip("Show the lines between sources and the knobs they move"); addNew.onClick = [this] { addMenu(); }; }
    // a row is a route, or -1 to -6 for an LFO's Target dropdown
    std::vector<int> rows() const {
        std::vector<int> r; for (int l = 0; l < LFOS; ++l) if (proc.s.v(lfoP(l) + 1) > .5f) r.push_back(-1 - l);
        for (int i = 0; i < NUM; ++i) for (int j = i; j < ROUTES; j += NUM) if (proc.s.src[j].load() > 0) r.push_back(j); return r;
    }
    void setParam(int i, float v) { auto* q = proc.s.param[(size_t) i]; q->setValueNotifyingHost(q->convertTo0to1(v)); }
    float amount(int row) const { return row < 0 ? proc.s.v(lfoP(-1 - row) + 3) : proc.s.depth[row].load(); }
    void setAmount(int row, float v) {
        if (row < 0) setParam(lfoP(-1 - row) + 3, jmax(0.f, v)); else proc.setRoute(row, proc.s.src[row].load(), std::abs(v) < .01f ? .01f : v);
        changed();
    }
    int64 seenRows = 0, seenLive = 0;
    int tick() { // 0 nothing moved, 1 only the meters, 2 everything
        const auto r = rows(); const auto m = getMouseXYRelative(); int64 k = scroll * 31 + (m.y >= 70 && m.x >= 0 && m.x < getWidth() ? (m.y - 70) / 30 + 1 : 0) * 7 + (m.x > 890 ? 1 : m.x > 232 && m.x < 304 ? 2 : 0), l = 0;
        for (int x : r) { const int src = x < 0 ? lfoSource(-1 - x) : proc.s.src[x].load(); k = k * 1000003 + x * 64 + src + (x >= 0 ? (proc.s.flip[x] ? 32 : 0) + (proc.s.shaped[x] ? 4096 : 0) : (int64) proc.s.v(lfoP(-1 - x) + 1) * 8192); k = k * 31 + roundToInt(amount(x) * 1000); l = l * 257 + roundToInt(proc.s.visSrc[src - 1].load() * 70); }
        const int what = k != seenRows ? 2 : l != seenLive ? 1 : 0; seenRows = k; seenLive = l; return what;
    }
    bool has(int i, int source) const { for (int r = i % NUM; r < ROUTES; r += NUM) if (proc.s.src[r].load() == source) return true; return false; }
    int freeSource(int i) const { // the first LFO not on this control yet, or 0 when its slots are full
        int taken = 0; for (int r = i; r < ROUTES; r += NUM) taken += proc.s.src[r].load() > 0; if (taken == SLOTS) return 0;
        for (int l = 0; l < LFOS; ++l) if (! has(i, lfoSource(l))) return lfoSource(l); return 0;
    }
    void addMenu() {
        PopupMenu m; std::map<String, PopupMenu> groups;
        for (int i = 0; i < NUM; ++i) if (Shared::usable(i) && freeSource(i) > 0) { const String n = name(i); if (n.isNotEmpty()) groups[n.upToFirstOccurrenceOf(": ", false, false)].addItem(i + 1, n.fromFirstOccurrenceOf(": ", false, false)); }
        for (auto& g : groups) m.addSubMenu(g.first, g.second);
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(&addNew), [safe = Component::SafePointer<Matrix>(this)](int id) { if (safe != nullptr && id > 0) { safe->proc.addRoute(id - 1, safe->freeSource(id - 1)); safe->changed(); } });
    }
    void sourceMenu(int row) {
        PopupMenu m; for (int k : sourceOrder()) { const bool mine = k == proc.s.src[row].load(); m.addItem(k, source(k, true), mine || ! has(row, k), mine); }
        m.showMenuAsync(PopupMenu::Options(), [safe = Component::SafePointer<Matrix>(this), row](int id) { if (safe != nullptr && id > 0) { safe->proc.setRoute(row, id, safe->proc.s.depth[row].load()); safe->changed(); } });
    }
    void mouseDown(const MouseEvent& e) override {
        dragRow = shapeRow = -1; const auto r = rows(); const int k = (e.y - 70) / 30 + scroll; if (e.y < 70 || k >= (int) r.size()) return; const int row = r[(size_t) k];
        if (e.x < 150 && row >= 0) sourceMenu(row);
        else if (e.x > 232 && e.x < 304) { if (row >= 0) { shapeRow = row; bendFrom = proc.getShape(row); if (e.mods.isPopupMenu()) { shapeRow = -1; shapeMenu(row); } } }
        else if (e.x > 308 && e.x < 414 && row >= 0) {
            const float d = std::abs(amount(row)); const bool bi = proc.s.isBipolar(row), up = amount(row) > 0;
            if (bi) { setAmount(row, d); proc.setPolarity(row, false); } else if (up) setAmount(row, -d); else { setAmount(row, d); proc.setPolarity(row, true); }
            changed();
        }
        else if (e.x > 416 && e.x < 660) { dragRow = k; dragFrom = amount(row); }
        else if (e.x > 890) { if (row < 0) setParam(lfoP(-1 - row) + 1, 0); else proc.setRoute(row, 0, 0); changed(); }
        repaint();
    }
    void mouseUp(const MouseEvent& e) override { if (shapeRow >= 0 && ! e.mouseWasDraggedSinceMouseDown()) shapeMenu(shapeRow); shapeRow = -1; }
    void mouseDrag(const MouseEvent& e) override {
        if (shapeRow >= 0) { // pulling up bows every line up, pulling down bows it down
            auto n = bendFrom; const float pull = e.getDistanceFromDragStartY() / 90.f; for (size_t i = 0; i + 1 < n.size(); ++i) n[i].c = jlimit(-1.f, 1.f, bendFrom[i].c + (n[i + 1].y >= n[i].y ? pull : -pull));
            proc.setShape(shapeRow, n); changed(); repaint(); return;
        }
        const auto r = rows(); if (dragRow >= 0 && dragRow < (int) r.size()) setAmount(r[(size_t) dragRow], jlimit(-1.f, 1.f, dragFrom + e.getDistanceFromDragStartX() / 95.f));
    }
    void mouseWheelMove(const MouseEvent&, const MouseWheelDetails& w) override { scroll = jlimit(0, jmax(0, (int) rows().size() - 12), scroll + (w.deltaY < 0 ? 1 : -1)); }
    void paint(Graphics& g) override {
        const auto r = rows(); const auto mouse = getMouseXYRelative(); g.setFont(face(11.f, true)); g.setColour(grey);
        const char* titles[6] = { "SOURCE", "LIVE", "SHAPE", "DIRECTION", "AMOUNT", "DESTINATION" }; const int xs[6] = { 20, 150, 236, 314, 420, 674 };
        for (int i = 0; i < 6; ++i) g.drawText(titles[i], xs[i], 44, 140, 18, Justification::centredLeft);
        if (r.empty()) { g.setFont(face(14.f)); g.drawText("No connections yet. Drag an LFO, envelope or macro onto a knob, or add one here.", 0, 200, getWidth(), 30, Justification::centred); }
        scroll = jlimit(0, jmax(0, (int) r.size() - 12), scroll); g.setFont(face(13.f));
        for (int k = scroll; k < jmin((int) r.size(), scroll + 12); ++k) {
            const int row = r[(size_t) k], y = 70 + (k - scroll) * 30, src = row < 0 ? lfoSource(-1 - row) : proc.s.src[row].load(); const bool over = mouse.y >= y && mouse.y < y + 30 && mouse.x >= 0 && mouse.x < getWidth();
            g.setColour(white.withAlpha(over ? .08f : k % 2 ? .035f : .015f)); g.fillRoundedRectangle(12, (float) y + 1, (float) getWidth() - 24, 28, 6);
            g.setColour(cyan); g.drawText(source(src, true), 20, y, 128, 30, Justification::centredLeft);
            const float live = jlimit(-1.f, 1.f, proc.s.visSrc[src - 1].load()); g.setColour(pale); g.fillRoundedRectangle(150, y + 13.f, 70, 4, 2);
            g.setColour(red); g.fillRoundedRectangle(live < 0 ? 185 + live * 35 : 185, y + 13.f, std::abs(live) * 35, 4, 2); dot(g, 185 + live * 35, y + 15.f, 3);
            const Rectangle<float> box(238, y + 4.f, 60, 22); const bool hot = over && row >= 0 && mouse.x > 232 && mouse.x < 304; g.setColour(paper); g.fillRoundedRectangle(box, 4);
            if (row >= 0) {
                const bool has = proc.s.shaped[row].load(); auto h = [&](float x) { return has ? proc.s.shapeAt(row, x) : x; }; Path p;
                for (int i = 0; i <= 52; ++i) { const float yy = box.getBottom() - 3 - h(i / 52.f) * 16; if (i == 0) p.startNewSubPath(box.getX() + 4, yy); else p.lineTo(box.getX() + 4 + i, yy); }
                g.setColour(has ? red : grey.withAlpha(.6f)); g.strokePath(p, PathStrokeType(1.6f)); if (hot) { g.setColour(red); g.drawRoundedRectangle(box, 4, 1); }
                const float at = Shared::place(src, live, lfoOf(src) >= 0 ? proc.s.v(lfoP(lfoOf(src)) + 3) : 1.f); g.setColour(white); g.fillEllipse(box.getX() + 2 + at * 52, box.getBottom() - 5 - h(at) * 16, 4, 4);
            }
            else { g.setColour(grey.withAlpha(.6f)); g.drawText("-", box, Justification::centred); }
            const float amt = amount(row); const bool bi = row < 0 || proc.s.isBipolar(row);
            g.setColour(ink); g.drawText(bi ? (amt < 0 ? "Bipolar (flipped)" : "Bipolar") : amt >= 0 ? "Unipolar up" : "Unipolar down", 314, y, 102, 30, Justification::centredLeft);
            g.setColour(paper); g.fillRoundedRectangle(420, y + 9.f, 190, 12, 6); g.setColour(red);
            g.fillRoundedRectangle(amt < 0 ? 515 + amt * 95 : 515, y + 9.f, jmax(2.f, std::abs(amt) * 95), 12, 5); g.setColour(white); g.fillRect(514, y + 7, 1, 16);
            g.drawText(String(roundToInt(amt * 100)) + "%", 614, y, 46, 30, Justification::centredRight);
            g.drawText(row < 0 ? "Target: " + defs()[(size_t) (LFO + 1)].choices[(int) proc.s.v(lfoP(-1 - row) + 1)] : name(row), 674, y, 212, 30, Justification::centredLeft);
            g.setColour(over && mouse.x > 890 ? white : grey); g.drawText("x", 896, y, 20, 28, Justification::centred);
        }
    }
};
// ---- turning a recording, or the sound that is playing, into a wavetable ----
struct MakeJob { // kind: 0 convert what is loaded, 1 open a file first, 2 play the patch first, 3 convert a batch of files
    int kind = 0, serial = 0, note = 36; double secs = 2; File file, folder; Array<File> files; WaveSettings set; String name; bool fit = false;
    std::shared_ptr<Crimson> twin; std::shared_ptr<const WaveSource> source; std::shared_ptr<const WavePitch> heard; std::shared_ptr<const WaveResult> result; String error; int done = 0;
};
struct MakeWorker : Thread { // everything slow happens here, never in the window or the audio
    CriticalSection lock; std::deque<MakeJob> queue, finished; std::atomic<int> serial { 0 }, busy { 0 }; std::atomic<float> progress { 0 };
    MakeWorker() : Thread("Crimson wavetables") {}
    ~MakeWorker() override { ++serial; signalThreadShouldExit(); notify(); stopThread(8000); }
    void add(MakeJob j) {
        std::deque<MakeJob> old; { const ScopedLock l(lock); if (j.kind != 3) { j.serial = ++serial; for (auto it = queue.begin(); it != queue.end();) if (it->kind != 3) { old.push_back(std::move(*it)); it = queue.erase(it); } else ++it; } queue.push_back(std::move(j)); ++busy; busy = (int) queue.size() + (working ? 1 : 0); progress = 0; }
        if (! isThreadRunning()) startThread(Thread::Priority::normal); notify();
    }
    void cancel() { std::deque<MakeJob> old; const ScopedLock l(lock); ++serial; for (auto it = queue.begin(); it != queue.end();) if (it->kind != 3) { old.push_back(std::move(*it)); it = queue.erase(it); } else ++it; busy = (int) queue.size() + (working ? 1 : 0); }
    bool take(MakeJob& j) { const ScopedLock l(lock); if (finished.empty()) return false; j = std::move(finished.front()); finished.pop_front(); return true; }
    bool working = false;
    static std::shared_ptr<const WaveResult> asIs(std::shared_ptr<const WaveSource> src, const File& file) { // a file that is a wavetable already, or is wanted cut every 2048 samples
        auto r = std::make_shared<WaveResult>(); r->source = src; r->method = 4; if (src == nullptr) { r->error = "This file couldn't be read"; return r; }
        if (file.existsAsFile()) r->table = Crimson::readTable(file); if (r->table == nullptr) { const int n = jlimit(1, 256, (int) src->x.size() / 2048); std::vector<float> raw((size_t) n * 2048, 0.f); std::copy(src->x.begin(), src->x.begin() + (long) jmin(src->x.size(), raw.size()), raw.begin()); r->table = std::make_shared<const Table>(raw); }
        r->frames = r->cycles = r->table->frames; r->from = 0; r->to = (double) src->x.size(); r->root = 65.41f; r->phase = 1; r->moved = r->frames > 1 ? 9.f : 0.f; const bool ready = file.existsAsFile() && Crimson::readyMade(file);
        r->checks.push_back(ready ? WaveCheck { 0, "Ready", "Already a wavetable, so nothing was changed" } : WaveCheck { 1, "Cut", "Cut every 2048 samples, whatever the note is" }); r->checks.push_back({ r->frames > 1 ? 0 : 1, "Frames", r->frames > 1 ? String(r->frames) + " frames" : String("One frame, so Position does nothing") });
        double e = 0, t = 0; float top = 1e-6f; for (float v : src->x) { e += v * v; top = jmax(top, std::abs(v)); } for (int f = 0; f < r->frames; ++f) for (int i = 0; i < Table::N; i += 4) t += r->table->at(f, 0)[i] * r->table->at(f, 0)[i];
        r->recGain = (float) jmin(.16 / std::sqrt(e / (double) src->x.size() + 1e-12), .8 / top); r->tabGain = (float) jmin(.16 / std::sqrt(t / (r->frames * (Table::N / 4)) + 1e-12), .8); return r;
    }
    void carry(MakeJob& j) {
        WaveMaker m; const auto stop = [this, &j] { return threadShouldExit() || (j.kind != 3 && serial.load() != j.serial); }; m.stop = stop; m.progress = [this](float p) { progress = p; };
        if (j.kind == 3) { for (auto& f : j.files) { if (stop()) return; progress = j.done / (float) jmax(1, j.files.size()); m.progress = [](float) {}; if (! f.hasFileExtension("flac") && Crimson::readyMade(f)) { const File to = j.folder.getChildFile(f.getFileName()); if (to == f || f.copyFileTo(to)) ++j.done; continue; } auto r = m.make(Crimson::openAudio(f), {}); if (r->table != nullptr && WaveMaker::write(Crimson::freeName(j.folder, f.getFileNameWithoutExtension()), *r->table)) ++j.done; } return; }
        if (j.kind == 1) { j.source = Crimson::openAudio(j.file); if (j.source == nullptr) { j.error = "This file couldn't be read"; return; } j.heard = nullptr; j.set = {}; if (Crimson::readyMade(j.file)) j.set.method = 4; }
        if (j.kind == 2) { j.source = j.twin->perform(j.note, j.secs, stop, [this](float p) { progress = p * .5f; }); if (stop()) return; if (j.source != nullptr) { auto s = std::make_shared<WaveSource>(*j.source); s->name = j.name; j.source = s; } if (j.source == nullptr || j.source->peak < .0005f) { j.source = nullptr; j.error = "No sound came out. Turn up an oscillator's Level first"; return; } j.heard = nullptr; }
        if (stop()) return; if (j.set.method == 4) { j.result = asIs(j.source, j.file); return; }
        if (j.heard == nullptr && j.source != nullptr && j.source->x.size() >= 64 && j.source->peak > 1.0e-5f) { auto p = std::make_shared<WavePitch>(m.listen(*j.source)); if (stop()) return; j.heard = p; }
        auto r = m.make(j.source, j.set, j.heard.get()); if (! stop()) { if (r->error.isNotEmpty()) j.error = r->error; else j.result = r; }
    }
    void run() override {
        while (! threadShouldExit()) {
            MakeJob j; bool got = false; { const ScopedLock l(lock); if (! queue.empty()) { j = std::move(queue.front()); queue.pop_front(); working = got = true; } } if (! got) { wait(-1); continue; }
            carry(j); const ScopedLock l(lock); working = false; busy = (int) queue.size(); finished.push_back(std::move(j)); // handed back even when dropped, so that the silent copy is taken down by the window's thread
        }
    }
};
struct MakerEditor : Overlay, Timer, FileDragAndDropTarget {
    MakeWorker worker; TextButton grabIt, openFile, playRec { "Play original" }, playTab { "Play wavetable" }, save { "Save" }, exporter { "Export..." }, folder { "Open folder" }, use[3], motion, clean, half { "/2" }, twice { "x2" }; ComboBox note, length, effects, tapePoint, method, frames, phases, level, spread; TextEditor pitch, name;
    std::function<void()> onUse, onClean; std::function<void(int, const File&)> onBatch; std::unique_ptr<FileChooser> chooser; bool inside = false; int grab = 0, tapeWas = 0, tipLife = 0, tapeSize = 0, hearWas = 0; float dragA = 0, dragB = 0, cursor = -1, shownProgress = -1; String say; bool sayBad = false, moving = true, cleanFirst = false, filling = false;
    std::vector<std::pair<float, float>> peaks; const void* peaksOf = nullptr;
    const Rectangle<float> wave { 22, 88, 796, 116 }, sheet { 22, 216, 336, 258 }, knobs { 370, 216, 206, 258 }, look { 588, 216, 230, 210 };
    Crimson::Making& m() const { return proc.making; }
    MakerEditor(Crimson& c) : Overlay(c) {
        for (auto* b : { &grabIt, &openFile, &playRec, &playTab, &save, &exporter, &folder, &half, &twice }) addAndMakeVisible(b); for (auto* b : { &method, &frames, &phases, &level, &spread }) addAndMakeVisible(b);
        openFile.setButtonText("Load audio"); openFile.setTooltip("Pick a WAV, AIFF or FLAC file. You can also drop one anywhere on this window"); openFile.onClick = [this] { browse(); };
        if (FXONLY) { addAndMakeVisible(tapePoint); tapePoint.addItemList({ "After effects", "Before effects" }, 1); tapePoint.setSelectedId(proc.tape.after ? 1 : 2, dontSendNotification); tapePoint.onChange = [this] { proc.tape.after = tapePoint.getSelectedId() == 1; }; tapePoint.setTooltip("Whether the recording includes the effects on this page"); grabIt.onClick = [this] { record(); }; grabIt.setTooltip("Records whatever plays through this mixer track. It starts by itself when sound arrives, and stops when it goes quiet"); }
        else {
            for (auto* b : { &note, &length, &effects }) addAndMakeVisible(b); note.addItemList({ "C1", "C2", "C3", "C4" }, 1); length.addItemList({ "1 second", "2 seconds", "4 seconds", "8 seconds" }, 1); effects.addItemList({ "No echoes", "All effects", "No effects" }, 1);
            note.setSelectedId(m().note, dontSendNotification); length.setSelectedId(m().length, dontSendNotification); effects.setSelectedId(m().effects, dontSendNotification); for (auto* b : { &note, &length, &effects }) b->onChange = [this] { m().note = note.getSelectedId(); m().length = length.getSelectedId(); m().effects = effects.getSelectedId(); if (m().source != nullptr && m().source->own) capture(); };
            note.setTooltip("The note to play. Lower notes keep more brightness, and C2 suits most sounds"); length.setTooltip("How much of the sound to take. Long enough to catch the movement you want"); effects.setTooltip("No echoes leaves out delay and reverb, which blur one frame into the next"); grabIt.onClick = [this] { capture(); }; grabIt.setTooltip("Plays one note of the sound you have made, silently and perfectly clean, and turns it into a wavetable");
            for (int i = 0; i < 3; ++i) { addAndMakeVisible(use[i]); use[i].setButtonText("Use on " + String::charToString((juce_wchar) ('A' + i))); use[i].setColour(TextButton::buttonColourId, red); use[i].setColour(TextButton::textColourOffId, onRed); use[i].onClick = [this, i] { putOn(i); }; use[i].setTooltip("Saves the wavetable and loads it into this oscillator"); }
            addAndMakeVisible(motion); motion.setButtonText("Move like the original"); motion.onClick = [this] { moving = ! moving; dress(); }; motion.setTooltip("Adds an LFO that moves Position through the table in the time the recording took, once for every note");
            addAndMakeVisible(clean); clean.setButtonText("Clear the rest"); clean.onClick = [this] { cleanFirst = ! cleanFirst; dress(); }; clean.setTooltip("Resets everything else first, so you hear only the new wavetable. Your sound is kept as a preset called Before wavetable");
        }
        method.addItemList({ "Auto", "Detailed", "Smooth", "Texture", "Ready-made" }, 1); method.setTooltip("Detailed keeps every cycle as it is. Smooth averages neighbours, which cleans up noise. Texture suits drums, speech and noise. Ready-made cuts every 2048 samples, for files that are wavetables already");
        frames.addItemList({ "Auto", "256", "128", "64", "32", "16", "8", "4", "1" }, 1); frames.setTooltip("How many steps Position moves through. Auto uses as many as the sound needs, and there are never more than the recording has cycles"); phases.addItemList({ "Auto", "As recorded", "Matched" }, 1); phases.setTooltip("Matched lines up every harmonic from frame to frame, so sweeping Position never thins out");
        level.addItemList({ "Even", "As recorded" }, 1); level.setTooltip("Even makes every frame equally loud. As recorded keeps fades"); spread.addItemList({ "In time", "By change" }, 1); spread.setTooltip("In time follows the recording. By change gives more frames to the parts where the sound changes most");
        for (auto* b : { &method, &frames, &phases, &level, &spread }) b->onChange = [this] { if (! filling) { read(); convert(); } };
        for (auto* t : { &pitch, &name }) { addAndMakeVisible(t); t->setFont(face(t == &pitch ? 13.f : 14.f)); t->setIndents(8, t == &pitch ? 4 : 6); t->setSelectAllWhenFocused(true); t->setEscapeAndReturnKeysConsumed(true); t->setColour(TextEditor::backgroundColourId, paper); t->setColour(TextEditor::textColourId, white); t->setColour(TextEditor::outlineColourId, pale); t->setColour(TextEditor::focusedOutlineColourId, red); t->setColour(TextEditor::highlightColourId, red.withAlpha(.3f)); t->setColour(TextEditor::highlightedTextColourId, white); t->setColour(CaretComponent::caretColourId, red); t->onEscapeKey = [this] { showSettings(); giveAwayKeyboardFocus(); }; }
        pitch.setInputRestrictions(8); pitch.setTooltip("The note in the recording. It is found for you. To correct it, type a note such as F2, or a frequency such as 87.3, and empty it to go back"); pitch.onReturnKey = [this] { giveAwayKeyboardFocus(); }; pitch.onFocusLost = [this] { typedPitch(); };
        half.setTooltip("One octave down: two cycles in every frame"); twice.setTooltip("One octave up: half as much in every frame. Use it if the wavetable plays an octave too high"); half.onClick = [this] { octave(.5f); }; twice.onClick = [this] { octave(2); };
        name.setInputRestrictions(60); name.onTextChange = [this] { m().name = name.getText(); dress(); }; name.onReturnKey = [this] { keep(); giveAwayKeyboardFocus(); };
        playRec.setTooltip("Hear the part of the recording that is used"); playTab.setTooltip("Hear the wavetable, moving from the first frame to the last"); playRec.onClick = [this] { listen(1); }; playTab.onClick = [this] { listen(2); };
        save.setTooltip("Adds it to the User bank, where every copy of Crimson can find it"); save.onClick = [this] { keep(); }; exporter.setTooltip("Save a WAV anywhere. It opens as a wavetable in Crimson, Serum, Vital and others"); exporter.onClick = [this] { exportIt(); }; folder.setTooltip("Shows the User bank's folder"); folder.onClick = [] { Crimson::library().revealToUser(); };
        close.onClick = [this] { proc.listenTo(nullptr, 0); setVisible(false); };
    }
    ~MakerEditor() override { stopTimer(); proc.listenTo(nullptr, 0); }
    void visibilityChanged() override { if (isVisible()) startTimerHz(30); else if (proc.hearing.load() != 0) proc.listenTo(nullptr, 0); }
    void open(int o) { osc = o; note_({}); peaksOf = nullptr; showSettings(); dress(); startTimerHz(30); show(o); }
    void note_(const String& t, bool bad = false) { say = t; sayBad = bad; tipLife = 240; repaint(sayArea()); }
    Rectangle<int> sayArea() const { return { 420, 488, 400, 34 }; }
    bool ready() const { return m().result != nullptr && m().result->table != nullptr; }
    void dress() {
        const bool r = ready(); for (auto* b : { &playRec, &playTab, &exporter, &half, &twice }) b->setEnabled(r); save.setEnabled(r && name.getText().trim().isNotEmpty()); for (auto& u : use) { u.setEnabled(r); u.setAlpha(r ? 1.f : .45f); } for (auto* b : { &playRec, &playTab, &exporter, &half, &twice, &save }) b->setAlpha(b->isEnabled() ? 1.f : .45f);
        const auto lit = [](TextButton& b, bool on) { b.setColour(TextButton::buttonColourId, on ? red : paper); b.setColour(TextButton::textColourOffId, on ? onRed : ink); }; lit(motion, moving); lit(clean, cleanFirst); const int h = proc.hearing.load(); lit(playRec, h == 1); lit(playTab, h == 2); playRec.setButtonText(h == 1 ? "Stop" : "Play original"); playTab.setButtonText(h == 2 ? "Stop" : "Play wavetable");
        const int st = proc.tape.state.load(); grabIt.setButtonText(! FXONLY ? "Use this sound" : st == 1 ? "Cancel" : st == 2 ? "Stop" : "Record"); const bool call = m().source == nullptr || (FXONLY && (st == 1 || st == 2)); lit(grabIt, call); const bool whole = r && m().result->method == 4; for (auto* b : { &frames, &phases, &level, &spread }) { b->setEnabled(! whole); b->setAlpha(whole ? .4f : 1.f); } pitch.setEnabled(! whole); pitch.setAlpha(whole ? .4f : 1.f); if (whole) for (auto* b : { &half, &twice }) { b->setEnabled(false); b->setAlpha(.45f); }
    }
    void showSettings() {
        filling = true; const auto& s = m().set; method.setSelectedId(s.method + 1, dontSendNotification); const int f[9] = { 0, 256, 128, 64, 32, 16, 8, 4, 1 }; for (int i = 0; i < 9; ++i) if (f[i] == s.frames) frames.setSelectedId(i + 1, dontSendNotification); phases.setSelectedId(s.phase + 1, dontSendNotification); level.setSelectedId(s.level + 1, dontSendNotification); spread.setSelectedId(s.spread + 1, dontSendNotification);
        if (! name.hasKeyboardFocus(true)) name.setText(m().name, dontSendNotification); if (! pitch.hasKeyboardFocus(true)) { String t; if (ready() && m().result->method != 4) { const auto& r = *m().result; const int c = WaveMaker::centsOff(r.root); t = WaveMaker::noteName(r.root) + (std::abs(c) > 2 ? " " + String(c > 0 ? "+" : "") + String(c) : String()); } pitch.setText(t, dontSendNotification); } filling = false; repaint();
    }
    void read() { auto& s = m().set; const int f[9] = { 0, 256, 128, 64, 32, 16, 8, 4, 1 }; s.method = method.getSelectedId() - 1; s.frames = f[jlimit(0, 8, frames.getSelectedId() - 1)]; s.phase = phases.getSelectedId() - 1; s.level = level.getSelectedId() - 1; s.spread = spread.getSelectedId() - 1; }
    // a note such as F#2 or Bb1 +12, or a frequency
    static float hzOf(const String& text) {
        const String t = text.trim().toLowerCase(); if (t.isEmpty()) return 0; static const int semi[7] = { 9, 11, 0, 2, 4, 5, 7 }; const juce_wchar c = t[0]; if (c < 'a' || c > 'g') { const float hz = t.getFloatValue(); return hz >= 10 && hz <= 5000 ? hz : 0.f; }
        int k = semi[(int) (c - 'a')], at = 1; if (t[at] == '#') { ++k; ++at; } else if (t[at] == 'b') { --k; ++at; } const String rest = t.substring(at); if (! rest.containsAnyOf("0123456789")) return 0; const int oct = rest.getIntValue(); const String cents = rest.fromFirstOccurrenceOf(" ", false, false).removeCharacters("+ "); if (oct < -1 || oct > 8) return 0; return 440 * std::exp2((k + (oct + 1) * 12 - 69 + cents.getIntValue() / 100.f) / 12.f);
    }
    void typedPitch() { if (filling) return; const String t = pitch.getText(); const float hz = hzOf(t); auto& s = m().set; if (t.trim().isEmpty()) { s.pitchHz = 0; s.pitchTimes = 1; convert(); return; } if (hz > 0 && ready() && std::abs(1200 * std::log2(hz / m().result->root)) > 3) { s.pitchHz = hz; s.pitchTimes = 1; convert(); return; } if (hz <= 0) note_("Type a note such as F2, or a frequency such as 87.3", true); showSettings(); }
    void octave(float by) { auto& s = m().set; if (! ready()) return; const float next = m().result->root * by; if (next < 15 || next > 2500) { note_("That is as far as it goes", true); return; } if (s.pitchHz > 0) s.pitchHz *= by; else s.pitchTimes *= by; convert(); }
    // ---- where the sound comes from ----
    void submit(MakeJob j) { worker.add(std::move(j)); startTimerHz(30); repaint(); }
    void convert() { if (m().source == nullptr) return; MakeJob j; j.source = m().source; j.heard = m().heard; j.set = m().set; j.file = m().file; submit(std::move(j)); }
    void capture() { MakeJob j; j.kind = 2; static const int notes[4] = { 24, 36, 48, 60 }; static const double secs[4] = { 1, 2, 4, 8 }; static const int fxs[3] = { 1, 0, 2 }; j.note = notes[jlimit(0, 3, m().note - 1)]; j.secs = secs[jlimit(0, 3, m().length - 1)]; j.twin = proc.makeTwin(fxs[jlimit(0, 2, m().effects - 1)]); if (m().source != nullptr && m().source->own) { j.set = m().set; j.set.start = j.set.end = -1; } j.name = proc.presetPath().isEmpty() ? String("My sound") : File(proc.presetPath()).getFileNameWithoutExtension(); note_("Playing one note of your sound..."); submit(std::move(j)); }
    void openThis(const File& f) { MakeJob j; j.kind = 1; j.file = f; j.name = f.getFileNameWithoutExtension(); note_("Opening " + f.getFileName() + "..."); submit(std::move(j)); }
    void batch(const Array<File>& f, const File& to) { MakeJob j; j.kind = 3; j.files = f; j.folder = to; submit(std::move(j)); }
    void browse() { Component::SafePointer<MakerEditor> safe(this); chooser = std::make_unique<FileChooser>("Choose a sound", File(), "*.wav;*.aif;*.aiff;*.flac"); chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe](const FileChooser& fc) { if (safe != nullptr && fc.getResult().existsAsFile()) safe->openThis(fc.getResult()); }); }
    void record() { const int st = proc.tape.state.load(); if (st == 1 || st == 2) proc.stopTape(); else { proc.listenTo(nullptr, 0); worker.cancel(); proc.startTape(); note_("Now play one long, low note"); } dress(); repaint(); }
    void takeTape() { // the recorder has finished
        auto& t = proc.tape; AudioBuffer<float> b; double sr; { const ScopedLock l(proc.getCallbackLock()); const int n = t.size.load(); float* d[2] = { t.L.data(), t.R.data() }; b.setSize(2, 0); AudioBuffer<float> view(d, 2, jmax(0, n)); sr = t.sr; b.makeCopyOf(view); t.state = 0; }
        auto s = WaveSource::from(b, b.getNumSamples(), sr, "Recording"); { std::vector<float> a, c; const ScopedLock l(proc.getCallbackLock()); t.L.swap(a); t.R.swap(c); t.size = 0; } if (s == nullptr) { note_("That was too short. Try again", true); dress(); return; }
        MakeJob j; j.source = s; j.name = "Recording"; note_("Listening to the recording..."); submit(std::move(j)); dress();
    }
    bool isInterestedInFileDrag(const StringArray& f) override { return SpectralEditor::accepts(f); } void fileDragEnter(const StringArray&, int, int) override { inside = true; repaint(); } void fileDragExit(const StringArray&) override { inside = false; repaint(); } void filesDropped(const StringArray& f, int, int) override { inside = false; openThis(File(f[0])); repaint(); }
    // ---- what to do with it ----
    void listen(int what) { const int h = proc.hearing.load(); if (h == what) proc.listenTo(nullptr, 0); else if (ready()) proc.listenTo(m().result, what, h != 0); dress(); }
    File keep() {
        if (! ready()) return {}; auto& k = m(); const String wanted = File::createLegalFileName(name.getText().trim()); if (k.saved.existsAsFile() && k.savedAs == wanted && k.savedOf == k.result) { note_("Saved in the User bank as " + k.saved.getFileNameWithoutExtension()); return k.saved; }
        bool elsewhere = false; for (int o = 0; o < 4; ++o) elsewhere = elsewhere || proc.state.state.getProperty(Crimson::slot("user", o)).toString() == k.saved.getFullPathName(); // a table that is already in use is left alone
        const File to = k.saved.existsAsFile() && k.savedAs == wanted && ! elsewhere ? k.saved : Crimson::freeName(Crimson::library(), wanted); if (! WaveMaker::write(to, *k.result->table)) { note_("Couldn't save in " + to.getParentDirectory().getFullPathName(), true); return {}; }
        k.saved = to; k.savedAs = wanted; k.savedOf = k.result; note_(FXONLY ? "Saved as " + to.getFileNameWithoutExtension() + ". In Crimson it is in the User bank" : "Saved in the User bank as " + to.getFileNameWithoutExtension()); return to;
    }
    void putOn(int o) {
        const File f = keep(); if (f == File()) return; proc.listenTo(nullptr, 0); const auto r = m().result; const bool swept = moving && r->frames > 1 && r->moved >= 1.5f; if (cleanFirst) { proc.savePreset(Crimson::presetRoot().getChildFile("Before wavetable.crimson")); proc.initPatch(); if (o > 0) { auto* q = proc.s.param[(size_t) oscBase(0) + 7]; q->setValueNotifyingHost(0); } }
        const bool own = r->source->own; proc.useTable(o, f, r->seconds(), swept, own ? r.get() : nullptr); const int semi = own ? Crimson::semisFor(*r) : 0; cleanFirst = false; onUse(); dress(); note_(String("On oscillator ") + String::charToString((juce_wchar) ('A' + o)) + (semi != 0 ? ", with Semi at " + String(semi) + " to stay in tune" : ". Play a note to hear it"));
    }
    void exportIt() {
        if (! ready()) return; auto r = m().result; Component::SafePointer<MakerEditor> safe(this); chooser = std::make_unique<FileChooser>("Export wavetable", File::getSpecialLocation(File::userDocumentsDirectory).getChildFile(File::createLegalFileName(name.getText().trim().isEmpty() ? String("My wavetable") : name.getText().trim()) + ".wav"), "*.wav");
        chooser->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [safe, r](const FileChooser& fc) { if (safe == nullptr || fc.getResult() == File()) return; const File f = fc.getResult().withFileExtension("wav"); safe->note_(WaveMaker::write(f, *r->table) ? "Exported " + f.getFileName() : String("Couldn't save there"), ! f.existsAsFile()); });
    }
    // ---- keeping up with the worker, the recorder and the player ----
    void finish(MakeJob& j) {
        if (j.kind == 3) { if (onBatch) onBatch(j.done, j.folder); return; } if (j.serial != worker.serial.load()) return; if (j.error.isNotEmpty() && j.result == nullptr) { note_(j.error, true); if (j.source != nullptr && j.source != m().source) { m().source = j.source; m().heard = j.heard; m().result = nullptr; m().set = j.set; } showSettings(); dress(); return; } if (j.result == nullptr) return;
        auto& k = m(); const bool fresh = j.source != k.source; k.source = j.source; k.heard = j.heard; k.result = j.result; k.set = j.set; if (fresh) { k.file = j.file; const bool typed = j.source->own && k.wasOwn && k.name.isNotEmpty() && k.name != k.given; if (! typed) { k.name = k.given = j.name; name.setText(k.name, dontSendNotification); k.saved = File(); } k.wasOwn = j.source->own; note_({}); }
        const int h = proc.hearing.load(); if (h != 0) { if (fresh) proc.listenTo(nullptr, 0); else proc.listenTo(k.result, h, true); } showSettings(); dress(); repaint();
    }
    void timerCallback() override {
        MakeJob j; while (worker.take(j)) { finish(j); j = {}; } const int st = proc.tape.state.load(); if (isVisible() && st == 3) takeTape(); if (! isVisible()) { if (worker.busy.load() == 0) stopTimer(); return; }
        if (st != tapeWas) { tapeWas = st; if (st == 2) note_({}); dress(); repaint(); } if (st == 2 && proc.tape.size.load() != tapeSize) { tapeSize = proc.tape.size.load(); repaint(wave.getSmallestIntegerContainer()); }
        const float p = worker.busy.load() > 0 ? worker.progress.load() : -1; if (p != shownProgress) { shownProgress = p; repaint(wave.getSmallestIntegerContainer()); } const float c = proc.hearAt.load(); if (c != cursor) { cursor = c; repaint(wave.getSmallestIntegerContainer()); repaint(look.getSmallestIntegerContainer()); } const int h = proc.hearing.load(); if (h != hearWas) { hearWas = h; dress(); }
        if (tipLife > 0 && --tipLife == 0) { say = {}; repaint(sayArea()); }
    }
    // ---- choosing the part to use ----
    float partA() const { return grab > 0 ? dragA : ready() ? float(m().result->from / m().source->x.size()) : 0.f; } float partB() const { return grab > 0 ? dragB : ready() ? float(m().result->to / m().source->x.size()) : 1.f; } float atX(float x) const { return jlimit(0.f, 1.f, (x - wave.getX()) / wave.getWidth()); } float toX(float p) const { return wave.getX() + p * wave.getWidth(); }
    bool canTrim() const { return ready() && m().result->method != 4 && m().source != nullptr && proc.tape.state.load() == 0; }
    int edgeAt(juce::Point<float> p) const { if (! canTrim() || ! wave.expanded(8, 0).contains(p)) return 0; const float a = std::abs(p.x - toX(partA())), b = std::abs(p.x - toX(partB())); if (jmin(a, b) < 9) return a < b ? 1 : 2; return p.x > toX(partA()) && p.x < toX(partB()) && partB() - partA() < .995f ? 3 : 4; }
    float grabAt = 0, grabA = 0, grabB = 0; void mouseMove(const MouseEvent& e) override { const int k = edgeAt(e.position); setMouseCursor(k == 1 || k == 2 ? MouseCursor::LeftRightResizeCursor : k == 3 ? MouseCursor::DraggingHandCursor : k == 4 ? MouseCursor::IBeamCursor : MouseCursor::NormalCursor); }
    void mouseDown(const MouseEvent& e) override { giveAwayKeyboardFocus(); if (m().source == nullptr && wave.contains(e.position) && proc.tape.state.load() == 0) { browse(); return; } const int k = edgeAt(e.position); dragA = grabA = partA(); dragB = grabB = partB(); grab = k; grabAt = atX(e.position.x); }
    void mouseDrag(const MouseEvent& e) override { if (grab == 0) return; const float x = atX(e.position.x), least = jmin(1.f, float(m().source->sr * .02 / m().source->x.size())); if (grab == 1) dragA = jlimit(0.f, jmax(0.f, dragB - least), x); if (grab == 2) dragB = jlimit(jmin(1.f, dragA + least), 1.f, x); if (grab == 3) { const float d = jlimit(-grabA, 1 - grabB, x - grabAt); dragA = grabA + d; dragB = grabB + d; } if (grab == 4 && e.getDistanceFromDragStart() > 3) { dragA = jmin(x, grabAt); dragB = jmax(x, grabAt); if (dragB - dragA < least) dragB = jmin(1.f, dragA + least); } repaint(wave.expanded(8).getSmallestIntegerContainer()); }
    void mouseUp(const MouseEvent&) override { if (grab == 0) return; const float a = dragA, b = dragB; const bool moved = std::abs(a - grabA) + std::abs(b - grabB) > .0005f; grab = 0; if (moved) { m().set.start = a; m().set.end = b; convert(); } }
    void mouseDoubleClick(const MouseEvent& e) override { if (canTrim() && wave.contains(e.position)) { m().set.start = m().set.end = -1; convert(); } }
    void resized() override {
        close.setBounds(getWidth() - 86, 15, 66, 24); openFile.setBounds(getWidth() - 184, 15, 90, 24); grabIt.setBounds(22, 52, 132, 27); tapePoint.setBounds(162, 52, 130, 27); note.setBounds(162, 52, 64, 27); length.setBounds(232, 52, 104, 27); effects.setBounds(342, 52, 110, 27);
        int y = 242; for (auto* b : { static_cast<Component*>(&method), static_cast<Component*>(&pitch), static_cast<Component*>(&frames), static_cast<Component*>(&phases), static_cast<Component*>(&level), static_cast<Component*>(&spread) }) { b->setBounds(446, y, b == &pitch ? 66 : 120, 25); y += 38; } half.setBounds(515, 280, 25, 25); twice.setBounds(541, 280, 25, 25);
        playRec.setBounds(588, 434, 112, 28); playTab.setBounds(706, 434, 112, 28); name.setBounds(70, 490, 176, 30); save.setBounds(252, 490, 70, 30); exporter.setBounds(328, 490, 84, 30); for (int i = 0; i < 3; ++i) use[i].setBounds(22 + i * 102, 540, 96, 36); motion.setBounds(340, 544, 170, 28); clean.setBounds(518, 544, 120, 28); folder.setBounds(FXONLY ? 22 : 728, 544, 90, 28);
    }
    void scan() { // the highest and lowest point in every column of the picture
        const void* now = m().source.get(); if (now == peaksOf) return; peaksOf = now; peaks.assign((size_t) wave.getWidth(), { 0.f, 0.f }); if (now == nullptr) return; const auto& x = m().source->x; float top = 1e-6f; for (float v : x) top = jmax(top, std::abs(v)); const double per = x.size() / (double) peaks.size();
        for (size_t c = 0; c < peaks.size(); ++c) { float lo = 1, hi = -1; for (size_t i = (size_t) (c * per), e = jmin(x.size(), jmax(i + 1, (size_t) ((c + 1) * per))); i < e; ++i) { lo = jmin(lo, x[i]); hi = jmax(hi, x[i]); } peaks[c] = lo <= hi ? std::make_pair(lo / top, hi / top) : std::make_pair(0.f, 0.f); }
    }
    void heading(Graphics& g, const String& t, Rectangle<float> r) const { g.setColour(paper); g.fillRoundedRectangle(r, 8); g.setColour(grey); g.setFont(face(11.f, true)); g.drawText(t, r.reduced(12, 7), Justification::topLeft); }
    void paintWave(Graphics& g) {
        const int st = proc.tape.state.load(); const float mid = wave.getCentreY() + 4, tall = wave.getHeight() * .5f - 16; g.setColour(paper); g.fillRoundedRectangle(wave, 8); if (inside) { g.setColour(red.withAlpha(.16f)); g.fillRoundedRectangle(wave, 8); g.setColour(red); g.drawRoundedRectangle(wave.reduced(1), 8, 1.5f); }
        const auto centred = [&](const String& big, const String& little) { g.setColour(white); g.setFont(face(16.f, true)); g.drawText(big, wave.withTrimmedBottom(54).withTrimmedTop(20), Justification::centred); g.setColour(grey); g.setFont(face(13.f)); g.drawFittedText(little, wave.withTrimmedTop(58).reduced(60, 2).toNearestInt(), Justification::centredTop, 2); };
        if (st == 1) { centred("Waiting for sound", "Play one long, low note on this mixer track. Recording starts by itself"); return; }
        if (st == 2) { const auto& t = proc.tape; const int n = jmin(t.size.load(), (int) t.L.size()); const double span = jmax(t.sr * 4, (double) n), per = span / wave.getWidth(); Path p; for (int c = 0; c < (int) wave.getWidth() && (c + 1) * per < n; ++c) { float hi = 0; const int step = jmax(1, int(per / 64)); for (int i = int(c * per); i < int((c + 1) * per); i += step) hi = jmax(hi, std::abs(t.L[(size_t) i]), std::abs(t.R[(size_t) i])); hi = jmin(1.f, hi); p.addRectangle(wave.getX() + c, mid - hi * tall - .5f, 1.f, hi * tall * 2 + 1); } g.setColour(red); g.fillPath(p); g.fillEllipse(wave.getX() + 12, wave.getY() + 9, 9, 9); g.setColour(white); g.setFont(face(13.f)); g.drawText("Recording  " + String(n / t.sr, 1) + " s.  Stops by itself when it goes quiet", wave.reduced(28, 5), Justification::topLeft); return; }
        if (m().source == nullptr) { if (worker.busy.load() > 0) { bar(g); return; } centred(FXONLY ? "Press Record, or drop a sound here" : "Press Use this sound, or drop a sound here", "Best results: one held note, C1 to C3, 1 to 4 seconds, dry, loud but not clipping"); return; }
        scan(); const float a = toX(partA()), b = toX(partB()); Path in, out; for (size_t c = 0; c < peaks.size(); ++c) { const float x = wave.getX() + c; (x >= a && x < b ? in : out).addRectangle(x, mid - peaks[c].second * tall - .4f, 1.f, (peaks[c].second - peaks[c].first) * tall + .8f); } g.setColour(grey.withAlpha(.35f)); g.fillPath(out); g.setColour(red.withAlpha(.1f)); g.fillRect(a, wave.getY(), b - a, wave.getHeight()); g.setColour(red.withAlpha(.85f)); g.fillPath(in);
        if (ready() && m().result->method != 4 && m().result->pitch.found) { // the note it heard, over time
            const auto& p = m().result->pitch; Path line; bool pen = false; const double len = (double) m().source->x.size(); for (size_t f = 0; f < p.hz.size(); ++f) { const float x = toX(float((f * p.hop + p.mid) / len)); if (p.clear[f] < .5f || p.level[f] < .02f || x < a || x > b) { pen = false; continue; } const float y = jlimit(wave.getY() + 4, wave.getBottom() - 4, mid - 12 * std::log2(p.hz[f] / p.root) * 7); if (pen) line.lineTo(x, y); else line.startNewSubPath(x, y); pen = true; } g.setColour(white.withAlpha(.75f)); g.strokePath(line, PathStrokeType(1.4f));
        }
        if (canTrim()) for (float x : { a, b }) { g.setColour(cyan); g.fillRect(x - 1, wave.getY(), 2.f, wave.getHeight()); g.fillRoundedRectangle(x - 4, wave.getCentreY() - 12, 8, 24, 3); g.setColour(onRed.withAlpha(.8f)); g.fillRect(x - .5f, wave.getCentreY() - 6, 1.f, 12.f); }
        if (cursor >= 0) { g.setColour(white); g.fillRect(a + cursor * (b - a) - .75f, wave.getY(), 1.5f, wave.getHeight()); }
        g.setColour(grey); g.setFont(face(11.5f)); g.drawText(m().source->name + "   " + String(m().source->seconds(), 2) + " s", wave.reduced(12, 5), Justification::topLeft); if (canTrim()) g.drawText("Drag the edges to choose the part to use. Double-click for auto", wave.reduced(12, 5), Justification::topRight); if (worker.busy.load() > 0) bar(g);
    }
    void bar(Graphics& g) const { const Rectangle<float> r(wave.getX() + 8, wave.getBottom() - 9, wave.getWidth() - 16, 4); g.setColour(pale); g.fillRoundedRectangle(r, 2); g.setColour(red); g.fillRoundedRectangle(r.withWidth(jmax(6.f, r.getWidth() * jlimit(0.f, 1.f, worker.progress.load()))), 2); }
    void paintLook(Graphics& g) { // every frame, back to front, with the one being heard picked out
        heading(g, "WAVETABLE", look); if (! ready()) { g.setColour(grey); g.setFont(face(13.f)); g.drawText("Nothing here yet", look, Justification::centred); return; } const auto& r = *m().result; const auto& t = *r.table; g.setColour(grey); g.setFont(face(11.5f)); g.drawText(r.frames == 1 ? String("1 frame") : String(r.frames) + " frames", look.reduced(12, 7), Justification::topRight);
        const auto box = look.reduced(14, 12).withTrimmedTop(18); const float w = box.getWidth() * .78f, h = box.getHeight() * .16f; const auto line = [&](float z) { Path p; const float x0 = box.getX() + z * (box.getWidth() - w), y0 = box.getBottom() - h - z * (box.getHeight() - 2 * h); for (int i = 0; i <= 150; ++i) { const float y = y0 - t.get(z, 2, i / 151.f) * h, x = x0 + w * i / 150.f; if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y); } return p; };
        const int layers = jmin(22, jmax(1, r.frames)); for (int k = layers; --k >= 0;) { const float z = layers > 1 ? k / float(layers - 1) : .5f; g.setColour(red.interpolatedWith(cyan, z).withAlpha(layers == 1 ? 1.f : .4f + .4f * (1 - z))); g.strokePath(line(z), PathStrokeType(1.2f)); } if (proc.hearing.load() != 0 && cursor >= 0 && layers > 1) { g.setColour(white); g.strokePath(line(cursor), PathStrokeType(2.f)); }
    }
    void paint(Graphics& g) override {
        g.setColour(card); g.fillRoundedRectangle(getLocalBounds().toFloat(), 10); g.setColour(pale); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f), 10, 1.f); g.setColour(white); g.setFont(face(17.f, true)); g.drawText("Make a wavetable", 22, 14, 300, 26, Justification::centredLeft);
        g.setColour(grey); g.setFont(face(12.f)); g.drawText(FXONLY ? "Turns whatever plays on this mixer track into a wavetable for Crimson" : "Turns the sound you have made, or any recording, into a wavetable", FXONLY ? 306 : 466, 52, FXONLY ? 510 : 354, 27, Justification::centredLeft);
        if (g.clipRegionIntersects(wave.expanded(8).getSmallestIntegerContainer())) paintWave(g); if (g.clipRegionIntersects(look.getSmallestIntegerContainer())) paintLook(g);
        heading(g, "SOUND CHECK", sheet); heading(g, "SETTINGS", knobs); if (! ready()) { g.setColour(grey); g.setFont(face(13.f)); g.drawFittedText("Advice about your recording shows up here:\nits note, brightness, length, noise and level.", sheet.reduced(20).toNearestInt(), Justification::centred, 4); }
        else { float y = sheet.getY() + 27; for (auto& c : m().result->checks) { const Colour col = c.grade == 0 ? Colour(0xff2f9e62) : c.grade == 1 ? Colour(0xffc98a12) : Colour(0xffd3313f); const Rectangle<float> dot(sheet.getX() + 12, y + 8, 15, 15); g.setColour(col); g.fillEllipse(dot); g.setColour(Colours::white); const auto q = dot.getCentre(); Path p; if (c.grade == 0) { p.startNewSubPath(q.x - 3.2f, q.y + .2f); p.lineTo(q.x - .8f, q.y + 2.6f); p.lineTo(q.x + 3.4f, q.y - 2.4f); g.strokePath(p, PathStrokeType(1.7f)); } else { g.fillRoundedRectangle(q.x - .95f, q.y - 4.2f, 1.9f, 5.4f, .9f); g.fillEllipse(q.x - 1.1f, q.y + 2.2f, 2.2f, 2.2f); }
            g.setColour(white); g.setFont(face(12.5f, true)); g.drawText(c.title, Rectangle<float>(sheet.getX() + 36, y, 74, 31), Justification::centredLeft); g.setColour(ink); g.setFont(face(12.f)); g.drawFittedText(c.text, Rectangle<float>(sheet.getX() + 110, y, sheet.getWidth() - 118, 31).toNearestInt(), Justification::centredLeft, 2, .9f); y += 32; } }
        g.setColour(ink); g.setFont(face(12.5f)); const char* rows[6] = { "Method", "Note", "Frames", "Phases", "Level", "Order" }; for (int i = 0; i < 6; ++i) g.drawText(rows[i], 382, 242 + i * 38, 62, 25, Justification::centredLeft); g.drawText("Name", 22, 490, 46, 30, Justification::centredLeft);
        g.setColour(pale); g.fillRect(22, 530, 796, 1); g.setColour(sayBad ? Colour(0xffd3313f) : cyan); g.setFont(face(13.f)); g.drawFittedText(say, sayArea(), Justification::centredLeft, 2, .9f); if (FXONLY) { g.setColour(grey); g.setFont(face(12.5f)); g.drawText("Saved wavetables appear in the Crimson synth, under User in the table browser", 124, 544, 690, 28, Justification::centredLeft); }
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
        using Section = std::pair<const char*, const char*>; const std::vector<Section> forEffect = {
        { "Quick start", "Put Crimson FX on any mixer track. Every effect starts turned down, so nothing changes until you turn something up.\nTurn up Mix on an effect to hear it. Distortion uses Drive, and the compressor uses Amount. The Mix knob at the top blends the whole chain with the untouched sound, and Gain sets the volume, with no change in the middle.\nTo store your settings, click Save. Effect presets have their own folder, separate from the synth's." },
        { "Effects", "The bar at the top is the order your sound goes through. Drag an effect to move it, or click it to switch it off.\nFor bitcrushing, turn Bits down or Crush up on the distortion.\nLow cut and High cut on the delay and reverb choose which part of the sound echoes.\nColour tunes any sound to a key or chord, so noise and drums become musical. Pick the key and scale, then turn up Mix." },
        { "Make wavetables", "Click Make wavetable at the top, then Record, and play one long, low note on this mixer track. Recording starts when sound arrives and stops when it goes quiet. You can drop an audio file on the window instead.\nThe sound check tells you how well it will work. Best is a single held note between C1 and C3, 1 to 4 seconds long, dry, and loud without clipping. Turn off reverb and delay first, because they blur one frame into the next. Chords don't work well.\nClick Play original and Play wavetable to compare them. If the wavetable is an octave off, click /2 or x2.\nSave puts it in the User bank of the Crimson synth. Export saves a WAV that opens in other wavetable synths such as Serum and Vital." },
        { "Stereo", "Most effects keep a sound as wide as it came in, so a mono track stays mono. Press Stereo at the top to spread it across left and right, and use the knob above it to set how wide. Bass stays in the middle, and it still sounds right on a mono speaker." },
        { "LFOs", "There are six, two on each card. Click a tab to see one, or drag the tab onto any knob.\nPick a shape, or Draw your own. Set a tempo sync and the LFO follows your song, so it lands in the same place every time you press play." },
        { "Level", "Level follows how loud the incoming sound is. Drag the Level button onto a knob so the sound moves its own effects: add Drive on loud hits, or drag the ring down on a reverb's Mix so it ducks out of the way and swells in the gaps." },
        { "Modulation", "Drag a Drag button, Level, or M1 to M4 for macros, onto any knob or dropdown.\nDrag the outer ring of the knob to set the amount. Right-click for bipolar, unipolar up or down, or to remove it.\nEach control takes up to four sources at once, and their movements add together. The Matrix tab lists every connection and lets you reshape each one." },
        { "Skins", "The four coloured dots under the name change the colour, and the half circle beside them switches between light and dark. Your choice is shared with the Crimson synth." } };
        const std::vector<Section> forSynth = {
        { "Quick start", "Play the keyboard at the bottom, or MIDI from your music software.\nClick Init twice for a clean saw wave to build from. Click the preset name at the top to browse your presets, or use the arrows beside it to step through them.\nTo store a sound, click Save, choose a bank, type a name and press Enter. Right-click a preset to rename, move or delete it.\nDrag knobs up or down. Hover over a macro or the Gain knob to see its value.\nDrag the bottom-right corner to resize the window." },
        { "Oscillators", "A, B and C sit on the Synth tab. Turn up Level to hear one. The dropdown beside its name picks the type:\nWavetable: click the table name to browse, or Edit to draw your own. Position moves through the table and Warp changes its shape.\nWarps marked Other use another oscillator, even one with Level at zero: A listens to B, and B and C listen to A. Other 2 makes A and B listen to C, and C listen to B.\nSpectral: reshapes the harmonics of a table or sample. Click the display for the full editor. Its knobs can be modulated too: drag an LFO up onto them.\nSample: plays a sample across the keys. Granular: plays it as many tiny overlapping pieces.\nSemi tunes in semitones and Fine in cents. Phase slides the wave along its cycle, which you hear when something moves it. Right-click Semi for Harmonics and Ratio tuning.\nUnison stacks copies and Detune spreads them. The last dropdown chooses which filter it goes to." },
        { "Wavetable banks", "Simple Shapes holds the basics, Complex Tables holds evolving harmonic sounds, Gritty Tables holds growls, screeches and dirty basses, and User holds your own.\nHover to preview, click to use, double-click to use and close. Import adds wavetables, and turns ordinary recordings into wavetables.\nIn User, click Open folder and put folders of tables inside. Each one shows up as its own bank." },
        { "Make wavetables", "Click Make on an oscillator. Use this sound plays one clean note of the sound you have built, filters and effects included, and turns it into a wavetable. Or click Load audio, or drop a recording onto an oscillator. To record another plugin, put Crimson FX on its mixer track.\nThe sound check tells you how well a recording will work. Best is a single held note between C1 and C3, 1 to 4 seconds long, dry, and loud without clipping. Reverb and delay blur one frame into the next, and chords don't work well.\nDrag the edges of the recording to choose the part to use. Click Play original and Play wavetable to compare them. If the wavetable is an octave off, click /2 or x2, or type the note.\nUse on A, B or C saves the table to the User bank and loads it. Move like the original adds an LFO that sweeps through it in the time the recording took. Clear the rest resets everything else, so your filters and effects are not applied twice.\nExport saves a WAV that opens in other wavetable synths such as Serum and Vital. To export any other table, click Edit, then Export." },
        { "Filters", "F1, F2 and F3 switch between the three filters. Drag on the graph to set cutoff and resonance.\nPick Draw to make your own filter. Draw two shapes, A and B, and the Reso knob (now called A to B) morphs between them. Put an LFO on it to animate the filter. Reset puts cutoff and resonance back.\nOn comb filters, Reset becomes Tune, which matches the comb to the notes you play.\nKey makes the cutoff follow the notes you play. Velocity makes it follow how hard you play.\nEnv > F1, F2 and F3 set how far envelope 2 moves each filter. F1 can feed F2 or F3, and F2 can feed F3." },
        { "Envelopes and LFOs", "Envelope 1 shapes the volume and 2 shapes the filters. 3 and 4 are free to assign. Drag the points to shape them.\nEvery note has its own envelopes. On effects, which all notes share, they start with the first key and run until every key is up. Gain is the exception: it follows each note.\nTo curve an envelope or LFO, hold a line on its graph and drag up or down. Double-click a line to straighten it.\nThere are six LFOs, two on each card. Click a tab to see one, or drag the tab straight onto a control.\nEach LFO has a shape, a target, tempo sync and a mode. Draw opens the curve editor.\nRetrig restarts with each note, One Shot runs once, and Free keeps running between notes.\nThe Chaos shapes wander without ever repeating. Lorenz flips between two sides, and Rossler circles with sudden kicks.\nIn the curve editor, double-click to add or remove a point and drag a line to bend it." },
        { "Key track LFOs", "Set an LFO's third dropdown to Key Track and it runs at the pitch of the note you play instead of at a set speed. It is so fast that you hear it as tone and not as movement.\nTranspose sets how far above or below the note it runs: -12 is an octave down, and 0 is the same pitch. Tune adjusts that in cents. The display shows its speed for the last note.\nDrag it onto Phase for clean FM that stays in tune. Try a Transpose of 0, 12 or 19, and turn the ring to make it brighter.\nIt also works on Position, Warp, Level, Semi, Fine, Cutoff, Reso, Gain, Sub and Noise. On Cutoff it growls. Semi and Fine can pull the note off pitch, so use Phase when it has to stay in tune.\nAt a Transpose of -24 or lower it gives a flutter or wobble that is faster on high notes.\nIt follows bends and glides, and each note has its own. Effects are shared by all notes, so it doesn't move them." },
        { "Modulation", "Drag a Drag button, or M1 to M4 for macros, onto any knob or dropdown.\nDrag the outer ring of the knob to set the amount. Up or right is positive, down or left is negative. Hold Shift for fine control.\nRight-click for bipolar (both ways), unipolar up, unipolar down, or to remove it.\nThe bright dot on the ring shows where the control is right now. Each control takes up to four sources at once, such as an LFO and an envelope, and their movements add together. Just drag another one on. Right-click to change or remove each one, or to choose which one the ring sets.\nThin lines join each source to what it moves. Point at a knob or source to pick out its lines. Change or hide them with the Lines button on the MATRIX page." },
        { "Matrix", "Lists every connection. Click the source to change it, click the direction to switch it, drag the bar to set the amount, and click x to remove it.\nShape redraws the movement on its way to the target. Drag the little graph up or down to bend it, or click it for steps, S curves, hills and your own drawing." },
        { "Effects", "The bar at the top is the order your sound goes through. Drag an effect to move it, or click it to switch it off.\nThe Stereo button at the top spreads a mono sound across left and right, and the knob above it sets how wide.\nTurn up Mix to hear most effects. The compressor uses Amount. For bitcrushing, turn Bits down or Crush up on the distortion.\nLow cut and High cut on the delay and reverb choose which part of the sound goes into them. The dry sound is not changed.\nColour moves harmonics onto the notes of a chord or scale, for bright, musical basses. Lows under From stay untouched, Ring lets notes sustain, and Follow takes its key from what you play.\nTry the Spring reverb with short, sharp sounds." },
        { "Arp and extras", "Arp holds the arpeggiator, glide and voice settings. Poly plays chords with a separate volume envelope for every note, Mono plays one note, and Legato slides between held notes without restarting. Pick a direction, then set the speed or a tempo sync.\nExtra holds a fourth, spectral oscillator, a simple sample layer, and the sub and noise." },
        { "Spectral oscillator", "Set an oscillator's type to Spectral, then click Samples, or drop an audio file onto it and choose Play as a sample. The sample is taken apart into its frequencies, so its speed, pitch and tone can each change without touching the others.\nDrag across the picture to scrub through the sound. Click it for the full editor.\nScan sets speed and direction: 1x is normal, the middle freezes the sound and left plays backwards. Start and End choose the part that plays, and Play sets whether it loops, goes back and forth, or stops.\nTimbre shifts the character without changing the note. Two effects can run at once: try Snap to tune any sound to your notes, Bend and Spread for metallic tones, Smear to wash it out, and Vocode or Mask to shape it with another oscillator.\nEverything can be moved by LFOs, envelopes and macros." },
        { "Skins", "The four coloured dots under the Crimson name change the colour: red, blue, yellow or green. The half circle beside them switches between light and dark. Your choice is remembered for next time and never changes your sounds." },
        { "Tips", "If a sound crackles, lower Unison, use fewer Draw filters, or raise the buffer size in your music software.\nIf a modulated knob will not move, it may already be at the end of its range.\nIf there is no sound, check that an oscillator's Level, the Cutoff and Gain are up." } }; const auto& sections = FXONLY ? forEffect : forSynth;
        int y = 0, k = 0;
        for (auto& p : sections) {
            AttributedString a; a.setLineSpacing(5);
            a.append(String(p.first) + "\n", face(18.f, true), white); a.append(p.second, face(14.f), ink);
            TextLayout t; t.createLayout(a, 700); content.text.push_back(t); content.tops.push_back(y);
            auto* link = links.add(new TextButton(p.first)); addAndMakeVisible(link); link->setBounds(12, 36 + k * (sections.size() > 12 ? 28 : 34), 150, 24);
            link->onClick = [this, y] { view.setViewPosition(0, y); };
            y += (int) t.getHeight() + 38; ++k;
        }
        content.setSize(740, y); view.setViewedComponent(&content, false); view.setScrollBarsShown(true, false); view.setScrollBarThickness(9);
        view.getVerticalScrollBar().setColour(ScrollBar::thumbColourId, red);
        addAndMakeVisible(view); view.setBounds(176, 34, 750, 396);
    }
};
struct Chain : Component { // drag to reorder, click to switch on or off
    Crimson& proc; float xs[9]; static constexpr int step = 104; int held = -1; bool moved = false; float grab = 0, mouse = 0;
    Chain(Crimson& c) : proc(c) { for (int i = 0; i < 9; ++i) xs[i] = float(slotOf(i) * step); }
    static const char* name(int i) { static const char* n[9] = { "Distortion", "Chorus", "Flanger", "Phaser", "Delay", "Reverb", "Compressor", "EQ", "Colour" }; return n[i]; }
    int at(int slot) const { return (int) ((proc.chain.load() >> (4 * slot)) & 15); }
    int slotOf(int which) const { for (int i = 0; i < 9; ++i) if (at(i) == which) return i; return 0; }
    void mouseDown(const MouseEvent& e) override { held = at(jlimit(0, 8, e.x / step)); moved = false; grab = e.position.x - xs[held]; mouse = e.position.x; }
    void mouseDrag(const MouseEvent& e) override {
        if (held < 0) return; mouse = e.position.x; if (std::abs(e.getDistanceFromDragStartX()) > 5) moved = true;
        const int from = slotOf(held), to = jlimit(0, 8, int((mouse - grab + 48) / step)); if (! moved || from == to) return;
        Array<int> order; for (int i = 0; i < 9; ++i) order.add(at(i)); order.move(from, to);
        uint64 c = 0; for (int i = 0; i < 9; ++i) c |= (uint64) order[i] << (4 * i); proc.setChain(c, proc.bypass.load());
    }
    void mouseUp(const MouseEvent&) override { if (held >= 0 && ! moved) proc.setChain(proc.chain.load(), proc.bypass.load() ^ (1u << held)); held = -1; }
    uint64 seen = ~0ull;
    bool tick() { // true when it needs drawing again
        bool moving = false; for (int w = 0; w < 9; ++w) { const float goal = w == held && moved ? jlimit(0.f, 840.f, mouse - grab) : slotOf(w) * (float) step, d = goal - xs[w]; if (d == 0) continue; xs[w] = std::abs(d) < .4f ? goal : xs[w] + d * (w == held ? .8f : .35f); moving = true; }
        const uint64 now = proc.chain.load() ^ ((uint64) proc.bypass.load() << 40) ^ (held >= 0 ? 1ull << 60 : 0); const bool changed = now != seen; seen = now; return moving || changed;
    }
    void paint(Graphics& g) override {
        for (int i = 0; i < 8; ++i) { Path p; const float x = i * (float) step + 98; p.startNewSubPath(x, 11); p.lineTo(x + 4, 15); p.lineTo(x, 19); g.setColour(pale); g.strokePath(p, PathStrokeType(1.5f, PathStrokeType::curved, PathStrokeType::rounded)); }
        for (int pass = 0; pass < 2; ++pass) for (int w = 0; w < 9; ++w) {
            if ((w == held) != (pass == 1)) continue;
                        const bool on = ((proc.bypass.load() >> w) & 1) == 0; const Rectangle<float> r(xs[w] + 1, 2, 93, 26);
            if (w == held && moved) { g.setColour(red); g.drawRoundedRectangle(r.expanded(1), 6, 1.5f); }
            g.setColour(on ? field : card); g.fillRoundedRectangle(r, 5); g.setColour(on ? red : pale); g.fillEllipse(r.getX() + 9, r.getCentreY() - 2.5f, 5, 5);
            g.setColour(on ? white : grey); g.setFont(face(11.5f)); g.drawText(name(w), r.withTrimmedLeft(18).withTrimmedRight(3), Justification::centredLeft);
        }
    }
};
struct Shade : Component {
    std::function<void()> onClick;
    void paint(Graphics& g) override { g.fillAll(Colours::black); }
    void mouseDown(const MouseEvent&) override { onClick(); }
};
struct Swatch : Button { // a skin's colour; click to wear it
    int skin = 0; Swatch() : Button("") {}
    void paintButton(Graphics& g, bool over, bool) override {
        const bool on = skin == skinNow; const auto c = getLocalBounds().toFloat().getCentre(); g.setColour(Colour(dark ? skins()[(size_t) skin].night : skins()[(size_t) skin].day)); const float r = on ? 4.f : over ? 3.8f : 3.2f; g.fillEllipse(Rectangle<float>(r * 2, r * 2).withCentre(c));
        if (on) g.drawEllipse(Rectangle<float>(12, 12).withCentre(c), 1.2f);
    }
};
struct LightSwitch : Button { // half a disc: click for light or dark
    LightSwitch() : Button("") {}
    void paintButton(Graphics& g, bool over, bool) override { const auto r = Rectangle<float>(10, 10).withCentre(getLocalBounds().toFloat().getCentre()); g.setColour(over ? white : grey); g.drawEllipse(r, 1.3f); Path p; p.addPieSegment(r, 0, MathConstants<float>::pi, 0); g.fillPath(p); }
};
struct Editor : Component, Timer, DragAndDropContainer, FileDragAndDropTarget {
    SharedResourcePointer<Faces> faces; // keeps the typeface loaded
    String tip; float tipLife = 0; juce::Point<int> tipAt;
    // ---- soft, see-through lines from each source to everything it moves ----
    struct Wire { std::vector<juce::Point<float>> pts; int src = 0, id = 0, to = 0; }; // id: the route, or ROUTES + n for an LFO's own Target
    std::vector<Wire> wires; std::vector<std::pair<int, Component*>> targets; int64 wireKey = 0; float focus = 0; int focusSrc = 0, focusTo = -1, dragSrc = 0;
    static Colour wireColour(int r) { return lfoOf(r) >= 0 ? wireRed : r <= 8 ? ink : r == 9 || r >= 13 ? wireDeep : grey; }
    juce::Rectangle<float> anchor(int r) const {
        if (const int l = lfoOf(r); l >= 0) return lfoTab[l].getBounds().toFloat(); if (r <= 8) return handle[r - 1].getBounds().toFloat();
        if (r == 9 || r >= 13) return (page == 0 ? envTab[r == 9 ? 1 : r - 11] : tab[0]).getBounds().toFloat(); // off the SYNTH page, envelopes start from its tab
        if (FXONLY) return handle[8].getBounds().toFloat();
        return { 200.f + (r - 10) * 180, 718, 40, 6 }; // velocity, key and random come from the keyboard
    }
    // every source has one straight bar beside it, and each of its lines bends away from that bar
    float barOf(int r) const { return lfoOf(r) >= 0 ? 508.f : r >= 10 && r <= 12 && ! FXONLY ? 715.f : r > 8 && page == 0 ? 300.f : 57.f; }
    Wire wire(int r, Component& to, int slot, float lane) const {
        const auto from = anchor(r), box = to.getBounds().toFloat(); const auto* sl = dynamic_cast<Slider*>(&to); Wire w; w.src = r; const float bar = barOf(r) + lane, x = from.getCentreX();
        w.pts = { { x, bar < from.getY() ? from.getY() : from.getBottom() }, { x, bar } };
        const float side = slot % 2 ? 1.f : -1.f, out = (slot / 2) * 4.f;
        if (sl != nullptr) { // down or up the side of the knob, clear of its number
            const float h = box.getHeight() - (sl->getTextBoxPosition() == Slider::NoTextBox ? 0.f : 15.f), radius = jmin(box.getWidth(), h) * .5f - 1, px = box.getCentreX() + side * (radius + out); w.pts.push_back({ px, bar }); w.pts.push_back({ px, box.getY() + h * .5f });
        }
        else { const float px = box.getRight() - 6 - slot * 5.f; w.pts.push_back({ px, bar }); w.pts.push_back({ px, bar < box.getY() ? box.getY() : box.getBottom() }); }
        return w;
    }
    static void trace(Path& p, const std::vector<juce::Point<float>>& raw) { // straight runs joined by wide, easy bends
        std::vector<juce::Point<float>> q; for (auto& a : raw) if (q.empty() || q.back().getDistanceFrom(a) > .5f) q.push_back(a); if (q.size() < 2) return;
        p.startNewSubPath(q[0]); const size_t n = q.size();
        for (size_t i = 1; i + 1 < n; ++i) {
            const float in = q[i - 1].getDistanceFrom(q[i]), out = q[i].getDistanceFrom(q[i + 1]), a = jmin(26.f, in * (i == 1 ? .95f : .5f)), b = jmin(26.f, out * (i + 2 == n ? .8f : .5f)); const auto from = q[i] + (q[i - 1] - q[i]) * (a / in), to = q[i] + (q[i + 1] - q[i]) * (b / out);
            p.lineTo(from); p.cubicTo(from + (q[i] - from) * .6f, to + (q[i] - to) * .6f, to);
        }
        p.lineTo(q[n - 1]);
    }
    bool inFocus(const Wire& w) const { return w.src == focusSrc || w.to == focusTo; }
    bool linesShown() const { return proc.uiLines != 2 && shadeLevel < .03f; }
    void markWires() { for (auto& w : wires) for (size_t i = 1; i < w.pts.size(); ++i) mark(juce::Rectangle<float>(w.pts[i - 1], w.pts[i]).expanded(5).getSmallestIntegerContainer()); }
    void updateWires() {
        struct Link { int src, to, id, slot; }; std::vector<Link> links; const bool on = linesShown();
        if (on) {
            for (int i = 0; i < NUM; ++i) { int slot = 0; for (int r = i; r < ROUTES; r += NUM) if (const int from = proc.s.src[r].load()) links.push_back({ from, i, r, slot++ }); }
            static const int dest[8] = { -1, OSC + 2, 8 + 2, CUT, -1, OSC + 3, 8 + 3, GAIN }; for (int l = 0; l < LFOS; ++l) { const int d = dest[jlimit(0, 7, (int) proc.s.v(lfoP(l) + 1))]; if (d < 0) continue; int slot = 0; for (auto& k : links) slot += k.to == d; links.push_back({ lfoSource(l), d, ROUTES + l, slot }); }
        }
        const auto find = [&](int i) -> Component* { for (auto& t : targets) if (t.first == i && t.second->isVisible()) return t.second; return nullptr; };
        std::vector<int> lanes; for (int k : sourceOrder()) for (auto& l : links) if (l.src == k && find(l.to) != nullptr) { lanes.push_back(k); break; } // sources that share a bar position sit side by side
        const auto laneOf = [&](int src) { int at = 0, n = 0; for (int k : lanes) if (barOf(k) == barOf(src)) { if (k == src) at = n; ++n; } return n < 2 ? 0.f : (at - (n - 1) * .5f) * jmin(4.f, 14.f / (n - 1)); }; std::vector<Wire> next;
        for (auto& l : links) if (auto* c = find(l.to)) { Wire w = wire(l.src, *c, l.slot, laneOf(l.src)); w.id = l.id; w.to = l.to; next.push_back(std::move(w)); }
        int hoverSrc = 0, hoverTo = -1;
        if (on) { for (auto& h : handle) if (h.isVisible() && h.isMouseOver()) hoverSrc = h.lfo; for (auto& h : lfoTab) if (h.isMouseOver()) hoverSrc = h.lfo; for (auto& t : targets) if (t.second->isVisible() && t.second->isMouseOver(true)) hoverTo = t.first; }
        bool any = false; for (auto& w : next) any = any || w.src == hoverSrc || w.to == hoverTo; if (any) { focusSrc = hoverSrc; focusTo = hoverTo; }
        const float goal = any ? 1.f : 0.f; focus = std::abs(goal - focus) < .04f ? goal : focus + (goal - focus) * .35f;
        int64 key = blend(blend(91 + page, focus), fade) + (focus > 0 ? focusSrc * 131 + focusTo * 7 : 0) + jmax(0, proc.uiLines) * 100003; for (auto& w : next) for (auto& q : w.pts) key = blend(blend(key + w.src, q.x), q.y);
        if (key != wireKey) { markWires(); wires = std::move(next); markWires(); wireKey = key; }
    }
    void strokeWires(Graphics& g, bool lit) const {
        const float rest = proc.uiLines == 1 ? 0.f : .34f, a = (lit ? rest + (.75f - rest) * focus : rest * (1 - .6f * focus)) * fade; if (a < .01f) return;
        for (int src = 1; src <= SRCS; ++src) { // drawn as one shape per source, so shared stretches don't get darker
            Path line, shape; for (auto& w : wires) if (w.src == src && (focus > 0 && inFocus(w)) == lit) trace(line, w.pts); if (line.isEmpty()) continue;
            PathStrokeType(2.f, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath(shape, line, {}, 3.f); for (auto& w : wires) if (w.src == src && (focus > 0 && inFocus(w)) == lit) shape.addEllipse(Rectangle<float>(5, 5).withCentre(w.pts.back()));
            g.setColour(wireColour(src).withAlpha(a)); g.fillPath(shape);
        }
    }
    void paintWires(Graphics& g) {
        if (! linesShown()) return;
        if (! wires.empty()) cached(g, 40, wireKey, getLocalBounds(), [this](Graphics& g) { strokeWires(g, false); if (focus > 0) strokeWires(g, true); });
        if (arming && dragSrc > 0) { // while you drag, a loose end follows the mouse
            const auto from = anchor(dragSrc); const auto to = getMouseXYRelative().toFloat(); const float bar = barOf(dragSrc), x = from.getCentreX(); Path p; trace(p, { { x, bar < from.getY() ? from.getY() : from.getBottom() }, { x, bar }, { to.x, bar }, to }); g.setColour(wireColour(dragSrc).withAlpha(.6f)); g.strokePath(p, PathStrokeType(2.f, PathStrokeType::curved, PathStrokeType::rounded)); g.fillEllipse(Rectangle<float>(6, 6).withCentre(to));
        }
    }
    void paintOverChildren(Graphics& g) override {
        paintWires(g); paintDrop(g);
        if (tipLife <= 0) return;
        const float a = jmin(1.f, tipLife * 2); const Rectangle<float> r(jlimit(4.f, 826.f, tipAt.x - 65.f), jmax(4.f, tipAt.y - 32.f), 130, 24);
        g.setColour(field.withAlpha(a)); g.fillRoundedRectangle(r, 5); g.setColour(pale.withAlpha(a)); g.drawRoundedRectangle(r, 5, 1);
        g.setColour(white.withAlpha(a)); g.setFont(face(13.f)); g.drawText(tip, r, Justification::centred);
    }
    TooltipWindow tooltips { this, 650 }; Manual manual; float tabW = 44;
    static Rectangle<int> tabRect(int t) { if (FXONLY) return t == 1 ? Rectangle<int>(366, 13, 30, 26) : t == 4 ? Rectangle<int>(397, 13, 50, 26) : Rectangle<int>(448, 13, 40, 26); const int w[6] = { 44, 26, 32, 42, 48, 38 }; int x = 302; for (int i = 0; i < t; ++i) x += w[i] + 1; return { x, 13, w[t], 26 }; }
    Shade shade; Chain chainBar; Matrix matrix; String groupOf[NUM]; float shadeLevel = 0, fade = 1, tabX = 302, level = 0; std::vector<float> cardGlow;
    struct Panel { String title; Rectangle<int> area; int first, count, page; int extra = -1, extra2 = -1; std::vector<int> list {}; };
    Crimson& proc; Flat look; std::vector<Panel> panels; int page = 0, shown[3] { -1, -1, -1 }; Component* comps[NUM] {}; Slider* dial[NUM] {}; Label* tagOf[NUM] {}; Array<Component*> onPage[6]; TextButton loadSmp; std::vector<std::function<void()>> refreshers;
    OwnedArray<Slider> knobs; OwnedArray<ComboBox> boxes; OwnedArray<Label> labels;
    OwnedArray<AudioProcessorValueTreeState::SliderAttachment> sa;
    OwnedArray<AudioProcessorValueTreeState::ComboBoxAttachment> ca;
    TextButton tab[6], load[3], fTab[3], draw[3], savePreset, openPreset, initButton; Swatch swatch[4]; LightSwitch lights; DragHandle handle[9], lfoTab[LFOS]; int lfoSel[3] {}; Array<Component*> lfoComps[LFOS]; CurveEditor curve; Browser browser; PresetBrowser presets; TextButton prevPreset, nextPreset; WaveEditor wtEdit; FilterEditor filtEdit; SpectralEditor specEdit; MakerEditor maker; TextButton makeBtn[3], makeTop; TextButton drawFilt, resetFilt;
    std::unique_ptr<FileChooser> chooser; Keys kb;

    Editor(Crimson& c) : chainBar(c), matrix(c), proc(c), curve(c), browser(c), presets(c), wtEdit(c), filtEdit(c), specEdit(c), maker(c), kb(c.keys, MidiKeyboardComponent::horizontalKeyboard) {
        setLookAndFeel(&look);
        panels = { {"OSCILLATOR A",{12,64,308,232},0,8,0,RA,TYPE,{SPM}}, {"OSCILLATOR B",{326,64,308,232},8,8,0,RB,TYPE+1,{SPM+1}}, {"OSCILLATOR C",{640,64,308,232},OC,8,0,RC,TYPE+2,{SPM+2}},
            {"FILTERS",{12,304,376,200},FTYPE,4,0,FDRIVE,F1OUT,{FKEY,FVEL}}, {"FILTERS",{12,304,376,200},F2TYPE,2,0,-1,F2OUT,{F2RES,FE2,FKEY+1,FVEL+1}}, {"FILTERS",{12,304,376,200},F3TYPE,2,0,-1,-1,{F3RES,FE3,FKEY+2,FVEL+2}},
            {"ENVELOPES",{396,304,552,200},ENV,4,0},
            {"ENVELOPES",{396,304,552,200},ENV+4,4,0,-1,-1,{FENV,FE2,FE3}}, {"ENVELOPES",{396,304,552,200},E3,4,0}, {"ENVELOPES",{396,304,552,200},E3+4,4,0},
            {"DISTORTION",{12,96,180,200},-100,0,1,-1,-1,{DTYPE,DRIVE,XBITS,XDOWN,XTONE,XMIX}},
            {"COLOUR",{201,96,180,200},-100,0,1,-1,-1,{HKEY,HSCALE,HTUNE,HFROM,HRING,HTILT,HMIX}},
            {"CHORUS",{390,96,180,200},-100,0,1,-1,-1,{CTYPE,CRATE,CDEPTH,CFB,CWID,CHORUS}},
            {"FLANGER",{579,96,180,200},-100,0,1,-1,-1,{FLTYPE,FRATE,FDEPTH,FMAN,FFB,FLANGE}},
            {"PHASER",{768,96,180,200},-100,0,1,-1,-1,{PTYPE,PRATE,PDEPTH,PFREQ,PFB,PHASER}},
            {"DELAY",{12,304,250,200},-100,0,1,-1,-1,{DMODE,DSYNC,DTIME,DFB,DDAMP,DLO,DHI,DMIX}},
            {"REVERB",{270,304,250,200},-100,0,1,-1,-1,{VTYPE,VSIZE,VDAMP,VLO,VHI,VWIDTH,VERB}},
            {"COMPRESSOR",{528,304,206,200},-100,0,1,-1,-1,{KTYPE,COMP,CRATIO,CATK,CREL,KMIX}},
            {"EQ",{742,304,206,200},-100,0,1,-1,-1,{EQLO,EQMID,EQMF,EQHI,SWIDTH}},
            {"",{0,0,10,10},MACRO,4,-1,-1,-1,FXONLY ? std::vector<int> { GAIN, SAMT, WET } : std::vector<int> { GAIN, SAMT }}, {"MANUAL",{12,64,936,440},-100,0,5}, {"MODULATION MATRIX",{12,64,936,440},-100,0,4}, {"ARPEGGIATOR",{12,64,620,440},AMODE,4,2,ASYNC},
            {"VOICES",{640,64,308,440},GLIDE,1,2,-1,-1,{POLY,VOICES}},
            {"SPECTRAL OSCILLATOR",{12,64,464,440},OD,8,3,RD}, {"SAMPLE OSC",{484,64,464,216},SLVL,2,3,RSMP}, {"SUB / NOISE",{484,288,464,216},SUB,2,3,RSUB} };
        for (int i = 0; i < LFOS; ++i) panels.push_back({ "LFO " + String(i + 1), { 12 + i / 2 * 314, 512, 308, 200 }, lfoP(i), 4, -1, syncP(i), modeP(i) });
        for (auto& pn : panels) {
            int nb = 0, nk = 0;
            std::vector<int> ids; String group = pn.title.isEmpty() ? String("Macros") : pn.title.toLowerCase();
            const int firsts[7] = { FTYPE, F2TYPE, F3TYPE, ENV, ENV + 4, E3, E3 + 4 };
            for (int k = 0; k < 7; ++k) if (pn.first == firsts[k]) group = (k < 3 ? "Filter " : "Envelope ") + String(k < 3 ? k + 1 : k - 2);
            group = group.substring(0, 1).toUpperCase() + group.substring(1); if (group.startsWith("Oscillator ")) group = group.dropLastCharacters(1) + group.getLastCharacters(1).toUpperCase();
            for (int i = pn.first; i < pn.first + pn.count; ++i) ids.push_back(i);
            for (int i : pn.list) ids.push_back(i);
            if (pn.extra >= 0) ids.push_back(pn.extra);
            if (pn.extra2 >= 0) ids.push_back(pn.extra2);
            for (int o = 0; o < 4; ++o) {
                const auto semi = std::find(ids.begin(), ids.end(), oscBase(o) + 4);
                if (semi != ids.end()) { const auto at = ids.insert(semi + 1, FINE + o); ids.insert(at + 1, PHS + o); }
            }
            if (group.startsWith("Lfo")) group = pn.title; int lfoCard = -1; for (int l = 0; l < LFOS; ++l) if (pn.first == lfoP(l)) lfoCard = l; if (lfoCard >= 0 && ! FXONLY) { ids.push_back(KTR + lfoCard); ids.push_back(KTN + lfoCard); }
            for (int i : ids) groupOf[i] = group;
            for (int i : ids) { if (defs()[(size_t) i].choices.isEmpty()) ++nk; else if (i < TYPE || i >= SPM + 3) ++nb; }
            int b = 0, k = 0; const auto a = pn.area;
            for (int i : ids) {
                const auto& d = defs()[(size_t) i];
                if (!d.choices.isEmpty()) {
                    auto* box = new Mod<ComboBox>(); boxes.add(box); box->addItemList(d.choices, 1); add(box, pn.page);
                    const int fk = pn.first == FTYPE ? 0 : pn.first == F2TYPE ? 1 : pn.first == F3TYPE ? 2 : -1;
                    if (fk >= 0) filtComps[fk].add(box); if (lfoCard >= 0) lfoComps[lfoCard].add(box);
                    ca.add(new AudioProcessorValueTreeState::ComboBoxAttachment(c.state, d.id, *box));
                    auto refresh = [this, box, i] { box->setColour(ComboBox::outlineColourId, proc.s.isRouted(i) ? red : pale); box->repaint(); };
                    refresh(); refreshers.push_back(refresh);
                    if (! groupsFor(i).empty()) box->open = [this, box, i] {
                        auto* q = proc.s.param[(size_t) i]; Component::SafePointer<Component> safe(box);
                        groupedMenu(i).showMenuAsync(PopupMenu::Options().withTargetComponent(box).withMinimumWidth(150), [safe, q](int id) { if (safe != nullptr && id > 0) q->setValueNotifyingHost(q->convertTo0to1((float) (id - 1))); });
                    };
                    for (int o = 0; o < 4; ++o) if (i == oscBase(o)) box->open = [this, o] { browser.open(o); };
                    box->menu = [this, box, refresh, i] { routeMenu(*box, refresh, i); };
                    box->drop = [this, refresh, i](int l) { connect(i, l); refresh(); };
                    const int cols = pn.page < 0 ? 2 : nb, w = (a.getWidth() - 16) / cols;
                    comps[i] = box;
                    if (i >= SPM && i < SPM + 3) box->setBounds(a.getX() + 10 + w, a.getY() + 28, w - 4, 22);
                    else if (i >= TYPE && i < TYPE + 3) box->setBounds(a.getX() + 122, a.getY() + 6, 94, 19);
                    else box->setBounds(a.getX() + 10 + (b % cols) * w, a.getY() + 28 + (b / cols) * 26, w - 4, 22);
                    if (lfoCard >= 0) { if (! Shared::usable(i)) box->setBounds(0, 0, 0, 0); else { const int row = i == lfoP(lfoCard) ? 0 : i == lfoP(lfoCard) + 1 ? 1 : i == syncP(lfoCard) ? (FXONLY ? 1 : 2) : 3; if (FXONLY) box->setBounds(a.getX() + 10 + row * 146, a.getY() + 30, 142, 21); else box->setBounds(a.getX() + 200, a.getY() + 30 + row * 23, 98, 21); } }
                    if (false && FXONLY && lfoCard >= 0) { if (Shared::usable(i)) box->setBounds(a.getX() + 10, a.getY() + (i == lfoP(lfoCard) ? 28 : 54), a.getWidth() - 20, 22); else box->setBounds(0, 0, 0, 0); }
                    if (i < TYPE || i >= SPM + 3) ++b;
                } else {
                    auto* s = new Mod<Slider>(); knobs.add(s); s->index = i; s->setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
                    s->setTextBoxStyle(Slider::TextBoxBelow, false, 64, 15); add(s, pn.page);
                    sa.add(new AudioProcessorValueTreeState::SliderAttachment(c.state, d.id, *s));
                    auto* lab = new Label({}, d.name); labels.add(lab); dial[i] = s; tagOf[i] = lab; lab->setJustificationType(Justification::centred);
                    lab->setFont(face(11)); lab->setMinimumHorizontalScale(.8f); lab->setBorderSize({}); if (a.getWidth() == 180) lab->setBorderSize({}); add(lab, pn.page);
                    const int env = pn.first == ENV ? 0 : pn.first == ENV + 4 ? 1 : pn.first == E3 ? 2 : pn.first == E3 + 4 ? 3 : -1;
                    if (lfoCard >= 0) { lfoComps[lfoCard].add(s); lfoComps[lfoCard].add(lab); }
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
                    auto refresh = [this, s, lab, i] { s->updateText(); showRoute(*lab, i); s->depth = ringDepth(i); s->repaint(); };
                    s->changeDepth = [this, s, i](float d) { const int r = ringRoute(i); proc.setRoute(r, proc.s.src[r], d); s->depth = d; s->repaint();
                        tip = source(proc.s.src[r].load(), true) + "  " + (d > 0 ? "+" : "") + String(roundToInt(d * 100)) + "%"; tipLife = 1.6f;
                        tipAt = getLocalPoint(s, juce::Point<int>(s->getWidth() / 2, 0)); };
                    s->onValueChange = [s] { s->repaint(); };
                    refresh(); refreshers.push_back(refresh);
                    s->menu = [this, s, refresh, i] { routeMenu(*s, refresh, i); };
                    s->drop = [this, refresh, i](int l) { connect(i, l); refresh(); };
                    const int pad = a.getWidth() == 180 || a.getWidth() < 260 ? 4 : 6, w = (a.getWidth() - pad * 2) / nk, x = a.getX() + pad + k++ * w;
                    const bool big = pn.page >= 2;
                    const int tall = big ? jmin(96, w + 20) : 60, y = pn.first == AMODE || pn.first == GLIDE ? a.getBottom() - 134 : pn.first == OD ? 228 : big ? a.getY() + 70 + (a.getHeight() - 70 - tall - 14) / 2 : pn.first == SUB ? a.getCentreY() - 40 : a.getBottom() - 78;
                    lab->setBounds(w < 46 && a.getWidth() > 200 ? x - 5 : x, y, w < 46 && a.getWidth() > 200 ? w + 10 : w, 14); s->setBounds(x, y + 14, w, tall); if (lfoCard >= 0) { lab->setBounds(0, 0, 0, 0); s->setBounds(0, 0, 0, 0); }
                    if (pn.title.isEmpty()) {
                        lab->setVisible(false); s->setTextBoxStyle(Slider::NoTextBox, false, 0, 0);
                        s->setPopupDisplayEnabled(true, true, this); s->setBounds(i == SAMT ? 700 : FXONLY && i == WET ? 498 : i == GAIN ? 658 : 140 + (i - MACRO) * 41, 2, 38, 34);
                    }
                }
            }
        }
        for (int o = 0; o < 3; ++o) {
            load[o].setButtonText("Edit"); add(&load[o], 0);
            load[o].setBounds(o * 314 + 232, 70, 78, 19); makeBtn[o].setButtonText("Make"); add(&makeBtn[o], 0); makeBtn[o].setBounds(o * 314 + 274, 70, 36, 19); makeBtn[o].onClick = [this, o] { maker.open(o); }; makeBtn[o].setTooltip("Turn this sound, or any recording, into a wavetable");
            load[o].onClick = [this, o] {
                if (proc.s.kind(o) == 0) { wtEdit.open(o); return; } if (proc.s.kind(o) == 1) { sampleMenu(o, load[o]); return; }
                chooser = std::make_unique<FileChooser>("Choose a sample", File(), "*.wav;*.aif;*.aiff;*.flac");
                chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, o](const FileChooser& fc) {
                    if (fc.getResult() == File()) return;
                    proc.loadClip(o, fc.getResult());
                    if (proc.s.kind(o) == 1) { auto* q = proc.s.param[(size_t) oscBase(o)]; q->setValueNotifyingHost(q->convertTo0to1(25.f)); }
                });
            };
        }
        for (int i = 0; i < LFOS; ++i) { // each card holds two LFOs: click a tab to see one, or drag it straight onto a control
            lfoTab[i].lfo = lfoSource(i); lfoTab[i].setButtonText("LFO " + String(i + 1)); lfoTab[i].getProperties().set(tabId, 1); add(&lfoTab[i], -1); lfoTab[i].setBounds(22 + i / 2 * 314 + i % 2 * 66, 518, 62, 19);
            lfoTab[i].onClick = [this, i] { lfoSel[i / 2] = i % 2; showLfos(); }; lfoTab[i].setTooltip("Click to see this LFO, or drag it onto any control to move it");
        }
        for (int i = 0; i < 3; ++i) {
            const int x = 12 + i * 314;
            handle[i].setButtonText("Drag"); add(&handle[i], -1); handle[i].setBounds(x + 172, 518, 62, 19);
            draw[i].setButtonText("Draw"); add(&draw[i], -1); draw[i].setBounds(x + 240, 518, 58, 19);
            draw[i].onClick = [this, i] { const int l = i * 2 + lfoSel[i]; setP(lfoP(l), 5); curve.open(l); };
        }
        for (int i = 4; i < 9; ++i) {
            handle[i].lfo = i + 1; handle[i].setButtonText(i < 8 ? "M" + String(i - 3) : String("Drag")); add(&handle[i], i < 8 ? -1 : 0);
            if (i < 8) handle[i].setBounds(142 + (i - 4) * 41, 36, 34, 13); else if (FXONLY) { removeChildComponent(&handle[8]); onPage[0].removeFirstMatchingValue(&handle[8]); add(&handle[8], -1); handle[8].setButtonText("Level"); handle[8].setBounds(308, 36, 48, 13); } else handle[i].setBounds(878, 309, 60, 19);
        }
        for (int i = 0; i < (int) skins().size(); ++i) { swatch[i].skin = i; swatch[i].setTooltip(String(skins()[(size_t) i].name) + " skin"); add(&swatch[i], -1); swatch[i].setBounds(13 + i * 16, 33, 16, 15); swatch[i].onClick = [i] { if (i != skinNow) setSkin(i); }; }
        add(&lights, -1); lights.setBounds(82, 33, 18, 15); lights.setTooltip("Light or dark"); lights.onClick = [] { setSkin(skinNow, ! dark); };
        savePreset.setButtonText("Save"); prevPreset.setButtonText("<"); nextPreset.setButtonText(">"); initButton.setButtonText("Init");
        for (auto* b : { &openPreset, &savePreset, &prevPreset, &nextPreset, &initButton }) add(b, -1);
        prevPreset.setBounds(542, 5, 17, 23); openPreset.setBounds(560, 5, 79, 23); nextPreset.setBounds(640, 5, 17, 23); savePreset.setBounds(542, 31, 56, 16); initButton.setBounds(601, 31, 56, 16);
        prevPreset.onClick = [this] { presets.step(-1); }; nextPreset.onClick = [this] { presets.step(1); };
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
        savePreset.onClick = [this] { presets.open(true); }; openPreset.onClick = [this] { presets.open(false); };
        presets.onLoad = [this] { for (auto& f : refreshers) f(); updateTypes(true); repaint(); };
        loadSmp.setButtonText("Load sample"); add(&loadSmp, 3); loadSmp.setBounds(838, 70, 100, 19);
        loadSmp.onClick = [this] {
            chooser = std::make_unique<FileChooser>("Choose a sample", File(), "*.wav;*.aif;*.aiff");
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                [this](const FileChooser& fc) { proc.loadSample(fc.getResult()); });
        };
        for (int t = 0; t < 6; ++t) {
            tab[t].setButtonText(t == 5 ? "Help" : t == 4 ? "Matrix" : t == 3 ? "Extra" : t == 2 ? "Arp" : t ? "FX" : "Synth"); tab[t].setClickingTogglesState(true); tab[t].setRadioGroupId(1);
            tab[t].setColour(TextButton::buttonColourId, Colours::transparentBlack); tab[t].setColour(TextButton::buttonOnColourId, Colours::transparentBlack);
            tab[t].setColour(TextButton::textColourOffId, grey); tab[t].setColour(TextButton::textColourOnId, white);
            add(&tab[t], -1); tab[t].setBounds(tabRect(t));
            tab[t].onClick = [this, t] { showPage(t); };
        }
        if (FXONLY) for (int t : { 0, 2, 3 }) { removeChildComponent(&tab[t]); } tab[FXONLY ? 1 : 0].setToggleState(true, dontSendNotification);
        kb.setColour(MidiKeyboardComponent::shadowColourId, Colours::transparentBlack); kb.setColour(MidiKeyboardComponent::keySeparatorLineColourId, Colours::transparentBlack); kb.setColour(MidiKeyboardComponent::whiteNoteColourId, back); kb.setColour(MidiKeyboardComponent::mouseOverKeyOverlayColourId, red);
        kb.setAvailableRange(21, 108); kb.setScrollButtonsVisible(false); kb.setKeyWidth(936 / 52.f);
        if (! FXONLY) { add(&kb, -1); kb.setBounds(12, 718, 936, 48); }
        addChildComponent(presets); presets.setBounds(60, 66, 840, 600); addChildComponent(browser); browser.setBounds(60, 66, 840, 600); addChildComponent(wtEdit); wtEdit.setBounds(60, 66, 840, 600);
        browser.onEdit = [this](int o) { wtEdit.open(o); };
        addChildComponent(maker); maker.setBounds(60, 66, 840, 600); maker.onUse = [this] { for (auto& f : refreshers) f(); updateTypes(true); repaint(); };
        browser.onMake = [this](int o, const File& f) { maker.open(o); if (f.existsAsFile()) maker.openThis(f); }; browser.onConvert = [this](const Array<File>& f, const File& to) { maker.batch(f, to); };
        maker.onBatch = [this](int n, const File&) { browser.cache.clear(); if (browser.isVisible()) { browser.setBank(2); browser.status = n == 1 ? String("Made 1 wavetable") : "Made " + String(n) + " wavetables"; browser.repaint(); } };
        if (FXONLY) { add(&makeTop, -1); makeTop.setButtonText("Make wavetable"); makeTop.setBounds(826, 6, 60, 40); makeTop.onClick = [this] { maker.open(0); }; makeTop.setTooltip("Record this mixer track and turn it into a wavetable for the Crimson synth"); }
        addChildComponent(specEdit); specEdit.setBounds(12, 64, 936, 440);
        auto sync = [this] {
            for (int n = 0; n < SpectralEditor::K; ++n) { auto& k = specEdit.knob[n]; const int i = specEdit.ids[n]; k.depth = ringDepth(i); }
            for (int i = 0; i < SpectralEditor::M; ++i) specEdit.mode[i].setColour(ComboBox::outlineColourId, proc.s.isRouted(specEdit.modeIds[i]) ? red : pale); specEdit.repaint();
        };
        specEdit.onOpen = sync; refreshers.push_back(sync);
        specEdit.tag = [this](int i) { return routeTag(i); };
        auto assign = [this](int i, int l) { connect(i, l); for (auto& f : refreshers) f(); };
        auto openMenu = [this](Component& c2, int i) { routeMenu(c2, [this] { for (auto& f : refreshers) f(); }, i); };
        for (int n = 0; n < SpectralEditor::K; ++n) {
            auto& k = specEdit.knob[n]; k.index = specEdit.ids[n]; // a safe default until the editor is first opened
            k.menu = [this, n, openMenu] { openMenu(specEdit.knob[n], specEdit.ids[n]); };
            k.drop = [this, n, assign](int l) { assign(specEdit.ids[n], l); };
            k.changeDepth = [this, n](float d) {
                auto& me = specEdit.knob[n]; const int r = ringRoute(specEdit.ids[n]); proc.setRoute(r, proc.s.src[r].load(), d); me.depth = d;
                tip = source(proc.s.src[r].load(), true) + "  " + (d > 0 ? "+" : "") + String(roundToInt(d * 100)) + "%"; tipLife = 1.6f;
                tipAt = getLocalPoint(&me, juce::Point<int>(me.getWidth() / 2, 0));
                for (auto& f : refreshers) f();
            };
        }
        specEdit.picture = [this](int o) -> const Image& { return picture(o); }; specEdit.onSamples = [this] { sampleMenu(specEdit.osc, specEdit.load); };
        for (int n = 0; n < SpectralEditor::M; ++n) {
            if (n < 2) specEdit.mode[n].open = [this, n] { const int i = specEdit.modeIds[n]; auto* q = proc.s.param[(size_t) i]; groupedMenu(i).showMenuAsync(PopupMenu::Options().withTargetComponent(specEdit.mode[n]).withMinimumWidth(150), [q](int id) { if (id > 0) q->setValueNotifyingHost(q->convertTo0to1((float) (id - 1))); }); };
            specEdit.mode[n].menu = [this, n, openMenu] { openMenu(specEdit.mode[n], specEdit.modeIds[n]); };
            specEdit.mode[n].drop = [this, n, assign](int l) { assign(specEdit.modeIds[n], l); };
        }
        for (int o = 0; o < 4; ++o) for (int i : { SM2 + o, SA2 + o, SSC + o, SNO + o, SST + o, SEN + o, SLP + o, SLO + o, SHI + o, STM + o, SMX + o }) groupOf[i] = "Spectral " + String::charToString((juce_wchar) ('A' + o));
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
            envTab[i].setButtonText(i == 0 ? "Amp" : i == 1 ? "Filter" : "Env " + String(i + 1)); envTab[i].getProperties().set(tabId, 1);
            add(&envTab[i], 0); envTab[i].setBounds(504 + i * 88, 309, 82, 19);
            envTab[i].onClick = [this, i] { envSel = i; showPage(0); };
        }
        for (int i = 0; i < 3; ++i) {
            fTab[i].setButtonText("F" + String(i + 1)); fTab[i].getProperties().set(tabId, 1); add(&fTab[i], 0); fTab[i].setBounds(250 + i * 44, 309, 40, 19);
            fTab[i].onClick = [this, i] { filtSel = i; showPage(0); };
        }
        add(&chainBar, 1); chainBar.setBounds(12, 62, 936, 30); add(&manual, 5); manual.setBounds(12, 64, 936, 440); add(&matrix, 4); matrix.setBounds(12, 64, 936, 440);
        matrix.name = [this](int r) { const int i = r % NUM; return groupOf[i].isEmpty() ? String() : groupOf[i] + ": " + knobName(i); };
        matrix.source = [](int r, bool full) { return source(r, full); }; matrix.drawShape = [this](int r) { const int i = r % NUM; curve.openShape(r, source(proc.s.src[r].load(), true) + " to " + groupOf[i] + ": " + knobName(i)); }; curve.onShape = [this] { matrix.repaint(); };
        matrix.changed = [this] { for (auto& f : refreshers) f(); };
        for (auto* k : knobs) { const int i = static_cast<Mod<Slider>*>(k)->index; k->setTooltip(groupOf[i] + ": " + defs()[(size_t) i].name + ". Right-click for modulation options."); }
        for (int i = 0; i < 3; ++i) { handle[i].setTooltip("Drag onto any control to move it with this LFO"); draw[i].setTooltip("Draw your own LFO shape"); } for (int i = 0; i < 4; ++i) { handle[4 + i].setTooltip("Drag onto any control to link it to this macro"); }
        if (FXONLY) groupOf[WET] = groupOf[GAIN] = "Output"; groupOf[SAMT] = "Stereo";
        for (auto* k : knobs) if (static_cast<Mod<Slider>*>(k)->index == SAMT) k->setTooltip("How wide the stereo button makes the sound");
        add(&stereo, -1); stereo.setButtonText("Stereo"); stereo.setBounds(698, 36, 42, 13); stereo.setTooltip("Spreads a mono sound across left and right. Bass stays in the middle, and it still sounds right on a mono speaker"); stereo.onClick = [this] { setP(SON, proc.s.v(SON) > .5f ? 0.f : 1.f); };
        handle[8].setTooltip(FXONLY ? "Follows how loud the incoming sound is. Drag onto any control to move it" : "Drag onto any control to move it with this envelope"); drawFilt.setTooltip("Draw your own filter shape");
        for (int o = 0; o < 3; ++o) { comps[TYPE + o]->setName("type"); static_cast<ComboBox*>(comps[TYPE + o])->setTooltip("Oscillator type"); static_cast<ComboBox*>(comps[RA + o])->setTooltip("Which filter this oscillator goes through"); static_cast<ComboBox*>(comps[oscBase(o)])->setTooltip("Click to browse wavetables"); }
        openPreset.setTooltip("Browse your presets"); savePreset.setTooltip("Save this sound as a preset"); prevPreset.setTooltip("Previous preset in this bank"); nextPreset.setTooltip("Next preset in this bank"); initButton.setTooltip("Start again from a plain sound"); groupOf[GAIN] = "Main";
        for (auto* k : knobs) targets.push_back({ static_cast<Mod<Slider>*>(k)->index, k }); for (int i = 0; i < NUM; ++i) if (comps[i] != nullptr) targets.push_back({ i, comps[i] }); filtEdit.spectrum = seenSound;
        addChildComponent(shade); shade.setBounds(0, 0, 960, HIGH);
        shade.onClick = [this] { for (auto* o : overlays()) o->setVisible(false); };
        spectro.clear(spectro.getBounds(), paper); sendLookAndFeelChange(); showLfos(); showPage(0); tabX = (float) tabRect(page).getX(); tabW = (float) tabRect(page).getWidth(); setSize(960, HIGH); startTimerHz(30);
    }
    ~Editor() override { setLookAndFeel(nullptr); }
    void arm(bool on) {
        arming = on; repaint();
        for (auto* k : knobs) { k->getProperties().set("armed", on); k->repaint(); }
        for (auto* b : boxes) { b->getProperties().set("armed", on); b->repaint(); }
        for (auto& k : specEdit.knob) k.getProperties().set("armed", on);
        for (auto& b : specEdit.mode) b.getProperties().set("armed", on);
    }
    void dragOperationStarted(const DragAndDropTarget::SourceDetails& d) override { dragSrc = d.description.toString().getTrailingIntValue(); arm(true); }
    void dragOperationEnded(const DragAndDropTarget::SourceDetails&) override { arm(false); }
    void add(Component* comp, int p) { addAndMakeVisible(comp); if (p >= 0) onPage[p].add(comp); }
    void showPage(int p) {
        if (FXONLY && p != 4 && p != 5) p = 1;
        if (p != page) { fade = 0; for (auto* comp : onPage[p]) comp->setAlpha(0.f); }
        page = p; for (int i = 0; i < 6; ++i) tab[i].setToggleState(i == p, dontSendNotification);
        for (int i = 0; i < 6; ++i) for (auto* comp : onPage[i]) comp->setVisible(i == p);
        for (int i = 0; i < 4; ++i) {
            for (auto* comp : envComps[i]) comp->setVisible(p == 0 && i == envSel);
            envTab[i].setColour(TextButton::buttonColourId, i == envSel ? red : paper);
            envTab[i].setColour(TextButton::textColourOffId, i == envSel ? onRed : grey);
        }
        for (int i = 0; i < 3; ++i) {
            for (auto* comp : filtComps[i]) comp->setVisible(p == 0 && i == filtSel);
            fTab[i].setColour(TextButton::buttonColourId, i == filtSel ? red : paper);
            fTab[i].setColour(TextButton::textColourOffId, i == filtSel ? onRed : grey);
        }
        updateTypes(true);
        handle[8].setVisible(FXONLY || (p == 0 && envSel > 0)); handle[8].lfo = FXONLY ? 10 : envSel == 1 ? 9 : 11 + envSel;
        repaint();
    }
    // ---- samples for spectral oscillators ----
    Image pics[4]; const void* picOf[4] {};
    const Image& picture(int o) { const auto c = proc.s.clipSpec[o]; if (c.get() != picOf[o] && c != nullptr) { pics[o] = Spectrogram::draw(*c, 892, 174); picOf[o] = c.get(); } return pics[o]; }
    void sampleMenu(int o, Component& at) {
        PopupMenu m; const auto& names = Crimson::builtins(); const String now = proc.clipName(o); m.addItem(100, "Load from your computer..."); m.addSectionHeader("Built in"); for (int i = 0; i < names.size(); ++i) m.addItem(i + 1, names[i], true, proc.s.sampled(o) && names[i] == now);
        Component::SafePointer<Editor> safe(this);
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(at).withMinimumWidth(170), [safe, o](int id) {
            if (safe == nullptr || id == 0) return; auto& me = *safe; if (id < 100) { me.proc.loadBuiltin(o, id - 1); me.useSample(o); return; }
            me.chooser = std::make_unique<FileChooser>("Choose a sample", File(), "*.wav;*.aif;*.aiff;*.flac");
            me.chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe, o](const FileChooser& fc) { if (safe == nullptr || fc.getResult() == File()) return; safe->proc.loadClip(o, fc.getResult()); safe->useSample(o); });
        });
    }
    void useSample(int o) { proc.playSpectral(o); if (specEdit.isVisible()) { specEdit.knob[3].updateText(); specEdit.look(0); } for (auto& f : refreshers) f(); updateTypes(true); repaint(); }
    // ---- dropping a file: each wavetable oscillator offers to make a table from it or to play it as it is ----
    int dropOsc = -1, dropSide = 0; bool dropReady = false, dropping = false;
    bool isInterestedInFileDrag(const StringArray& f) override { return SpectralEditor::accepts(f) && ! anyOverlay(); }
    void dropAt(int x, int y) { const int o = FXONLY ? 0 : page == 3 ? 3 : page == 0 && y > 60 && y < 300 ? jlimit(0, 2, (x - 12) / 314) : -1, side = o < 0 || o == 3 || FXONLY ? 0 : dropReady && proc.s.kind(o) < 2 ? 2 : proc.s.kind(o) > 1 ? 1 : x - (12 + o * 314) < 154 ? 0 : 1; if (o != dropOsc || side != dropSide) { dropOsc = o; dropSide = side; repaint(); } }
    void fileDragEnter(const StringArray& f, int x, int y) override { dropReady = Crimson::readyMade(File(f[0])); dropping = true; dropOsc = -1; dropAt(x, y); repaint(); }
    void fileDragMove(const StringArray&, int x, int y) override { dropAt(x, y); }
    void fileDragExit(const StringArray&) override { dropping = false; dropOsc = -1; repaint(); }
    void filesDropped(const StringArray& f, int x, int y) override {
        if (! dropping) dropReady = Crimson::readyMade(File(f[0])); dropAt(x, y); const int o = dropOsc, side = dropSide; dropping = false; dropOsc = -1; repaint(); if (o < 0) return; const File file(f[0]);
        if (FXONLY || (side == 0 && o < 3)) { maker.open(o); maker.openThis(file); return; } if (side == 2) { proc.useTable(o, file, 1, false); for (auto& r : refreshers) r(); updateTypes(true); return; }
        proc.loadClip(o, file); if (o == 3 || proc.s.kind(o) < 2) useSample(o); else repaint();
    }
    void paintDrop(Graphics& g) {
        if (! dropping) return; const auto zone = [&](Rectangle<float> r, const String& a, const String& b, bool on) { g.setColour(on ? red.withAlpha(.92f) : paper.withAlpha(.94f)); g.fillRoundedRectangle(r, 9); g.setColour(red); g.drawRoundedRectangle(r.reduced(1), 9, 1.5f); g.setColour(on ? onRed : white); g.setFont(face(16.f, true)); g.drawFittedText(a, r.withTrimmedBottom(r.getHeight() * .5f).reduced(8, 4).toNearestInt(), Justification::centredBottom, 2); g.setFont(face(12.5f)); g.setColour(on ? onRed.withAlpha(.85f) : grey); g.drawFittedText(b, r.withTrimmedTop(r.getHeight() * .5f).reduced(10, 6).toNearestInt(), Justification::centredTop, 3); };
        if (FXONLY) { zone({ 230, 230, 500, 200 }, "Make a wavetable", "Drop the sound here", true); return; } if (page == 3) { zone({ 16, 68, 456, 432 }, "Play as a sample", "On the spectral oscillator", dropOsc == 3); return; } if (page != 0) return;
        for (int o = 0; o < 3; ++o) { const Rectangle<float> r(16.f + o * 314, 68, 300, 224); g.setColour(card); g.fillRoundedRectangle(r, 9); const bool here = dropOsc == o; if (proc.s.kind(o) > 1) zone(r, "Play as a sample", "", here); else if (dropReady) zone(r, "Load wavetable", "", here); else { zone(r.withWidth(147), "Make a wavetable", "Captures its tone", here && dropSide == 0); zone(r.withTrimmedLeft(153), "Play as a sample", "Keeps it as it is", here && dropSide == 1); } }
    }
    TextButton stereo; int stereoWas = -1; bool scrubSound = false; float shownLevel = 0;
    bool followed[LFOS] {}; int voicesOn = 0; int64 arpKey = 0; bool lfoShown(int i) const { return lfoSel[i / 2] == i % 2; }
    void showLfos() {
        for (int i = 0; i < LFOS; ++i) {
            const bool on = lfoShown(i), follows = proc.s.tracks(i); followed[i] = follows; for (auto* comp : lfoComps[i]) comp->setVisible(on);
            { const int b = lfoP(i), x0 = 12 + i / 2 * 314; const std::vector<int> row = follows ? std::vector<int> { KTR + i, KTN + i, b + 3 } : std::vector<int> { b + 2, b + 3 }; const int w = 308 / (int) row.size(); // an LFO that follows the note is tuned like an oscillator, so its Rate gives way
              for (int k : { b + 2, KTR + i, KTN + i }) if (dial[k] != nullptr && std::find(row.begin(), row.end(), k) == row.end()) { dial[k]->setVisible(false); tagOf[k]->setVisible(false); }
              for (size_t k = 0; k < row.size(); ++k) { tagOf[row[k]]->setBounds(x0 + (int) k * w, 634, w, 14); dial[row[k]]->setBounds(x0 + (int) k * w, 648, w, 60); } } if (on) handle[i / 2].lfo = lfoSource(i);
            lfoTab[i].setColour(TextButton::buttonColourId, on ? red : paper); lfoTab[i].setColour(TextButton::textColourOffId, on ? onRed : grey);
        }
        hoverLfo = hoverSeg = -1; repaint(0, 508, 960, 210);
    }
    // ---- which of a control's connections its ring edits: the one picked last, or else the first there is ----
    int ringSlot[NUM] {};
    int ringRoute(int i) const { if (proc.s.src[i + ringSlot[i] * NUM].load() > 0) return i + ringSlot[i] * NUM; for (int r = i; r < ROUTES; r += NUM) if (proc.s.src[r].load() > 0) return r; return i; }
    float ringDepth(int i) const { const int r = ringRoute(i); return proc.s.src[r].load() > 0 ? proc.s.depth[r].load() : 0.f; }
    int routeCount(int i) const { int n = 0; for (int r = i; r < ROUTES; r += NUM) n += proc.s.src[r].load() > 0; return n; }
    void connect(int i, int source) {
        const int r = proc.addRoute(i, source); if (r >= 0) { ringSlot[i] = r / NUM; return; }
        tip = "4 sources is the most"; tipLife = 2.2f; tipAt = getMouseXYRelative();
    }
    void moveReach(Mod<Slider>& m) const { // how far every connection together can push a knob
        m.low = m.high = 0;
        for (int r = m.index; r < ROUTES; r += NUM) if (const int from = proc.s.src[r].load()) { const int l = lfoOf(from); const float d = proc.s.depth[r].load() * (l >= 0 ? proc.s.v(lfoP(l) + 3) : 1.f); if (proc.s.isBipolar(r)) { m.low -= std::abs(d); m.high += std::abs(d); } else if (d < 0) m.low += d; else m.high += d; }
    }
    static String source(int r, bool full) {
        if (lfoOf(r) >= 0) return (full ? "LFO " : "L") + String(lfoOf(r) + 1);
        if (r <= 8) return (full ? "Macro " : "M") + String(r - 4);
        if (FXONLY && r == 10) return full ? "Level" : "Lvl";
        return (full ? StringArray { "Envelope 2", "Velocity", "Key", "Random", "Envelope 3", "Envelope 4" } : StringArray { "E2", "Vel", "Key", "Rnd", "E3", "E4" })[r - 9];
    }
    struct Group { const char* title; std::vector<int> items; };
    static std::vector<Group> groupsFor(int i) {
        if (i == FTYPE || i == F2TYPE || i == F3TYPE) return { { "Low pass", { 14, 0, 3, 7 } }, { "High pass", { 15, 2, 5, 16 } }, { "Band", { 1, 6, 25, 8 } }, { "Shelf", { 21, 22 } }, { "|Analogue and dirty", { 17, 18, 19, 20 } }, { "Notch and phase", { 4, 23, 9, 24 } }, { "|Comb", { 10, 11, 27, 28 } }, { "Vocal", { 12, 26 } }, { "Special", { 29, 30, 13 } } };
        if (i == OSC + 1 || i == 8 + 1 || i == OC + 1) return { { "", { 0 } }, { "Shape", { 1, 9, 10, 3, 12 } }, { "Sync", { 2, 11, 8, 4 } }, { "FM", { 6, 16, 13, 14, 15 } }, { "Ring and AM", { 7, 19, 18 } }, { "Dirt", { 20, 21, 22, 23, 5, 17 } }, { "Harmonics", { 24, 25 } } };
        if ((i >= SPM && i < SPM + 3) || (i >= SM2 && i < SM2 + 4) || i == OD + 1) return { { "Move", { 0, 1, 13, 14, 15, 16, 17, 30, 11 } }, { "Tune and add", { 18, 19, 20, 21 } }, { "|Tone", { 3, 4, 26, 25, 9, 6, 22, 23, 24, 5, 31 } }, { "|Texture", { 2, 7, 8, 10, 27, 28, 29 } }, { "Listen to another oscillator", { 12, 32 } } };
        if (i == HSCALE) return { { "Follow you", { 0 } }, { "Chords", { 1, 2, 3, 4, 5, 6, 7, 8 } }, { "Scales", { 9, 10, 11, 12, 13, 14, 15 } } };
        if ((i >= SYNC && i < SYNC + 4) || i == SYNC5 || i == SYNC5 + 1) return { { "", { 0 } }, { "Tempo", { 9, 8, 1, 2, 3, 4, 7, 5, 6 } }, { FXONLY ? "" : "Note", FXONLY ? std::vector<int> {} : std::vector<int> { KEYED } } };
        return {};
    }
    PopupMenu groupedMenu(int i) const {
        PopupMenu m; const auto& names = defs()[(size_t) i].choices; const int now = (int) proc.s.v(i);
        for (auto& gr : groupsFor(i)) { const char* title = gr.title; if (*title == '|') { m.addColumnBreak(); ++title; } if (*title != 0) m.addSectionHeader(title); for (int k : gr.items) m.addItem(k + 1, names[k], true, k == now); }
        return m;
    }
    int shownFilter[3] { -1, -1, -1 };
    String knobName(int i) const {
        for (int f = 0; f < 3; ++f) if (i == (f == 0 ? (int) RES : f == 1 ? (int) F2RES : (int) F3RES)) { const int t = (int) proc.s.v(f == 0 ? FTYPE : f == 1 ? F2TYPE : F3TYPE); return t == 13 ? "A to B" : t == 21 || t == 22 ? "Boost" : t == 24 || t == 28 ? "Depth" : t == 27 ? "Ring" : t == 29 ? "Crush" : t == 30 ? "Mix" : "Reso"; }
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
        for (int i = 0; i < LFOS; ++i) if (followed[i] != proc.s.tracks(i)) { showLfos(); break; }
        for (int o = 0; o < 4; ++o) { const bool can = proc.s.kind(o) < 2 && ! proc.s.sampled(o); if (dial[PHS + o] != nullptr && dial[PHS + o]->isEnabled() != can) { dial[PHS + o]->setEnabled(can); dial[PHS + o]->setAlpha(can ? 1.f : .3f); tagOf[PHS + o]->setAlpha(can ? 1.f : .3f); } } // samples have no cycle to move through
        for (int f = 0; f < 3; ++f) { const int t = (int) proc.s.v(f == 0 ? FTYPE : f == 1 ? F2TYPE : F3TYPE); if (t != shownFilter[f]) { shownFilter[f] = t; for (auto& r : refreshers) r(); } }
        for (int o = 0; o < 3; ++o) {
            const int k = proc.s.kind(o); if (k == shown[o] && ! force) continue;
            shown[o] = k; const int b = oscBase(o);
            comps[b]->setVisible(page == 0 && k < 2); comps[b + 1]->setVisible(page == 0 && k == 0); comps[SPM + o]->setVisible(page == 0 && k == 1);
            load[o].setButtonText(k == 0 ? "Edit" : k == 1 ? "Samples" : "Load sample"); load[o].setSize(k == 0 ? 38 : 78, 19); makeBtn[o].setVisible(page == 0 && k == 0);
            for (auto& f : refreshers) f();
        }
    }
    void showRoute(Label& lab, int i) {
        const String plain = knobName(i); lab.setText(lab.getWidth() > 0 && lab.getWidth() < 58 ? plain : plain + routeTag(i), dontSendNotification); // narrow labels show it by colour alone
        lab.setColour(Label::textColourId, routeCount(i) > 0 ? cyan : grey);
        StringArray from; for (int r = i; r < ROUTES; r += NUM) if (const int k = proc.s.src[r].load()) from.add(source(k, true)); lab.setTooltip(from.isEmpty() ? String() : "Moved by " + from.joinIntoString(", "));
    }
    String routeTag(int i) const { const int n = routeCount(i); return n == 0 ? String() : n == 1 ? " [" + source(proc.s.src[ringRoute(i)].load(), false) + "]" : " [x" + String(n) + "]"; }
    void routeMenu(Component& knob, std::function<void()> refresh, int i) {
        PopupMenu m, with; const int count = routeCount(i), ring = ringRoute(i);
        for (int k : sourceOrder()) { bool on = false; for (int r = i; r < ROUTES; r += NUM) on = on || proc.s.src[r].load() == k; with.addItem(k, source(k, true), ! on, on); }
        m.addSubMenu(count == 0 ? "Modulate with" : "Add another source", with, count < SLOTS);
        if (count > 0) m.addSectionHeader("Moved by");
        for (int slot = 0; slot < SLOTS; ++slot) { // one submenu for each connection
            const int r = i + slot * NUM, from = proc.s.src[r].load(), id = 1000 + slot * 10; if (from == 0) continue; PopupMenu one; const bool bi = proc.s.isBipolar(r), up = proc.s.depth[r].load() >= 0;
            one.addItem(id, "Bipolar (moves both ways)", true, bi); one.addItem(id + 1, "Unipolar up (rises from your setting)", true, ! bi && up); one.addItem(id + 2, "Unipolar down (falls from your setting)", true, ! bi && ! up);
            one.addSeparator(); if (count > 1) one.addItem(id + 3, "Set its amount with the ring", true, r == ring); one.addItem(id + 4, "Remove");
            m.addSubMenu(source(from, true) + "   " + String(roundToInt(proc.s.depth[r].load() * 100)) + "%", one, true, nullptr, count > 1 && r == ring);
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
        if (count > 0) { m.addSeparator(); m.addItem(999, count > 1 ? "Remove all modulation" : "Remove modulation"); }
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(&knob), [safe = Component::SafePointer<Editor>(this), refresh, i](int id) {
            if (safe == nullptr || id == 0) return;
            if (id >= 950 && id < 990) {
                auto set = [&](int param, int value) { auto* q = safe->proc.s.param[(size_t) param]; q->setValueNotifyingHost(q->convertTo0to1((float) value)); };
                for (int o = 0; o < 4; ++o) if (i == oscBase(o) + 4) { if (id < 960) set(TMODE + o, id - 950); else if (id < 980) set(RDEN + o, id - 960); else set(RSRC + o, id - 980); }
            }
            else if (id >= 1000) {
                const int slot = (id - 1000) / 10, what = (id - 1000) % 10, r = i + slot * NUM; auto& p = safe->proc; const float d = std::abs(p.s.depth[r].load());
                if (what == 4) p.setRoute(r, 0, 0); else { safe->ringSlot[i] = slot; if (what < 3) { if (what > 0) p.setRoute(r, p.s.src[r].load(), what == 1 ? d : -d); p.setPolarity(r, what == 0); } }
            }
            else if (id == 999) safe->proc.clearRoutes(i);
            else safe->connect(i, id);
            refresh();
        });
    }
    Array<Component*> envComps[4]; TextButton envTab[4]; int envSel = 0, drag = 0, filtSel = 0; Array<Component*> filtComps[3];
    int ftype() const { return (int) proc.s.v(filtSel == 0 ? FTYPE : filtSel == 1 ? F2TYPE : F3TYPE); }
    int fcut() const { return filtSel == 0 ? CUT : filtSel == 1 ? F2CUT : F3CUT; }
    int fres() const { return filtSel == 0 ? RES : filtSel == 1 ? F2RES : F3RES; }
    Image spectro { Image::RGB, 120, 40, true, SoftwareImageType() };
    // ---- drawing only what changed ----
    RectangleList<int> dirty; bool arming = false; int quiet = 0, tipWas = 0; float lineAt = 0, lineLevel = 0; int64 drawn[48] {}; float wasPh[LFOS] {}, wasEnv = -1;
    void mark(juce::Rectangle<int> r) { dirty.add(r.getIntersection(getLocalBounds())); }
    struct Layer { Image im; int64 key = 0, seen = 0; float scale = 0; }; Layer layers[48];
    // a picture that has stopped changing is kept and reused; one that is still moving is simply drawn
    template <class F> void cached(Graphics& g, int id, int64 key, juce::Rectangle<int> area, F draw) {
        if (! g.clipRegionIntersects(area)) return;
        Graphics::ScopedSaveState save(g); g.reduceClipRegion(area); auto& l = layers[id]; const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
        const int x0 = (int) std::floor(area.getX() * sc), y0 = (int) std::floor(area.getY() * sc), w = (int) std::ceil(area.getRight() * sc) - x0, h = (int) std::ceil(area.getBottom() * sc) - y0;
        if (l.seen != key || l.scale != sc) { l.seen = key; l.scale = sc; l.im = {}; draw(g); return; }
        if (l.im.isNull() || l.key != key) { l.im = Image(Image::ARGB, jmax(1, w), jmax(1, h), true); l.key = key; Graphics ig(l.im); ig.addTransform(AffineTransform::scale(sc).translated((float) -x0, (float) -y0)); draw(ig); }
        g.setOpacity(1); g.drawImageTransformed(l.im, AffineTransform::translation((float) x0, (float) y0).scaled(1 / sc));
    }
    static int64 blend(int64 h, float x) { int32 b; std::memcpy(&b, &x, 4); return (h ^ b) * 1099511628211ll + 0x9e37; }
    int64 blendAll(int64 h, std::initializer_list<int> ids) const { for (int i : ids) h = blend(h, proc.s.v(i)); return h; }
    static int64 tableKey(const Table& t) { int64 h = t.frames; for (int f : { 0, t.frames / 2, t.frames - 1 }) for (int i : { 60, 300, 700, 1100, 1900 }) h = blend(h, t.at(f, 2)[i]); return h; }
    bool fxMoving(int i) const {
        if ((proc.bypass.load() >> i) & 1) return false; static const int mixes[9] = { -1, CHORUS, FLANGE, PHASER, -1, VERB, -1, -1, -1 }; return mixes[i] >= 0 && proc.s.v(mixes[i]) > .0005f;
    }
    static int lfoLayer(int i) { return i < 4 ? i + 1 : i + 22; } static int layerLfo(int id) { return id < 5 ? id - 1 : id == 26 || id == 27 ? id - 22 : -1; }
    // displays: 1-4, 26 and 27 LFOs, 5 filters, 6 envelopes, 7-9 oscillators, 10-18 effects, 19 spectral page
    juce::Rectangle<int> areaOf(int id) const {
        if (const int l = layerLfo(id); l >= 0) return lfoRect(l).expanded(6).getSmallestIntegerContainer();
        if (id == 5) return { 14, 355, 372, 71 }; if (id == 6) return { 392, 330, 560, 96 }; if (id < 10) return { 20 + (id - 7) * 314, 116, 292, 92 };
        if (id < 19) return fxRect(id - 10).expanded(6).getSmallestIntegerContainer(); return { 20, 118, 450, 376 };
    }
    static Rectangle<float> fxRect(int i) {
        const float top = i == 7 ? 36.f : 60.f, xs[4] = { 26, 284, 542, 756 }, ws[4] = { 222, 222, 178, 178 }; const int column[9] = { 0, 2, 3, 4, 0, 0, 0, 0, 1 }; const bool first = i < 4 || i == 8;
        return { first ? 26.f + column[i] * 189 : xs[i - 4], (first ? 96.f : 304.f) + top, first ? 152.f : ws[i - 4], 200 - 88 - top };
    }
    int64 keyOf(int id) const {
        const auto& s = proc.s; int64 h = 77 + id;
        if (const int i = layerLfo(id); i >= 0) { const int type = (int) s.v(lfoP(i)); h = blend(h, (float) type); if (type == 5) for (auto& x : s.curve[i]) h = blend(h, x.load(std::memory_order_relaxed)); if (type > 5) h = blend(blend(h, trail[i][100]), trail[i][60]); if (hoverLfo == i) h = blend(h, 9.f + hoverSeg); if (s.tracks(i)) h = blend(blend(blend(h, s.v(KTR + i)), s.v(KTN + i)), s.lastNote); return h; }
        if (id == 5) { h = blendAll(h, { FTYPE, F2TYPE, F3TYPE, CUT, F2CUT, F3CUT, RES, F2RES, F3RES }); h = blend(h, (float) filtSel); for (int k = 0; k < 3; ++k) { h = blend(blend(h, s.visCut[k]), s.visRes[k]); if ((int) s.v(k == 0 ? FTYPE : k == 1 ? F2TYPE : F3TYPE) == 13) for (auto& side : s.solved[k]) for (auto& x : side) h = blend(h, x); } return h; }
        if (id == 6) { const int b = envBase(), c = CRV + envSel * 3; h = blendAll(h, { b, b + 1, b + 2, b + 3, c, c + 1, c + 2 }); return blend(h, (float) (drag >= 10 && drag < 13 ? drag : hoverStage) + 20 * envSel); }
        if (id < 10) {
            const int o = id - 7, b = oscBase(o), kind = s.kind(o); h = blendAll(h, { TYPE + o, b, b + 1 }); h = blend(blend(h, s.visPos[o]), s.visWarp[o]); h = blend(h, s.v(b + 7) > .001f || s.isRouted(b + 7) ? 1.f : 0.f);
            if (kind < 2) h ^= tableKey(kind == 1 ? s.spectralSource(o) : s.table(o)); else { h = blend(h, s.v(b + 6)); h ^= (int64) (pointer_sized_int) s.clip[o].get(); }
            if (s.sampled(o)) { h ^= (int64) (pointer_sized_int) s.clipSpec[o].get(); h = blend(blend(h, s.v(SST + o)), s.v(SEN + o)); return h; }
            if (kind == 1) { const float* f = s.spec[(size_t) o].at(1, 2); for (int i = 40; i < 2048; i += 160) h = blend(h, f[i]); }
            return h;
        }
        if (id < 19) {
            const int i = id - 10; static const std::vector<int> list[9] = { { DTYPE, DRIVE, XBITS, XDOWN, XMIX }, { CRATE, CDEPTH, CHORUS }, { FRATE, FDEPTH, FFB, FLANGE }, { PRATE, PDEPTH, PFREQ, PFB, PHASER }, { DMODE, DSYNC, DTIME, DFB, DMIX }, { VTYPE, VSIZE, VDAMP, VWIDTH, VERB }, { COMP, CRATIO }, { EQLO, EQMID, EQMF, EQHI }, { HMIX } };
            for (int x : list[i]) h = blend(h, s.v(x)); h = blend(h, float((proc.bypass.load() >> i) & 1)); if (fxMoving(i)) h = blend(h, clock); if (i == 4) h = blend(h, s.bpm); if (i == 6) h = blend(h, std::round(proc.compIn.load() * 2));
            if (i == 8) { h = blend(h, (float) proc.colour.mask.load()); if (s.v(HMIX) > .0005f) for (auto& x : proc.colour.shown) h = blend(h, x.load(std::memory_order_relaxed)); } return h;
        }
        if (s.sampled(3)) { h ^= (int64) (pointer_sized_int) s.clipSpec[3].get(); h = blend(h, s.visPos[3]); for (int i = 0; i < 128; i += 5) h = blend(h, s.bars[3][i].load(std::memory_order_relaxed)); return h; }
        const float* f = s.spec[3].at(1, 0); for (int i = 20; i < 2048; i += 90) h = blend(h, f[i]); return h;
    } dsp::FFT fft { 10 };
    int hoverStage = -1, hoverLfo = -1, hoverSeg = -1; float bendFrom = 0; std::vector<Node> bendNodes;
    // which line of the envelope is under the mouse: 0 attack, 1 decay, 2 release
    int stageAt(juce::Point<float> m) const {
        const auto p = envPoints(); for (int i : { 0, 1, 3 }) if (p[(size_t) i].getDistanceFrom(m) < 9) return -1;
        for (int k = 0; k < 3; ++k) { const auto a = stageStart(k), b = p[k == 2 ? 3 : (size_t) k]; if (m.x > a.x && m.x < b.x && std::abs(stagePoint(k, (m.x - a.x) / jmax(1.f, b.x - a.x)).y - m.y) < 13) return k; }
        return -1;
    }
    juce::Point<float> stageStart(int k) const { return k == 0 ? eRect.getBottomLeft() : envPoints()[k == 1 ? 0 : 2]; }
    juce::Point<float> stagePoint(int k, float t) const { const auto a = stageStart(k), b = envPoints()[k == 2 ? 3 : (size_t) k]; return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * Env::bend(t, proc.s.v(CRV + envSel * 3 + k)) }; }
    static Rectangle<float> lfoRect(int i) { return FXONLY ? Rectangle<float>(26.f + i / 2 * 314, 572, 280, 54) : Rectangle<float>(26.f + i / 2 * 314, 546, 176, 82); }
    std::vector<Node> lfoNodes(int i) const { // the shape on show, as points that can be bent
        switch ((int) proc.s.v(lfoP(i))) {
            case 0: return { { 0, 0, -.17f }, { .25f, 1, .19f }, { .5f, 0, -.17f }, { .75f, -1, .19f }, { 1, 0, 0 } };
            case 1: return { { 0, -1, 0 }, { .5f, 1, 0 }, { 1, -1, 0 } };
            case 2: return { { 0, -1, 0 }, { 1, 1, 0 } };
            case 5: return proc.getCurve(i);
            default: return {};
        }
    }
    int lfoSegAt(int i, juce::Point<float> m) const {
        if (! lfoShown(i)) return -1; const auto r = lfoRect(i); if (! r.expanded(0, 6).contains(m)) return -1; const auto n = lfoNodes(i); const float x = (m.x - r.getX()) / r.getWidth();
        for (int k = 0; k + 1 < (int) n.size(); ++k) if (x >= n[(size_t) k].x && x <= n[(size_t) k + 1].x) return std::abs(n[(size_t) k].y - n[(size_t) k + 1].y) > .02f ? k : -1;
        return -1;
    }
    bool anyOverlay() { for (auto* o : overlays()) if (o->isVisible()) return true; return false; }
    void mouseMove(const MouseEvent& e) override {
        hoverStage = page == 0 && ! anyOverlay() ? stageAt(e.position) : -1; hoverLfo = hoverSeg = -1;
        for (int i = 0; i < LFOS; ++i) { const int k = lfoSegAt(i, e.position); if (k >= 0) { hoverLfo = i; hoverSeg = k; } }
        setMouseCursor(hoverStage >= 0 || hoverLfo >= 0 ? MouseCursor::UpDownResizeCursor : MouseCursor::NormalCursor);
    }
    void mouseExit(const MouseEvent&) override { hoverStage = hoverLfo = hoverSeg = -1; }
    void mouseUp(const MouseEvent& e) override { if (drag >= 30) { const int o = drag - 30; if (proc.s.scrub[o] >= 0) SpectralEditor::release(proc, o, scrubSound); else specEdit.open(o); } drag = 0; mouseMove(e); }
    const Rectangle<float> fRect { 26, 363, 348, 58 }, eRect { 410, 339, 524, 82 };
    void timerCallback() override {
        float d[2048] {}; const int at = proc.ringPos;
        static const std::array<float, 1024> hann = [] { std::array<float, 1024> w; for (int i = 0; i < 1024; ++i) w[(size_t) i] = .5f - .5f * std::cos(MathConstants<float>::twoPi * i / 1023.f); return w; }();
        for (int i = 0; i < 1024; ++i) d[i] = proc.ring[(at + 3072 + i) % 4096].load(std::memory_order_relaxed) * hann[(size_t) i];
        fft.performFrequencyOnlyForwardTransform(d);
updateScope();
        {
            Image::BitmapData px(spectro, Image::BitmapData::readWrite); // one step left, then the newest column
            for (int y = 0; y < 40; ++y) {
                static const std::array<int, 40> bins = [] { std::array<int, 40> t; for (int k = 0; k < 40; ++k) t[(size_t) k] = jlimit(1, 511, (int) std::pow(512.f, (39 - k) / 39.f)); return t; }();
                auto* line = px.getLinePointer(y); std::memmove(line, line + px.pixelStride, (size_t) (119 * px.pixelStride));
                const float v = jlimit(0.f, 1.f, std::log10(1 + d[bins[(size_t) y]]) * .5f); px.setPixelColour(119, y, paper.interpolatedWith(red, jmin(1.f, v * 2)).interpolatedWith(white, jmax(0.f, v * 2 - 1)));
            }
        }
        float src[SRCS], fxs[SRCS];
        for (int k = 0; k < SRCS; ++k) { src[k] = proc.s.visSrc[k]; fxs[k] = proc.s.visFx[k]; }
        Array<Slider*> live; for (auto* k : knobs) live.add(k); for (auto& k : specEdit.knob) live.add(&k);
        for (auto* slider : live) {
            auto* m = static_cast<Mod<Slider>*>(slider);
            if (m->depth == 0) { m->live = -1; continue; }
            const float wasLive = m->live, wasReach = m->high - m->low * 3; moveReach(*m);
            const auto* q = proc.s.param[(size_t) m->index];
            m->live = q->convertTo0to1(proc.s.mv(m->index, Shared::isEffect(m->index) ? fxs : src));
            if (m->isShowing() || m->isVisible()) if (std::abs(m->live - wasLive) > .003f || std::abs(m->high - m->low * 3 - wasReach) > .003f) mark(getLocalArea(m, m->getLocalBounds()));
        }
        resetFilt.setButtonText(isComb() ? "Tune" : "Reset"); openPreset.setButtonText(proc.presetPath().isEmpty() ? String("Presets") : File(proc.presetPath()).getFileNameWithoutExtension()); auto touched = [this](Component& c) { mark(getLocalArea(&c, c.getLocalBounds())); }; animate(*this, touched);
        if (tipLife > 0 || tipWas > 0) mark({ jlimit(4, 826, tipAt.x - 65) - 3, jmax(4, tipAt.y - 32) - 3, 137, 31 }); tipWas = tipLife > 0 ? 2 : tipWas - 1; tipLife = jmax(0.f, tipLife - 1.f / 30);
        const float wasX = tabX, wasW = tabW;
        tabX += (tabRect(page).getX() - tabX) * .32f; tabW += (tabRect(page).getWidth() - tabW) * .32f;
        if (std::abs(wasX - tabX) + std::abs(wasW - tabW) > .02f) mark({ 292, 4, 256, 48 });
        if (fade < 1) { mark({ 0, 53, 960, 458 }); fade = jmin(1.f, fade + .13f); for (auto* comp : onPage[page]) comp->setAlpha(fade); }
        bool open = false; for (auto* o : overlays()) open = open || o->isVisible();
        shadeLevel += ((open ? .6f : 0.f) - shadeLevel) * .3f;
        if (open && ! shade.isVisible()) { shade.toFront(false); for (auto* o : overlays()) if (o->isVisible()) o->toFront(false); }
        shade.setBounds(0, 0, 960, specEdit.isVisible() ? 508 : HIGH); shade.setAlpha(shadeLevel); shade.setVisible(open || shadeLevel > .02f); shade.setInterceptsMouseClicks(open, false);
        float peak = 0; for (auto& x : proc.ring) peak = jmax(peak, std::abs(x.load(std::memory_order_relaxed))); level = jmax(peak, level * .9f);
        cardGlow.resize(panels.size(), 0.f); const auto mouse = getMouseXYRelative();
        if (false) for (size_t i = 0; i < panels.size(); ++i) { const float want = ! open && (panels[i].page < 0 || panels[i].page == page) && panels[i].area.contains(mouse) ? 1.f : 0.f; if (cardGlow[i] == want) continue; cardGlow[i] = std::abs(want - cardGlow[i]) < .04f ? want : cardGlow[i] + (want - cardGlow[i]) * .25f; mark(panels[i].area.expanded(1)); }
        for (int i = 0; i < LFOS; ++i) { std::copy(trail[i] + 1, trail[i] + 101, trail[i]); trail[i][100] = proc.s.visLfo[i]; }
        updateTypes(false); clock += 1.f / 30;
        for (int o = 0; o < 4; ++o) { // the table's own name in its dropdown
            auto* box = static_cast<ComboBox*>(comps[oscBase(o)]); if (box == nullptr) continue; const String path = proc.state.state.getProperty(Crimson::slot("user", o)).toString(), called = path.isNotEmpty() ? File(path).getFileNameWithoutExtension() : proc.state.state.hasProperty(Crimson::slot("edit", o)) ? String("Drawn table") : String("User WAV");
            if (box->getItemText(25) != called) { const bool shownNow = box->getSelectedId() == 26; box->changeItemText(26, called); if (shownNow) box->setSelectedId(26, dontSendNotification); }
        }
        if (arming) mark(getLocalBounds());
        if (FXONLY) { const float v = proc.s.visSrc[9]; if (std::abs(v - shownLevel) > .002f) { shownLevel = v; mark({ 306, 12, 54, 14 }); } }
        if (const int on = proc.s.v(SON) > .5f; on != stereoWas) { stereoWas = on; stereo.setColour(TextButton::buttonColourId, on ? red : paper); stereo.setColour(TextButton::textColourOffId, on ? onRed : grey); stereo.repaint(); }
        updateWires(); if (filtEdit.isVisible()) { std::copy(d, d + 513, seenSound); if (quiet < 130 || std::abs(proc.s.visRes[filtEdit.k] - wasMorph) > .003f) { wasMorph = proc.s.visRes[filtEdit.k]; mark(filtEdit.getBounds()); } }
        // the scope and header line rest once it has been silent long enough to scroll clear
        quiet = peak > 1.0e-4f ? 0 : quiet + 1; if (quiet < 130) { lineAt = clock; lineLevel = level; mark({ 746, 6, 200, 40 }); }
        const auto check = [this](int id) { const int64 k = keyOf(id); if (k == drawn[id]) return; drawn[id] = k; mark(areaOf(id)); };
        const bool covered = open && ! specEdit.isVisible();
        if (! covered) for (int i = 0; i < LFOS; ++i) { if (! lfoShown(i)) continue; check(lfoLayer(i)); const float ph = proc.s.visPh[i]; if (std::abs(ph - wasPh[i]) > .002f) { wasPh[i] = ph; mark(areaOf(lfoLayer(i))); } }
        if (specEdit.isVisible()) { const int so = specEdit.osc; int64 k = keyOf(19) ^ (so < 3 ? keyOf(7 + so) : 0); if (proc.s.sampled(so)) { k = blendAll(k, { SST + so, SEN + so, SLO + so, SHI + so }); if (specEdit.view == 1) for (int i = 0; i < 128; i += 3) k = blend(k, proc.s.bars[so][i].load(std::memory_order_relaxed)); } if (k != drawn[20]) { drawn[20] = k; mark({ 30, 110, 900, 224 }); } }
        if (! open) {
            if (page == 0) { for (int id = 5; id < 10; ++id) check(id); const float e = proc.s.visEnv[envSel]; if (std::abs(e - wasEnv) > .003f) { wasEnv = e; mark(areaOf(6)); } }
            if (page == 1) { for (int id = 10; id < 19; ++id) check(id); if (chainBar.tick()) mark(chainBar.getBounds()); }
            if (page == 2) { int n = 0; for (int i = 0; i < proc.synth.getNumVoices(); ++i) n += proc.synth.getVoice(i)->isVoiceActive(); voicesOn = jmin(16, n); const int64 k = blendAll(voicesOn, { AMODE, AOCT, AGATE, POLY, VOICES }); if (k != arpKey) { arpKey = k; mark({ 20, 120, 920, 234 }); } }
            if (page == 3) check(19);
            if (page == 4) { const int what = matrix.tick(); if (what == 2) mark(matrix.getBounds()); if (what == 1) mark({ matrix.getX() + 148, matrix.getY() + 70, 154, 362 }); }
        }
        for (auto& r : dirty) repaint(r);
        if (keepDirty) lastDirty = dirty; dirty.clear();
    }
    float seenSound[514] {}, wasMorph = -1; bool keepDirty = false; RectangleList<int> lastDirty; // used when measuring
    float scope[120] {};
    void updateScope() {
        const int end = proc.ringPos; auto at = [&](int start, int x) { return proc.ring[(end + start + x * 8) & 4095].load(); }; float best = 1.0e9f; int from = 0;
        for (int k = 0; k < 2048; k += 2) { float d = 0; for (int x = 0; x < 120 && d < best; x += 2) { const float e = at(1000 + k, x) - scope[x]; d += e * e; } if (d < best) { best = d; from = 1000 + k; } }
        for (int x = 0; x < 120; ++x) scope[x] = at(from, x);
        float loud = 0; for (float x : scope) loud = jmax(loud, std::abs(x)); if (loud < .001f) std::fill(scope, scope + 120, 0.f);
    }
    float clock = 0; float trail[LFOS][101] {};
    bool isComb() const { const int t = ftype(); return t == 10 || t == 11 || t == 27 || t == 28; }
    void resetFilter() {
        if (isComb()) { setP(fcut(), ftype() == 11 ? 523.251f : 261.626f); setP(FKEY + filtSel, 1); return; } // middle C, following the keys
        setP(fcut(), ftype() == 13 ? 6000.f : defs()[(size_t) fcut()].def); setP(fres(), defs()[(size_t) fres()].def);
    }
    void mouseDoubleClick(const MouseEvent& e) override {
        if (page == 0 && stageAt(e.position) >= 0) { setP(CRV + envSel * 3 + stageAt(e.position), 0); return; } // straight again
        for (int i = 0; i < LFOS; ++i) { const int k = lfoSegAt(i, e.position); if (k >= 0) { auto n = lfoNodes(i); if ((int) proc.s.v(lfoP(i)) == 5) { n[(size_t) k].c = 0; proc.setCurve(i, n); } return; } }
        if (page == 0 && ftype() != 13 && fRect.contains(e.position)) resetFilter(); }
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
        for (int i = 0; i < LFOS; ++i) { const int k = lfoSegAt(i, e.position); if (k >= 0) { drag = 20 + i; hoverLfo = i; hoverSeg = k; bendNodes = lfoNodes(i); bendFrom = bendNodes[(size_t) k].c; return; } }
        if (page == 3 && Rectangle<float>(24, 120, 440, 86).contains(e.position)) { if (proc.s.sampled(3)) { drag = 33; return; } specEdit.open(3); return; }
        if (page == 0) for (int o = 0; o < 3; ++o)
            if (proc.s.kind(o) == 1 && Rectangle<float>(22.f + o * 314, 120, 288, 82).contains(e.position)) { if (proc.s.sampled(o)) { drag = 30 + o; return; } specEdit.open(o); return; }
        if (page != 0) return;
        if (fRect.contains(e.position)) { if (ftype() == 13) { filtEdit.open(filtSel); return; } drag = 1; }
        else if (eRect.expanded(6).contains(e.position)) {
            hoverStage = stageAt(e.position); if (hoverStage >= 0) { drag = 10 + hoverStage; bendFrom = proc.s.v(CRV + envSel * 3 + hoverStage); return; }
            const auto p = envPoints(); float best = 1.0e9f;
            for (int i : { 0, 1, 3 }) { const float d = p[(size_t) i].getDistanceFrom(e.position); if (d < best) { best = d; drag = 2 + i; } }
        }
        mouseDrag(e);
    }
    void mouseDrag(const MouseEvent& e) override {
        const float pull = -e.getDistanceFromDragStartY() / 70.f; // up bows the line up, down bows it down
        if (drag >= 30) { const int o = drag - 30; if (e.getDistanceFromDragStart() > 3 || proc.s.scrub[o] >= 0) SpectralEditor::scrubTo(proc, o, (e.position.x - (o == 3 ? 28 : 22 + o * 314)) / (o == 3 ? 432 : 288), scrubSound); return; }
        if (drag >= 20) {
            if (std::abs(e.getDistanceFromDragStartY()) < 2) return; const int i = drag - 20; auto& a = bendNodes[(size_t) hoverSeg]; const bool rises = bendNodes[(size_t) hoverSeg + 1].y > a.y;
            a.c = jlimit(-1.f, 1.f, bendFrom + (rises ? -pull : pull) * .5f); proc.setCurve(i, bendNodes); setP(lfoP(i), 5); return;
        }
        if (drag >= 10) { const int k = drag - 10; setP(CRV + envSel * 3 + k, jlimit(-1.f, 1.f, bendFrom + (k == 0 ? -pull : pull))); return; }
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
    void box(Graphics& g, Rectangle<float> r) { g.setColour(paper); g.fillRoundedRectangle(r.expanded(4), 5); }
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
        g.setColour(red.withAlpha(jmax(.16f, alpha))); g.fillRoundedRectangle(x, mid - up, w, up + down, w * .5f);
    }
    void fxGraphics(Graphics& g) {
        const float tau = MathConstants<float>::twoPi;
        auto v = [this](int i) { return proc.s.v(i); };
        Rectangle<float> r[9]; for (int i = 0; i < 9; ++i) r[i] = fxRect(i);
        const auto time = [this](int i) { return fxMoving(i) ? clock : 0.f; }; // effects that are off hold still
        const auto card_ = [&](int i, auto draw) { cached(g, 10 + i, keyOf(10 + i), areaOf(10 + i), [&](Graphics& g) {
            box(g, r[i]); draw(g); if ((proc.bypass.load() >> i) & 1) { const auto a = r[i].expanded(4); g.setColour(card.withAlpha(.72f)); g.fillRoundedRectangle(a, 6); g.setColour(grey); g.setFont(face(12.f)); g.drawText("OFF", a, Justification::centred); }
        }); };
        auto crushed = [&](float in) {
            const float down = v(XDOWN); if (down > 1.02f) { const float steps = jmax(4.f, 100 / down); in = std::round(in * steps) / steps; }
            float y = v(DRIVE) > .001f ? distort((int) v(DTYPE), in, v(DRIVE)) : in; if (v(XBITS) < 15.95f) { const float q = std::pow(2.f, v(XBITS) - 1); y = std::round(y * q) / q; } return y; };
        card_(0, [&](Graphics& g) {
        plot(g, r[0], [](float x) { return (x * 2 - 1) * .9f; }, false);
        plot(g, r[0], [&](float x) { const float in = x * 2 - 1; return (in + v(XMIX) * (crushed(in) - in)) * .9f; });
        });
        card_(1, [&](Graphics& g) { const float clock = time(1);
        for (int k = 2; k >= 0; --k)
            plot(g, r[1], [&](float x) { return .55f * std::sin(tau * (x * 2 + k * .12f * v(CDEPTH) * 2 * std::sin(tau * clock * v(CRATE) * .5f + k))) * (1 - k * .15f); }, k == 0);
        });
        card_(2, [&](Graphics& g) { const float clock = time(2);
        const float sweep = 3 + 2.5f * v(FDEPTH) * std::sin(tau * clock * v(FRATE));
        plot(g, r[2], [&](float x) { const float f = v(FFB); return .85f * std::cos(tau * x * sweep) / (1 + std::abs(f) * .6f * (1 - std::cos(tau * x * sweep * .5f))) * jmax(.12f, v(FLANGE)); });
        });
        card_(3, [&](Graphics& g) { const float clock = time(3);
        const float centre = std::log(v(PFREQ) / 100) / std::log(80.f) * .6f + .2f + .15f * v(PDEPTH) * std::sin(tau * clock * v(PRATE));
        plot(g, r[3], [&](float x) {
            float y = .6f; for (int k = -1; k <= 1; ++k) { const float d = (x - centre - k * .17f) * (22 + 14 * std::abs(v(PFB))); y -= 1.3f * jmax(.1f, v(PHASER)) * std::exp(-d * d); }
            return y;
        });
        });
        card_(4, [&](Graphics& g) {
            const int div = (int) v(DSYNC); const float secs = div > 0 ? 1 / proc.s.rateHz(div, 1) : v(DTIME);
            const float gap = jlimit(10.f, 90.f, secs * 90), half = r[4].getHeight() * .46f; float level = jmax(.15f, v(DMIX));
            const bool pong = (int) v(DMODE) == 1;
            bar(g, r[4].getX() + 4, r[4].getCentreY(), half, half, 4, 1);
            int k = 0;
            for (float x = r[4].getX() + 4 + gap; x < r[4].getRight() - 4 && level > .02f; x += gap, level *= jmax(.05f, v(DFB)), ++k)
                bar(g, x, r[4].getCentreY(), pong && k % 2 ? 1 : half * level, pong && k % 2 == 0 ? 1 : half * level, 4, level);
        });
        card_(5, [&](Graphics& g) { const float clock = time(5);
        if ((int) v(VTYPE) == 4) for (int k = 0; k < 2; ++k)
            plot(g, r[5], [&](float x) { return (.75f - k * .2f) * std::sin(tau * (x * (15 - 5 * v(VSIZE)) + k * .25f + (.08f + jmin(.5f, level)) * std::sin(tau * (x * 1.5f - clock * 1.6f)))); }, k == 0);
        else for (int k = 0; k < 40; ++k) {
            const float decay = std::exp(-k / (3 + v(VSIZE) * 30)) * (.55f + .45f * std::abs(std::sin(k * 12.9f + clock * 1.5f)));
            const float h = r[5].getHeight() * .46f * decay * jmax(.2f, std::sqrt(v(VERB)));
            bar(g, r[5].getX() + 2 + k * 5.5f, r[5].getCentreY(), h, h * (.3f + .7f * v(VWIDTH)), 2, decay * (1 - v(VDAMP) * k / 60.f));
        }
        });
        card_(6, [&](Graphics& g) {
        const float th = -30 * v(COMP), ratio = v(COMP) > .001f ? v(CRATIO) : 1.f;
        auto curveY = [&](float x) { const float in = -60 + 60 * x, out = in > th ? th + (in - th) / ratio : in; return (out + 60) / 30 - 1; };
        plot(g, r[6], [](float x) { return x * 2 - 1; }, false);
        plot(g, r[6], curveY);
        const float at = jlimit(0.f, 1.f, (proc.compIn.load() + 60) / 60);
        dot(g, r[6].getX() + at * r[6].getWidth(), r[6].getCentreY() - curveY(at) * r[6].getHeight() * .5f, 3);
        });
        card_(7, [&](Graphics& g) {
        plot(g, r[7], [](float) { return 0.f; }, false);
        plot(g, r[7], [&](float x) {
            const float f = 20 * std::pow(1000.f, x), l = 1 / (1 + (f / 250) * (f / 250)), h = 1 - 1 / (1 + (f / 4000) * (f / 4000));
            const float o = std::log2(f / v(EQMF)); return (v(EQLO) * l + v(EQHI) * h + v(EQMID) * std::exp(-o * o * .7f)) / 20;
        });
        });
        card_(8, [&](Graphics& g) { // colour: the notes harmonics may land on, and how strongly each one is sounding
            const int m = proc.colour.mask.load(); const bool on = v(HMIX) > .0005f;
            for (int n = 28; n < 128; ++n) {
                const float x = r[8].getX() + (n - 28) * 1.53f, tall = r[8].getHeight();
                if ((m >> (n % 12)) & 1) { g.setColour(white.withAlpha(.07f)); g.fillRect(x, r[8].getY(), 1.f, tall); }
                const float h = jlimit(0.f, 1.f, (20 * std::log10(proc.colour.shown[n].load() + 1.0e-5f) + 66) / 66) * tall; if (on && h > .5f) bar(g, x - .4f, r[8].getBottom() - h, 0, h, 1.8f, .35f + .65f * h / tall);
            }
            if (! on) { g.setColour(grey); g.setFont(face(11.f)); g.drawText("Turn up Mix", r[8], Justification::centred); }
        });
    }
    std::array<Component*, 7> overlays() { return { &curve, &presets, &browser, &wtEdit, &filtEdit, &specEdit, &maker }; }
    void extras(Graphics& g) {
        if (g.clipRegionIntersects({ 746, 6, 200, 40 })) {
        if (FXONLY) g.drawImage(spectro, 890, 6, 56, 40, 64, 0, 56, 40); else g.drawImageAt(spectro, 826, 6);
        g.setColour(paper); g.fillRoundedRectangle(746, 6, 74, 40, 4);
        Path sc; for (int x = 0; x < 120; ++x) { const float y = 26 - jlimit(-1.f, 1.f, scope[x]) * 18; if (x == 0) sc.startNewSubPath(747, y); else sc.lineTo(747.f + x * .605f, y); }
        Graphics::ScopedSaveState save(g); g.reduceClipRegion(746, 6, 74, 40); glow(g, sc, 1.2f);
        }
        for (int i = 0; i < LFOS; ++i) {
            const auto r = lfoRect(i); const int W = (int) r.getWidth(); const float tall = r.getHeight() * .44f; const auto area = areaOf(lfoLayer(i)); if (! lfoShown(i) || ! g.clipRegionIntersects(area)) continue;
            const int type = (int) proc.s.v(lfoP(i)); Graphics::ScopedSaveState save(g); g.reduceClipRegion(area);
            if (type > 5) {
                box(g, r);
                Path p; for (int x = 0; x <= 100; ++x) { const float y = r.getCentreY() - trail[i][x] * tall, px = r.getX() + x * (W - 6) * .01f; if (x == 0) p.startNewSubPath(px, y); else p.lineTo(px, y); }
                under(g, p, r.getX(), r.getX() + W - 6, r.getY(), r.getBottom()); glow(g, p, 1.5f); dot(g, r.getX() + W - 6, r.getCentreY() - trail[i][100] * tall, 3); continue;
            }
            auto val = [&](float ph) { return type == 5 ? proc.s.curve[i][jlimit(0, 255, int(ph * 255))].load()
                : type == 4 ? std::sin((std::floor(ph * 8) + 1) * 12.9f) : shape(type, ph); };
            cached(g, lfoLayer(i), keyOf(lfoLayer(i)), area, [&](Graphics& g) {
            box(g, r); Path path;
            for (int x = 0; x <= W; ++x) { const float y = r.getCentreY() - val(x / (W + 1.f)) * tall; if (x == 0) path.startNewSubPath(r.getX(), y); else path.lineTo(r.getX() + x, y); }
            under(g, path, r.getX(), r.getRight(), r.getY(), r.getBottom()); glow(g, path, 1.5f); });
            const float ph = proc.s.visPh[i]; const bool follows = proc.s.tracks(i);
            if (i == hoverLfo && hoverSeg >= 0) { // the line you can grab
                const auto n = lfoNodes(i); if (hoverSeg + 1 < (int) n.size()) { Path l; const float x0 = n[(size_t) hoverSeg].x, x1 = n[(size_t) hoverSeg + 1].x;
                    for (int k = 0; k <= 24; ++k) { const float q = x0 + (x1 - x0) * k / 24.f, y = r.getCentreY() - curveAt(n, jlimit(x0 + .001f, x1 - .0005f, q)) * tall, px = r.getX() + q * W; if (k == 0) l.startNewSubPath(px, y); else l.lineTo(px, y); }
                    g.setColour(cyan); g.strokePath(l, PathStrokeType(3.2f, PathStrokeType::curved, PathStrokeType::rounded)); }
            }
            if (follows) { const float hz = 440 * std::exp2((proc.s.lastNote + proc.s.v(KTR + i) + proc.s.v(KTN + i) * .01f - 69) / 12); const String t = (hz < 100 ? String(hz, 1) : String(roundToInt(hz))) + " Hz"; const Rectangle<float> badge(r.getRight() - 50, r.getY(), 52, 14); g.setColour(paper.withAlpha(.85f)); g.fillRoundedRectangle(badge, 3); g.setColour(grey); g.setFont(face(10.5f)); g.drawText(t, badge.reduced(3, 0), Justification::centredRight); }
            if (! follows && ph >= 0) for (int k = 10; k > 0; --k) {
                const float back = ph - k * .012f; if (back < 0) continue;
                g.setColour(cyan.withAlpha(.4f * (1 - k / 11.f))); g.fillEllipse(r.getX() + back * W - 2, r.getCentreY() - val(back) * tall - 2, 4, 4);
            }
            if (! follows && ph >= 0) dot(g, r.getX() + ph * W, r.getCentreY() - val(ph) * tall, 3);
        }
        if (page == 1) fxGraphics(g);
        if (page == 2) {
            const Rectangle<float> r(26, 126, 592, 222), v(654, 126, 280, 222); const int mode = (int) proc.s.v(AMODE), octaves = roundToInt(proc.s.v(AOCT)), steps = 3 * octaves; box(g, r); box(g, v);
            std::vector<int> order; for (int i = 0; i < steps; ++i) order.push_back(mode == 2 ? steps - 1 - i : i); if (mode == 3) for (int i = steps - 2; i > 0; --i) order.push_back(i); if (mode == 4) { Random q(4); for (auto& x : order) x = q.nextInt(steps); }
            const float w = r.getWidth() / 16, h = jmin(26.f, (r.getHeight() - 20) / steps); g.setColour(pale.withAlpha(.5f)); for (int i = 4; i < 16; i += 4) g.fillRect(r.getX() + i * w, r.getY(), 1.f, r.getHeight()); // the order a three-note chord is played in
            for (int i = 0; i < 16; ++i) { const int at = order[(size_t) i % order.size()]; const float y = r.getCentreY() + h * steps * .5f - (at + 1) * h; g.setColour(mode == 0 ? pale : red.withAlpha(i < (int) order.size() ? 1.f : .4f)); g.fillRoundedRectangle(r.getX() + i * w + 3, y + 2, jmax(4.f, (w - 4) * proc.s.v(AGATE)), h - 4, 3); }
            if (mode == 0) { const Rectangle<float> tag = Rectangle<float>(250, 26).withCentre(r.getCentre()); g.setColour(paper.withAlpha(.92f)); g.fillRoundedRectangle(tag, 5); g.setColour(grey); g.setFont(face(12.5f)); g.drawText("Pick a pattern to switch the arp on", tag, Justification::centred); }
            const int most = (int) proc.s.v(POLY) > 0 ? 1 : roundToInt(proc.s.v(VOICES)); for (int i = 0; i < 16; ++i) { const Rectangle<float> cell(v.getX() + 8 + (i % 4) * 67, v.getY() + 8 + (i / 4) * 52, 61, 46); g.setColour(i < voicesOn ? red : i < most ? field : card); g.fillRoundedRectangle(cell, 4); } // one block for each note that can sound, lit while it does
        }
        if (page == 3) cached(g, 19, keyOf(19), areaOf(19), [&](Graphics& g) {
            const Rectangle<float> top(28, 124, 432, 78), low(28, 340, 432, 150); box(g, top); box(g, low);
            if (proc.s.sampled(3)) { miniature(g, 3, top); for (int i = 0; i < 128; ++i) { const float m = jlimit(.01f, 1.f, (20 * std::log10(proc.s.bars[3][i].load() / 500 + 1.0e-5f) + 70) / 70) * 144; bar(g, low.getX() + 4 + i * 3.3f, low.getBottom() - m, 0, m, 2, i / 128.f); } return; }
            float f[2048] {}; for (int i = 0; i < 1024; ++i) f[i] = proc.s.spec[3].at(1, 0)[i * 2];
            plot(g, low, [&](float x) { return f[jmin(1023, int(x * 1023))] * .9f; });
            fft.performFrequencyOnlyForwardTransform(f);
            for (int h = 1; h <= 72; ++h) { const float m = jlimit(.02f, 1.f, std::sqrt(f[h] / 400)) * 76; bar(g, top.getX() + (h - 1) * 6, top.getBottom() - m, 0, m, 3, h / 72.f); }
        });
        if (page != 0) return;
        cached(g, 5, keyOf(5), areaOf(5), [&](Graphics& g) {
        box(g, fRect); g.setFont(face(9.f));
        for (float hz : { 100.f, 1000.f, 10000.f }) {
            const float x = fRect.getX() + std::log(hz / 20) / std::log(1000.f) * fRect.getWidth();
            g.setColour(white.withAlpha(.07f)); g.drawVerticalLine((int) x, fRect.getY(), fRect.getBottom());
            g.setColour(grey.withAlpha(.7f)); g.drawText(hz < 1000 ? "100" : hz < 5000 ? "1k" : "10k", (int) x + 3, (int) fRect.getY(), 26, 10, Justification::centredLeft);
        }
        g.setColour(white.withAlpha(.07f)); g.drawHorizontalLine(int(fRect.getBottom() - .6f * fRect.getHeight()), fRect.getX(), fRect.getRight());
        for (int pass = 0; pass < 3; ++pass) {
            const int k = (filtSel + 1 + pass) % 3, type = (int) proc.s.v(k == 0 ? FTYPE : k == 1 ? F2TYPE : F3TYPE); Path path;
            const float cf = jmax(20.f, proc.s.visCut[k].load());
            for (int x = 0; x <= 348; x += 2) {
                const float a = Multi::response(type, 20 * std::pow(1000.f, x / 348.f), cf, proc.s.visRes[k], proc.s.solved[k]);
                const float db = jlimit(-36.f, 24.f, 20 * std::log10(a + 1.0e-5f)), y = fRect.getBottom() - (db + 36) / 60 * fRect.getHeight();
                if (x == 0) path.startNewSubPath(fRect.getX(), y); else path.lineTo(fRect.getX() + x, y);
            }
            if (k == filtSel) { under(g, path, fRect.getX(), fRect.getRight(), fRect.getY(), fRect.getBottom()); glow(g, path); }
            else { g.setColour(grey.withAlpha(.35f)); g.strokePath(path, PathStrokeType(1)); }
        }
        g.setColour(white);
        g.fillEllipse(fRect.getX() + std::log(proc.s.v(fcut()) / 20) / std::log(1000.f) * fRect.getWidth() - 4, fRect.getBottom() - proc.s.v(fres()) * fRect.getHeight() - 4, 8, 8);
        });
        if (! g.clipRegionIntersects(areaOf(6))) return; Graphics::ScopedSaveState save(g); g.reduceClipRegion(areaOf(6));
        cached(g, 6, keyOf(6), areaOf(6), [&](Graphics& g) {
        box(g, eRect); g.setColour(white.withAlpha(.06f)); for (int i = 1; i < 4; ++i) g.drawHorizontalLine(int(eRect.getY() + eRect.getHeight() * i / 4), eRect.getX(), eRect.getRight());
        const auto p = envPoints(); Path env;
        env.startNewSubPath(eRect.getX(), eRect.getBottom());
        for (int k = 0; k < 3; ++k) { if (k == 2) env.lineTo(p[2]); for (int i = 1; i <= 24; ++i) env.lineTo(stagePoint(k, i / 24.f)); }
        under(g, env, eRect.getX(), p[3].x, eRect.getY(), eRect.getBottom()); glow(g, env);
        const int litStage = drag >= 10 && drag < 13 ? drag - 10 : hoverStage;
        if (litStage >= 0) { Path l; l.startNewSubPath(stageStart(litStage)); for (int i = 1; i <= 24; ++i) l.lineTo(stagePoint(litStage, i / 24.f)); g.setColour(cyan); g.strokePath(l, PathStrokeType(4.f, PathStrokeType::curved, PathStrokeType::rounded)); }
        for (int i : { 0, 1, 3 }) dot(g, p[(size_t) i].x, p[(size_t) i].y, 4);
        });
        const float level = proc.s.visEnv[envSel];
        g.setColour(white.withAlpha(.4f)); g.drawHorizontalLine(int(eRect.getBottom() - level * eRect.getHeight()), eRect.getX(), eRect.getRight());
    }
    void paint(Graphics& g) override {
        paintAll(g);
        if (fade < 1) { g.setColour(back.withAlpha((1 - fade) * .8f)); g.fillRect(0, 56, 960, 452); }
    }
    bool framed(const Panel& pn) const { // tabbed cards share one frame
        if (pn.title.isEmpty() || (pn.page >= 0 && pn.page != page)) return false; return &pn == panels.data() || (&pn - 1)->area != pn.area || (&pn - 1)->page != pn.page;
    }
    static String cased(const String& t) { if (t.length() < 3) return t; String o = t.substring(0, 1) + t.substring(1).toLowerCase(); return t[t.length() - 2] == ' ' ? o.dropLastCharacters(1) + t.getLastCharacters(1) : o; }
    static void title(Graphics& g, const Panel& pn) { if (pn.title.startsWith("LFO")) return; g.setFont(face(12.5f, true)); g.setColour(white); g.drawText(cased(pn.title), pn.area.getX() + 12, pn.area.getY() + 6, 180, 18, Justification::centredLeft); }
    void miniature(Graphics& g, int o, juce::Rectangle<float> r) {
        Graphics::ScopedSaveState keep(g); Path round; round.addRoundedRectangle(r, 8); g.reduceClipRegion(round); g.drawImage(picture(o), r); const float a = jmin(proc.s.v(SST + o), proc.s.v(SEN + o)), b = jmax(proc.s.v(SST + o), proc.s.v(SEN + o));
        g.setColour(card.withAlpha(.72f)); g.fillRect(r.withWidth(a * r.getWidth())); g.fillRect(r.withTrimmedLeft(b * r.getWidth())); Spectrogram::head(g, r.getX() + proc.s.visPos[o].load() * r.getWidth(), r.getY(), r.getBottom());
        g.setFont(face(10.f)); const String name = proc.clipName(o) + "  -  drag to scrub, click to edit"; const Rectangle<float> badge(r.getX() + 5, r.getY() + 4, jmin(r.getWidth() - 10, GlyphArrangement::getStringWidth(face(10.f), name) + 12), 14); g.setColour(card.withAlpha(.8f)); g.fillRoundedRectangle(badge, 4); g.setColour(ink); g.drawText(name, badge, Justification::centred);
    }
    void paintAll(Graphics& g) {
cached(g, 0, 1000 + page, getLocalBounds(), [&](Graphics& g) {
            g.fillAll(back); g.setColour(card); g.fillRect(0, 0, getWidth(), 52);
            g.setColour(white); g.setFont(face(18, true)); g.drawText("Crimson", 16, 6, 100, 24, Justification::centredLeft); if (FXONLY) { const Rectangle<float> tag(92, 11, 22, 15); g.setColour(red); g.fillRoundedRectangle(tag, 3); g.setColour(onRed); g.setFont(face(10.5f, true)); g.drawText("FX", tag, Justification::centred); }
            g.setColour(grey); g.setFont(face(10)); g.drawText("Gain", 658, 36, 38, 12, Justification::centred); if (FXONLY) g.drawText("Mix", 498, 36, 38, 12, Justification::centred);
            for (auto& pn : panels) if (framed(pn)) { g.setColour(card); g.fillRoundedRectangle(pn.area.toFloat(), 8); title(g, pn); }
        });
        if (FXONLY && g.clipRegionIntersects({ 306, 4, 54, 30 })) { // how loud the incoming sound is
            const Rectangle<float> r(308, 15, 48, 8); g.setColour(pale); g.fillRoundedRectangle(r, 4); const float v = jlimit(0.f, 1.f, 1 + std::log10(jmax(.001f, shownLevel)) / 2); if (v > .02f) { g.setColour(red); g.fillRoundedRectangle(r.withWidth(jmax(8.f, v * r.getWidth())), 4); }
        }
        g.setColour(red); g.fillRect(tabX + 3, 50.f, tabW - 6, 2.f);
        extras(g);
        if (page != 0) return;
        const auto offLabel = [&](int o) { // oscillators at zero level are dimmed so you can see what is making sound
            const float x0 = 22.f + o * 314; if (! g.clipRegionIntersects(areaOf(7 + o)) || proc.s.v(oscBase(o) + 7) > .001f || proc.s.isRouted(oscBase(o) + 7)) return;
            g.setColour(card.withAlpha(.6f)); g.fillRoundedRectangle(x0, 120, 288, 82, 5);
            g.setColour(grey); g.setFont(face(10.f)); g.drawText("OFF: turn up Level", (int) x0 + 150, 186, 132, 13, Justification::centredRight);
        };
        struct AtEnd { std::function<void()> f; ~AtEnd() { f(); } } finish { [&] { for (int o = 0; o < 3; ++o) offLabel(o); } };
        for (int o = 0; o < 3; ++o) {
            const float x0 = 22.f + o * 314, mid = 161; const auto area = areaOf(7 + o); if (! g.clipRegionIntersects(area)) continue;
            Graphics::ScopedSaveState save(g); g.reduceClipRegion(area); const int kind = proc.s.kind(o);
            if (kind >= 2) { g.setColour(paper); g.fillRoundedRectangle(x0, 120, 288, 82, 5); }
            if (kind >= 2) {
                const auto clip = proc.s.clip[o]; g.setFont(face(12.f));
                if (clip == nullptr) { g.setColour(grey); g.drawText("Load a sample to start", (int) x0, 120, 288, 82, Justification::centred); continue; }
                const int len = clip->getNumSamples(); const float pos = proc.s.visPos[o], amt = proc.s.visWarp[o];
                const float wide = kind == 2 ? (amt > .001f ? amt : 1 - pos) : proc.s.v(oscBase(o) + 6) * .3f;
                g.setColour(red.withAlpha(.2f)); g.fillRect(jmax(x0, x0 + (kind == 2 ? pos : pos - wide) * 288), 120.f, jmin(288.f, (kind == 2 ? wide : wide * 2) * 288), 82.f);
                cached(g, 20 + o, (int64) (pointer_sized_int) clip.get() + 5, { (int) x0, 120, 288, 82 }, [&](Graphics& g) { for (int x = 0; x < 288; x += 2) {
                    float peak = .01f; for (int j = 0; j < 12; ++j) peak = jmax(peak, std::abs(clip->getSample(0, jmin(len - 1, int((x + j / 6.f) / 288 * len)))));
                    g.setColour(red); g.fillRect(x0 + x, mid - peak * 36, 1.3f, peak * 72);
                } });
                g.setColour(white); g.fillRect(x0 + pos * 287, 120.f, 1.5f, 82.f);
                continue;
            }
            if (proc.s.sampled(o)) { cached(g, 7 + o, keyOf(7 + o), area, [&](Graphics& g) { miniature(g, o, { x0, 120, 288, 82 }); }); continue; }
            const Table& t = kind == 1 ? proc.s.spectralSource(o) : proc.s.table(o);
            const int type = kind == 1 ? 0 : (int) proc.s.v(oscBase(o) + 1);
            auto trace = [&](float pos, float warpAmt, float dx, float dy) {
                Path path;
                for (int x = 0; x <= 232; x += warpAmt == 0 && dx > 0 ? 2 : 1) {
                    const float y = mid + dy - Voice::preview(t, pos, 2, type, warpAmt, x / 233.f) * 24;
                    if (x == 0) path.startNewSubPath(x0 + 10 + dx, y); else path.lineTo(x0 + 10 + dx + x, y);
                }
                return path;
            };
            cached(g, 23 + o, tableKey(t) + type, area, [&](Graphics& g) {
                g.setColour(paper); g.fillRoundedRectangle(x0, 120, 288, 82, 5); g.setColour(red.withAlpha(.18f));
                for (int k = 0; k < 6; ++k) g.strokePath(trace(k / 5.f, 0, k * 7.f, 10 - k * 4.f), PathStrokeType(1));
            });
            cached(g, 7 + o, keyOf(7 + o), area, [&](Graphics& g) {
            const float pos = proc.s.visPos[o];
            Path live = trace(pos, proc.s.visWarp[o], pos * 35, 10 - pos * 20);
            if (kind == 1) {
                live.clear(); const float* f = proc.s.spec[(size_t) o].at(1, 2);
                for (int x = 0; x <= 232; ++x) { const float px = x0 + 10 + pos * 35 + x, y = mid + 10 - pos * 20 - f[x * 2047 / 232] * 24; if (x == 0) live.startNewSubPath(px, y); else live.lineTo(px, y); }
            }
            glow(g, live);
            if (kind == 1) { g.setColour(grey); g.setFont(face(10.f)); g.drawText("Click for spectral editor", (int) x0 + 6, 122, 200, 13, Justification::centredLeft); }
            });
        }
    }
};
// resizable window: scales the whole interface and remembers its size
struct MainView : AudioProcessorEditor, private Timer {
    Crimson& proc; std::unique_ptr<Editor> ui; int wearing = 0; bool ready = false;
    static PropertiesFile::Options options() {
        PropertiesFile::Options o;
        o.applicationName = "Crimson"; o.folderName = "Crimson"; o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support";
        return o;
    }
    MainView(Crimson& c) : AudioProcessorEditor(c), proc(c) {
        static bool loaded = false; if (! loaded) { PropertiesFile file(options()); setSkin(file.getIntValue("skin", 0), file.getIntValue("dark", 1) != 0); loaded = true; }
        wearing = lookNow(); ui = std::make_unique<Editor>(c);
        // read the saved size first: setting the limits below resizes the window
        int w = proc.uiWidth;
        if (w == 0) { PropertiesFile file(options()); w = file.getIntValue("width", 960); }
        if (proc.uiLines < 0) { PropertiesFile file(options()); proc.uiLines = jlimit(0, 2, file.getIntValue("lines", 0)); } ui->matrix.nameLines();
        w = jlimit(640, 1920, w);
        addAndMakeVisible(*ui);
        setResizable(true, true);
        setResizeLimits(640, 640 * HIGH / 960, 1920, 2 * HIGH);
        getConstrainer()->setFixedAspectRatio(960.0 / HIGH);
        ready = true;
        setSize(w, roundToInt(w * (double) HIGH / 960.0)); startTimerHz(15);
    }
    void timerCallback() override { // the skin is shared, so every open Crimson window changes together
        if (wearing == lookNow() || ui->isDragAndDropActive()) return; wearing = lookNow();
        { PropertiesFile file(options()); file.setValue("skin", skinNow); file.setValue("dark", dark ? 1 : 0); file.saveIfNeeded(); }
        const int page = ui->page, env = ui->envSel, filt = ui->filtSel; int lfo[3]; std::copy(ui->lfoSel, ui->lfoSel + 3, lfo);
        ui.reset(); ui = std::make_unique<Editor>(proc); std::copy(lfo, lfo + 3, ui->lfoSel); ui->envSel = env; ui->filtSel = filt; ui->showLfos(); ui->showPage(page); ui->matrix.nameLines();
        addAndMakeVisible(*ui); resized(); repaint();
    }
    ~MainView() override {
        PropertiesFile file(options());
        file.setValue("width", proc.uiWidth); file.setValue("lines", jmax(0, proc.uiLines)); file.setValue("skin", skinNow); file.setValue("dark", dark ? 1 : 0);
        file.saveIfNeeded();
    }
    void paint(Graphics& g) override { g.fillAll(back); }
    void resized() override {
        if (ui == nullptr) return; ui->setTransform(AffineTransform::scale(getWidth() / 960.f, getHeight() / (float) HIGH));
        if (ready) proc.uiWidth = getWidth();
    }
};
AudioProcessorEditor* Crimson::createEditor() { return new MainView(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Crimson(); }
