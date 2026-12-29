#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Strip.h"
#include "Reference.h"
#include "Matcher.h"

class StimmeAudioProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    StimmeAudioProcessor();
    ~StimmeAudioProcessor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };
    static const std::vector<Preset>& presets();
    int getNumPrograms() override { return (int) presets().size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> compGrDb { 0 }, deEssGrDb { 0 };
    std::atomic<float> vuOut { 0 }, peakOut { 0 };

    //==========================================================================
    // Vorbild: den Kanalzug nach einer Aufnahme einstellen (alles auf dem Message-Thread)
    static constexpr double excerpt = 20.0;                          // so viel vom Vorbild wird angehört
    bool openReference (const juce::File&, juce::String& error);
    void setReferenceStart (double seconds);
    void restoreReference();                                         // die zuletzt benutzte, aus dem Projekt
    const vorbild::Recording& getReference() const { return reference; }
    double getReferenceStart() const { return refStart; }
    enum Stage { noReference = 0, ready, waiting, recording, matching, matched, failed };
    Stage getStage() const { return stage; }
    float getProgress() const { return stage == recording ? (float) take.seconds() : matcher.progress.load(); }      // Sekunden oder 0 … 1
    void startTake();                                                // wartet auf Gesang, stellt danach von selbst ein
    void stopTake();
    void useTake (std::vector<float> mono48k);                       // auch für Tests
    bool hasTake() const { return ! own.empty(); }
    const vorbild::Result& getResult() const { return result; }
    // Vorher und nachher vergleichen
    void setShowBefore (bool);
    bool isShowingBefore() const { return showBefore; }
    // Was zu hören ist: der Eingang, das Vorbild oder die eigene Aufnahme, beide in Schleife
    enum Monitor { live = 0, hearReference, hearTake };
    void setMonitor (int);
    int getMonitor() const { return monitor.load(); }
    std::atomic<int> version { 0 };                                  // steigt, wenn sich hier etwas ändert

    stimme::Settings getSettings() const;
    void applySettings (const stimme::Settings&);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void readReference();
    void updateLoops();

    stimme::Strip strip;
    std::array<std::atomic<float>*, 14> values {};

    vorbild::Recording reference;
    double refStart = 0;
    juce::AudioBuffer<float> refSound;                               // Ausschnitt, 48 kHz
    vorbild::Take take;
    std::vector<float> own;                                          // eigene Aufnahme ohne Bearbeitung, 48 kHz
    vorbild::Matcher matcher;
    vorbild::Result result;
    stimme::Settings before, after;
    bool showBefore = false;
    Stage stage = noReference;

    juce::SpinLock loopLock;
    juce::AudioBuffer<float> refLoop, ownLoop;                       // Projekt-Samplerate
    int refPos = 0, ownPos = 0, monitorNow = live;
    float monitorFade = 1;
    std::atomic<int> monitor { live };

    float vuState = 0, vuCoef = 0.001f;
    int currentProgram = 0;
    double sr = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StimmeAudioProcessor)
};
