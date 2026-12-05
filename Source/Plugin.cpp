#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "Fx.h"

class TransFX : public juce::AudioProcessor {
public:
    TransFX()
        : AudioProcessor(BusesProperties()
              .withInput("Input", juce::AudioChannelSet::stereo(), true)
              .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
          state(*this, nullptr, "TransFX", layout()) {}

    static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
        using namespace juce;
        auto id = [](const char* s) { return ParameterID { s, 1 }; };
        return {
            std::make_unique<AudioParameterBool>(id("tape"), "Tape Stop", false),
            std::make_unique<AudioParameterFloat>(id("tapeTime"), "Tape Tiempo (s)",
                NormalisableRange<float>(0.1f, 4.0f, 0.01f), 1.0f),
            std::make_unique<AudioParameterBool>(id("stutter"), "Stutter", false),
            std::make_unique<AudioParameterChoice>(id("slice"), "Stutter Division",
                StringArray { "1/4", "1/8", "1/16", "1/32" }, 1),
            std::make_unique<AudioParameterFloat>(id("filter"), "Filtro (bajos - altos)",
                NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.0f),
            std::make_unique<AudioParameterFloat>(id("echo"), "Eco",
                NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f),
            std::make_unique<AudioParameterFloat>(id("reverb"), "Reverb",
                NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f)
        };
    }

    void prepareToPlay(double sampleRate, int) override {
        engine.prepare(sampleRate);
        reverb.setSampleRate(sampleRate);
        reverb.reset();
    }
    void releaseResources() override {}

    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
            && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        if (buffer.getNumChannels() < 2) return;
        auto value = [this](const char* s) { return state.getRawParameterValue(s)->load(); };

        FxParams p;
        p.tape = value("tape") > 0.5f;
        p.tapeSeconds = value("tapeTime");
        p.stutter = value("stutter") > 0.5f;
        const double slices[] = { 1.0, 0.5, 0.25, 0.125 };
        p.sliceBeats = slices[juce::jlimit(0, 3, (int)value("slice"))];
        p.filter = value("filter");
        p.echo = value("echo");
        if (auto* head = getPlayHead())
            if (auto pos = head->getPosition())
                if (auto bpm = pos->getBpm())
                    p.bpm = *bpm;

        auto* l = buffer.getWritePointer(0);
        auto* r = buffer.getWritePointer(1);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            engine.process(l[i], r[i], p);

        const float amount = value("reverb");
        juce::Reverb::Parameters rv;
        rv.roomSize = 0.85f;
        rv.wetLevel = amount * 0.4f;
        rv.dryLevel = 0.5f;   // juce::Reverb duplica la senal seca: 0.5 = nivel original
        rv.width = 1.0f;
        reverb.setParameters(rv);
        reverb.processStereo(l, r, buffer.getNumSamples());
    }

    juce::AudioProcessorEditor* createEditor() override {
        return new juce::GenericAudioProcessorEditor(*this);
    }
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "TransFX"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& data) override {
        if (auto xml = state.copyState().createXml())
            copyXmlToBinary(*xml, data);
    }
    void setStateInformation(const void* data, int bytes) override {
        if (auto xml = getXmlFromBinary(data, bytes))
            if (xml->hasTagName(state.state.getType()))
                state.replaceState(juce::ValueTree::fromXml(*xml));
    }

private:
    juce::AudioProcessorValueTreeState state;
    FxEngine engine;
    juce::Reverb reverb;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TransFX(); }
