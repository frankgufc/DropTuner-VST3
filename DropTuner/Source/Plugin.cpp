#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "PitchShifter.h"
#include "Tunings.h"

using APVTS = juce::AudioProcessorValueTreeState;

class DropTunerProcessor : public juce::AudioProcessor {
public:
    DropTunerProcessor()
        : AudioProcessor(BusesProperties().withInput("In", juce::AudioChannelSet::mono(), true)
                                          .withOutput("Out", juce::AudioChannelSet::stereo(), true)),
          apvts(*this, nullptr, "state", layout()) {}

    static APVTS::ParameterLayout layout() {
        juce::StringArray names; for (auto& t : kTunings) names.add(t.name);
        APVTS::ParameterLayout l;
        l.add(std::make_unique<juce::AudioParameterChoice>("source", "Source Tuning", names, 3));
        l.add(std::make_unique<juce::AudioParameterChoice>("target", "Target Tuning", names, 3));
        auto db = [&](const char* id, const char* n, float r) {
            l.add(std::make_unique<juce::AudioParameterFloat>(id, n, -r, r, 0.0f)); };
        db("bass", "Bass", 12); db("mid", "Mid", 12); db("treble", "Treble", 12);
        db("in", "Input Gain", 24); db("out", "Output Gain", 24);
        l.add(std::make_unique<juce::AudioParameterFloat>("mix", "Mix", 0.0f, 1.0f, 1.0f));
        l.add(std::make_unique<juce::AudioParameterBool>("bypass", "Bypass", false));
        return l;
    }

    void prepareToPlay(double sr, int) override {
        rate = sr; shifter.prepare(sr); setLatencySamples(shifter.getLatency());
        dry.prepare({ sr, 8192, 1 });
        dry.setMaximumDelayInSamples(shifter.getLatency() + 1);
        dry.setDelay(float(shifter.getLatency()));
        for (auto& f : eq) f.reset();
        updateEq(); for (auto& f : eq) f.reset();
        wet.reset(sr, 0.02); wet.setCurrentAndTargetValue(value("mix"));
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override {
        auto in = b.getMainInputChannelSet(), out = b.getMainOutputChannelSet();
        return (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo())
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        shifter.setSemitones(float(shiftSemitones(int(value("source")), int(value("target")))));
        updateEq();
        const bool bypass = value("bypass") > 0.5f;
        const float gin = juce::Decibels::decibelsToGain(value("in"));
        const float gout = juce::Decibels::decibelsToGain(value("out"));
        wet.setTargetValue(bypass ? 0.0f : value("mix"));
        float* data = buffer.getWritePointer(0);   // guitar = first input
        for (int i = 0; i < buffer.getNumSamples(); ++i) {
            const float raw = data[i];
            dry.pushSample(0, raw);
            const float clean = dry.popSample(0);
            float s = shifter.process(raw * gin);
            for (auto& f : eq) s = f.processSample(s);
            const float m = wet.getNextValue();
            data[i] = bypass && ! wet.isSmoothing() ? clean : clean * (1.0f - m) + s * gout * m;
        }
        for (int c = 1; c < buffer.getNumChannels(); ++c)
            buffer.copyFrom(c, 0, buffer, 0, 0, buffer.getNumSamples());
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Drop Tuner"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& m) override {
        if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, m);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto xml = getXmlFromBinary(data, size)) apvts.replaceState(juce::ValueTree::fromXml(*xml));
    }
    APVTS apvts;

private:
    float value(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    void updateEq() {   // ArrayCoefficients: no heap allocation on reassignment
        using C = juce::dsp::IIR::ArrayCoefficients<float>;
        auto g = [this](const char* id) { return juce::Decibels::decibelsToGain(value(id)); };
        *eq[0].coefficients = C::makeLowShelf(rate, 150.0f, 0.707f, g("bass"));
        *eq[1].coefficients = C::makePeakFilter(rate, 750.0f, 0.8f, g("mid"));
        *eq[2].coefficients = C::makeHighShelf(rate, 3000.0f, 0.707f, g("treble"));
    }
    double rate = 48000;
    PitchShifter shifter;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dry;
    std::array<juce::dsp::IIR::Filter<float>, 3> eq;
    juce::SmoothedValue<float> wet;
};

class DropTunerEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit DropTunerEditor(DropTunerProcessor& p) : AudioProcessorEditor(p), proc(p) {
        look.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xffffd23f));
        look.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff5a1208));
        look.setColour(juce::Slider::thumbColourId, juce::Colours::white);
        setLookAndFeel(&look);
        const char* ids[] = { "target", "bass", "mid", "treble", "in", "out", "mix" };
        const char* names[] = { "TUNING", "BASS", "MID", "TREBLE", "INPUT", "OUTPUT", "MIX" };
        for (int i = 0; i < 7; ++i) {
            auto& s = knobs[i];
            s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            s.setPopupDisplayEnabled(i > 0, false, this);
            addAndMakeVisible(s);
            att[i] = std::make_unique<APVTS::SliderAttachment>(p.apvts, ids[i], s);
            labels[i].setText(names[i], juce::dontSendNotification);
            labels[i].setJustificationType(juce::Justification::centred);
            addAndMakeVisible(labels[i]);
        }
        for (int i = 0; i < 10; ++i) source.addItem(kTunings[i].name, i + 1);
        sourceAtt = std::make_unique<APVTS::ComboBoxAttachment>(p.apvts, "source", source);
        bypassAtt = std::make_unique<APVTS::ButtonAttachment>(p.apvts, "bypass", bypass);
        addAndMakeVisible(source); addAndMakeVisible(bypass);
        setSize(440, 620); startTimerHz(20);
    }
    ~DropTunerEditor() override { setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override {
        g.setGradientFill({ juce::Colour(0xffff3b1f), 0, 0, juce::Colour(0xffff9a1f), 0, float(getHeight()), false });
        g.fillAll();
        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(juce::FontOptions(42.0f, juce::Font::bold)));
        g.drawText("DROP TUNER", 0, 12, getWidth(), 50, juce::Justification::centred);
        const int src = int(proc.apvts.getRawParameterValue("source")->load());
        const int dst = int(proc.apvts.getRawParameterValue("target")->load());
        g.setFont(juce::Font(juce::FontOptions(26.0f, juce::Font::bold)));
        g.drawText(kTunings[dst].name, 0, 330, getWidth(), 30, juce::Justification::centred);
        for (int i = 0; i < 6; ++i) {
            const juce::Rectangle<int> r(55 + i * 56, 365, 50, 36);
            g.setColour(juce::Colour(0xff5a1208)); g.fillRoundedRectangle(r.toFloat(), 9);
            g.setColour(juce::Colours::white);
            g.drawText(juce::MidiMessage::getMidiNoteName(kTunings[dst].midi[i], true, false, 4), r, juce::Justification::centred);
        }
        g.setFont(juce::Font(juce::FontOptions(13.0f)));
        const int st = shiftSemitones(src, dst);
        juce::String info = "shift " + juce::String(st) + " st";
        if (! isExact(src, dst)) info << "  |  string 6 will NOT match this tuning";
        g.drawText(info, 0, 404, getWidth(), 20, juce::Justification::centred);
        g.drawText("MY GUITAR IS IN:", 30, 70, 150, 26, juce::Justification::centredLeft);
    }
    void resized() override {
        source.setBounds(180, 70, 140, 26); bypass.setBounds(335, 70, 90, 26);
        knobs[0].setBounds(110, 105, 220, 220); labels[0].setBounds(170, 300, 100, 20);
        for (int i = 1; i < 7; ++i) {
            const int x = 45 + ((i - 1) % 3) * 125, y = 430 + ((i - 1) / 3) * 92;
            knobs[i].setBounds(x, y, 100, 68); labels[i].setBounds(x, y + 66, 100, 20);
        }
    }
private:
    void timerCallback() override { repaint(); }
    DropTunerProcessor& proc;
    juce::LookAndFeel_V4 look;
    juce::Slider knobs[7];
    juce::Label labels[7];
    juce::ComboBox source;
    juce::ToggleButton bypass { "BYPASS" };
    std::unique_ptr<APVTS::SliderAttachment> att[7];
    std::unique_ptr<APVTS::ComboBoxAttachment> sourceAtt;
    std::unique_ptr<APVTS::ButtonAttachment> bypassAtt;
};

juce::AudioProcessorEditor* DropTunerProcessor::createEditor() { return new DropTunerEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DropTunerProcessor(); }
