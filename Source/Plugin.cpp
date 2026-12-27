#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "Vocal.h"

namespace {
using P = pz::Params;
constexpr int kModules = 8;
const char* const kModuleNames[kModules] = { "Gate", "EQ", "De-Esser", "Compresor", "Saturación", "Delay", "Reverb", "Limitador" };
bool P::* const kSwitch[kModules] = { &P::gateOn, &P::eqOn, &P::deessOn, &P::compOn, &P::satOn, &P::delayOn, nullptr, &P::limitOn };
struct Knob { const char* id; const char* name; float lo, hi, def; double P::* field; int module; };
// module -1 = global. Los de reverb (module 6) no van en Params.
const Knob kKnobs[] = {
    { "input", "Entrada dB", -24, 24, 0, &P::input, -1 }, { "output", "Salida dB", -24, 24, 0, &P::output, -1 },
    { "gthr", "Umbral", -80, -20, -50, &P::gateThr, 0 }, { "grange", "Rango", 0, 60, 30, &P::gateRange, 0 },
    { "hpf", "Corte graves", 20, 300, 80, &P::hpf, 1 }, { "body", "Cuerpo", -9, 9, 0, &P::body, 1 },
    { "nasal", "Nasal", -9, 9, 0, &P::nasal, 1 }, { "presence", "Presencia", -9, 9, 0, &P::presence, 1 },
    { "air", "Aire", -9, 9, 0, &P::air, 1 },
    { "dsfreq", "Frecuencia", 3000, 12000, 6500, &P::dsFreq, 2 }, { "dsthr", "Umbral", -60, 0, -30, &P::dsThr, 2 },
    { "dsmax", "Reducción", 0, 18, 8, &P::dsMax, 2 },
    { "cthr", "Umbral", -50, 0, -18, &P::thr, 3 }, { "ratio", "Ratio", 1, 20, 3, &P::ratio, 3 },
    { "attack", "Ataque ms", 0.1f, 80, 8, &P::attack, 3 }, { "release", "Relaj. ms", 20, 800, 120, &P::release, 3 },
    { "makeup", "Ganancia", 0, 18, 0, &P::makeup, 3 }, { "cmix", "Mezcla %", 0, 100, 100, &P::compMix, 3 },
    { "drive", "Drive", 0, 24, 3, &P::drive, 4 }, { "smix", "Mezcla %", 0, 100, 50, &P::satMix, 4 },
    { "time", "Tiempo ms", 20, 1500, 250, &P::time, 5 }, { "fb", "Feedback %", 0, 90, 25, &P::feedback, 5 },
    { "dmix", "Mezcla %", 0, 100, 15, &P::delayMix, 5 },
    { "size", "Tamaño %", 0, 100, 45, nullptr, 6 }, { "damp", "Damping %", 0, 100, 50, nullptr, 6 },
    { "rmix", "Mezcla %", 0, 100, 12, nullptr, 6 },
    { "ceiling", "Techo dB", -12, 0, -1, &P::ceiling, 7 },
};
struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };
const std::vector<Preset> kPresets = {
    { "Modern Lead Vocal", { { "on1", 1 }, { "on2", 1 }, { "on3", 1 }, { "nasal", -2 }, { "presence", 2.5f }, { "air", 3 }, { "ratio", 4 }, { "makeup", 4 }, { "on6", 1 }, { "rmix", 10 } } },
    { "Warm Lead",         { { "on1", 1 }, { "on3", 1 }, { "body", 2 }, { "nasal", -1.5f }, { "ratio", 2.5f }, { "attack", 20 }, { "makeup", 3 }, { "on4", 1 }, { "drive", 5 }, { "on6", 1 } } },
    { "Rap Vocal",         { { "on0", 1 }, { "on3", 1 }, { "hpf", 90 }, { "presence", 3 }, { "cthr", -22 }, { "ratio", 5 }, { "attack", 3 }, { "release", 80 }, { "makeup", 5 }, { "on4", 1 } } },
    { "Airy Lead",         { { "on1", 1 }, { "on2", 1 }, { "on3", 1 }, { "air", 5 }, { "dsthr", -34 }, { "makeup", 3 }, { "on6", 1 }, { "size", 65 }, { "rmix", 20 } } },
    { "Dancehall Lead",    { { "on1", 1 }, { "on3", 1 }, { "body", 1 }, { "presence", 3 }, { "ratio", 4 }, { "makeup", 4 }, { "on5", 1 }, { "time", 320 }, { "dmix", 18 }, { "on6", 1 } } },
};
const juce::Colour kBg(0xff05060f), kPanel(0xff0d1030), kCyan(0xff22d3ff), kViolet(0xffb44cff), kText(0xffe8eeff);
juce::Font font(const char* n, float h) { return juce::Font(juce::FontOptions(n, h, juce::Font::bold)); }
juce::String utf(const char* s) { return juce::String::fromUTF8(s); }
}

class VocalProcessor : public juce::AudioProcessor {
public:
    VocalProcessor() : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                                       .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
                       apvts(*this, nullptr, "VOCAL", layout()) {}
    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> inPeak { 0 }, outPeak { 0 }, compGr { 0 }, deessGr { 0 };

    static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
        juce::AudioProcessorValueTreeState::ParameterLayout l;
        for (auto& k : kKnobs)
            l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { k.id, 1 }, utf(k.name),
                                                              juce::NormalisableRange<float>(k.lo, k.hi, 0.1f), k.def));
        const P defaults;
        for (int m = 0; m < kModules; ++m)
            l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { "on" + juce::String(m), 1 },
                  utf(kModuleNames[m]) + " ON", kSwitch[m] != nullptr && defaults.*kSwitch[m]));
        l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { "bypass", 1 }, "Global Bypass", false));
        return l;
    }
    float get(const juce::String& id) const { return apvts.getRawParameterValue(id)->load(); }
    P read() const {
        P p;
        for (auto& k : kKnobs) if (k.field != nullptr) p.*k.field = get(k.id);
        for (int m = 0; m < kModules; ++m) if (kSwitch[m] != nullptr) p.*kSwitch[m] = get("on" + juce::String(m)) > 0.5f;
        return p;
    }
    void updateReverb() {
        juce::dsp::Reverb::Parameters r;
        r.roomSize = get("size") / 100; r.damping = get("damp") / 100; r.width = 1;
        r.dryLevel = 0.5f; // JUCE multiplica el dry por 2
        r.wetLevel = get("on6") > 0.5f ? 0.33f * get("rmix") / 100 : 0.0f;
        reverb.setParameters(r);
    }
    void prepareToPlay(double fs, int block) override {
        chain.prepare(fs, read());
        updateReverb();
        reverb.prepare({ fs, (juce::uint32) juce::jmax(1, block), 2 });
        dry.setSize(2, juce::jmax(1, block));
        bypass.reset(fs, 0.02); bypass.setCurrentAndTargetValue(get("bypass"));
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
            && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        if (buffer.getNumChannels() < 2 || dry.getNumSamples() == 0) return;
        const int total = buffer.getNumSamples();
        inPeak = buffer.getMagnitude(0, total);
        chain.set(read()); updateReverb(); bypass.setTargetValue(get("bypass"));
        for (int start = 0; start < total; start += dry.getNumSamples()) {
            const int n = juce::jmin(dry.getNumSamples(), total - start);
            float* L = buffer.getWritePointer(0, start); float* R = buffer.getWritePointer(1, start);
            dry.copyFrom(0, 0, L, n); dry.copyFrom(1, 0, R, n);
            chain.processMain(L, R, n);
            compGr = (float) chain.compReduction; deessGr = (float) chain.deessReduction;
            float* channels[] = { L, R };
            juce::dsp::AudioBlock<float> blockRef(channels, 2, (size_t) n);
            reverb.process(juce::dsp::ProcessContextReplacing<float>(blockRef));
            chain.processLimiter(L, R, n);
            for (int i = 0; i < n; ++i) {
                const float b = bypass.getNextValue();
                L[i] += b * (dry.getSample(0, i) - L[i]); R[i] += b * (dry.getSample(1, i) - R[i]);
            }
        }
        outPeak = buffer.getMagnitude(0, total);
    }
    using juce::AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "PARADIZE MUSIK VOCAL"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& d) override {
        if (auto x = apvts.copyState().createXml()) copyXmlToBinary(*x, d);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto x = getXmlFromBinary(data, size))
            if (x->hasTagName(apvts.state.getType())) apvts.replaceState(juce::ValueTree::fromXml(*x));
    }
    void loadPreset(const Preset& preset) {
        auto set = [](juce::RangedAudioParameter* p, float normalised) {
            p->beginChangeGesture(); p->setValueNotifyingHost(normalised); p->endChangeGesture(); };
        for (auto* p : getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(p)) set(r, r->getDefaultValue());
        for (auto& [id, v] : preset.values)
            if (auto* r = apvts.getParameter(id)) set(r, r->convertTo0to1(v));
    }
private:
    pz::VocalChain chain;
    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> dry;
    juce::SmoothedValue<float> bypass;
};

struct Content : juce::Component, private juce::Timer {
    Content(VocalProcessor& p, std::function<void(int)> scaleFn) : proc(p), setScale(std::move(scaleFn)) {
        for (auto& k : kKnobs) {
            auto* s = knobs.add(new juce::Slider(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
            s->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 80, 18);
            addAndMakeVisible(s);
            sliderLinks.add(new juce::AudioProcessorValueTreeState::SliderAttachment(proc.apvts, k.id, *s));
        }
        for (int m = 0; m <= kModules; ++m) {
            auto* b = toggles.add(new juce::ToggleButton(m < kModules ? utf(kModuleNames[m]) : juce::String("Global Bypass")));
            addAndMakeVisible(b);
            buttonLinks.add(new juce::AudioProcessorValueTreeState::ButtonAttachment(proc.apvts,
                m < kModules ? "on" + juce::String(m) : juce::String("bypass"), *b));
        }
        addAndMakeVisible(presets); addAndMakeVisible(scale);
        presets.setTextWhenNothingSelected("Preset...");
        for (int i = 0; i < (int) kPresets.size(); ++i) presets.addItem(kPresets[(size_t) i].name, i + 1);
        presets.onChange = [this] { if (presets.getSelectedId() > 0) proc.loadPreset(kPresets[(size_t) presets.getSelectedId() - 1]); };
        for (int s = 30; s <= 100; s += 5) scale.addItem(juce::String(s) + " %", s);
        scale.setSelectedId((int) proc.apvts.state.getProperty("uiScale", 80), juce::dontSendNotification);
        scale.onChange = [this] { setScale(scale.getSelectedId()); };
        startTimerHz(30);
    }
    static juce::Rectangle<int> panel(int m) { return { 20 + (m % 4) * 278, 112 + (m / 4) * 338, 268, 328 }; }
    void resized() override {
        presets.setBounds(560, 36, 240, 32); toggles[kModules]->setBounds(820, 36, 170, 32);
        scale.setBounds(1010, 36, 100, 32);
        int count[kModules] = {}, global = 0;
        for (int i = 0; i < knobs.size(); ++i) {
            const int m = kKnobs[i].module;
            if (m < 0) { knobs[i]->setBounds(1134, 440 + 130 * global++, 62, 100); continue; }
            const int c = count[m]++;
            const auto r = panel(m);
            knobs[i]->setBounds(r.getX() + 12 + (c % 2) * 122, r.getY() + 46 + (c / 2) * 92, 122, 74);
        }
        for (int m = 0; m < kModules; ++m) toggles[m]->setBounds(panel(m).getX() + 10, panel(m).getY() + 8, 200, 28);
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(kBg);
        g.setFont(font("Audiowide", 40.f));
        g.setColour(kCyan.withAlpha(0.45f)); g.drawText("PARADIZE", 23, 19, 420, 46, juce::Justification::left);
        g.setColour(kText); g.drawText("PARADIZE", 21, 17, 420, 46, juce::Justification::left);
        g.setColour(kViolet); g.setFont(font("Exo 2", 15.f).withExtraKerningFactor(0.6f));
        g.drawText("MUSIK VOCAL", 24, 66, 420, 22, juce::Justification::left);
        const struct { int k; const char* t; } extra[] = { { 0, "Entrada" }, { 1, "Salida" } };
        g.setFont(font("Oxanium", 13.f));
        for (auto& e : extra) { g.setColour(kText); g.drawText(e.t, 1134, 424 + 130 * e.k, 62, 16, juce::Justification::centred); }
        for (int m = 0; m < kModules; ++m) {
            const auto r = panel(m).toFloat();
            const bool on = toggles[m]->getToggleState();
            g.setColour(kPanel); g.fillRoundedRectangle(r, 10);
            g.setColour(on ? kCyan : juce::Colour(0xff243070)); g.drawRoundedRectangle(r, 10, on ? 1.6f : 1.0f);
        }
        g.setColour(kText.withAlpha(0.8f));
        int count[kModules] = {};
        for (auto& k : kKnobs) {
            if (k.module < 0) continue;
            const int c = count[k.module]++; const auto r = panel(k.module);
            g.drawText(utf(k.name), r.getX() + 12 + (c % 2) * 122, r.getY() + 120 + (c / 2) * 92, 122, 16, juce::Justification::centred);
        }
        g.drawText(utf("Reducción: ") + juce::String(deessGr, 1) + " dB", panel(2).withTrimmedTop(290), juce::Justification::centred);
        g.drawText(utf("Reducción: ") + juce::String(compGr, 1) + " dB", panel(3).withTrimmedTop(300), juce::Justification::centred);
        int x = 1144;
        for (float level : { inLevel, outLevel }) {
            const float h = juce::jlimit(0.f, 300.f, juce::jmap(juce::Decibels::gainToDecibels(level, -60.f), -60.f, 0.f, 0.f, 300.f));
            g.setColour(kPanel); g.fillRect(x, 112, 18, 300);
            g.setColour(level >= 1.f ? juce::Colours::red : kCyan); g.fillRect((float) x, 412.f - h, 18.f, h);
            x += 26;
        }
    }
    void timerCallback() override {
        inLevel = juce::jmax(proc.inPeak.load(), inLevel * 0.85f);
        outLevel = juce::jmax(proc.outPeak.load(), outLevel * 0.85f);
        compGr = proc.compGr; deessGr = proc.deessGr;
        repaint();
    }
    VocalProcessor& proc; std::function<void(int)> setScale;
    juce::OwnedArray<juce::Slider> knobs; juce::OwnedArray<juce::ToggleButton> toggles;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> sliderLinks;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonLinks;
    juce::ComboBox presets, scale;
    float inLevel = 0, outLevel = 0, compGr = 0, deessGr = 0;
};

struct VocalEditor : juce::AudioProcessorEditor {
    explicit VocalEditor(VocalProcessor& p) : AudioProcessorEditor(p), proc(p) {
        look.setColour(juce::Slider::rotarySliderFillColourId, kCyan);
        look.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff232a52));
        look.setColour(juce::Slider::thumbColourId, kViolet);
        look.setColour(juce::ComboBox::backgroundColourId, kPanel);
        look.setColour(juce::PopupMenu::backgroundColourId, kPanel);
        setLookAndFeel(&look);
        content = std::make_unique<Content>(p, [this](int s) { apply(s); });
        content->setSize(1200, 800);
        addAndMakeVisible(*content);
        apply((int) p.apvts.state.getProperty("uiScale", 80));
    }
    ~VocalEditor() override { content.reset(); setLookAndFeel(nullptr); }
    void apply(int percent) {
        percent = juce::jlimit(30, 100, percent);
        proc.apvts.state.setProperty("uiScale", percent, nullptr);
        content->setTransform(juce::AffineTransform::scale(percent / 100.f));
        setSize(12 * percent, 8 * percent);
    }
    VocalProcessor& proc; juce::LookAndFeel_V4 look; std::unique_ptr<Content> content;
};

juce::AudioProcessorEditor* VocalProcessor::createEditor() { return new VocalEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VocalProcessor(); }
