#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

namespace
{
using APF = juce::AudioParameterFloat;
using Attr = juce::AudioParameterFloatAttributes;
juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
Attr withText (std::function<juce::String (float)> f)
{
    return Attr().withStringFromValueFunction ([f] (float v, int) { return f (v); })
                 .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); });
}
Attr db() { return withText ([] (float v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }); }
Attr hz() { return withText ([] (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }); }
Attr percent() { return withText ([] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }); }
Attr ms() { return withText ([] (float v) { return juce::String (juce::roundToInt (v)) + " ms"; }); }
Attr seconds() { return withText ([] (float v) { return juce::String (v, 1) + " s"; }); }
const char* const ids[] = { "hpf", "dsfreq", "dsamount", "comp", "warmth", "presence", "air", "out", "tube", "listen", "echo", "echotime", "hall", "halltime" };
Attr s10() { return withText ([] (float v) { return juce::String (v, 1); }); }
}

juce::AudioProcessorValueTreeState::ParameterLayout StimmeAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<APF> (juce::ParameterID { "hpf", 1 }, "Trittschallfilter", juce::NormalisableRange<float> (40.0f, 300.0f, 1.0f, 0.5f), 80.0f, hz()));
    l.add (std::make_unique<APF> (juce::ParameterID { "dsfreq", 1 }, "De-Esser Frequenz", juce::NormalisableRange<float> (3000.0f, 10000.0f, 10.0f, 0.6f), 6000.0f, hz()));
    l.add (std::make_unique<APF> (juce::ParameterID { "dsamount", 1 }, u8 ("De-Esser St\xc3\xa4rke"), juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f), 3.0f, s10()));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "listen", 1 }, u8 ("De-Esser abh\xc3\xb6ren"), false));
    l.add (std::make_unique<APF> (juce::ParameterID { "comp", 1 }, "Kompression", juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f), 3.0f, s10()));
    l.add (std::make_unique<APF> (juce::ParameterID { "warmth", 1 }, u8 ("W\xc3\xa4rme"), juce::NormalisableRange<float> (-6.0f, 6.0f, 0.1f), 0.0f, db()));
    l.add (std::make_unique<APF> (juce::ParameterID { "presence", 1 }, u8 ("Pr\xc3\xa4senz"), juce::NormalisableRange<float> (-8.0f, 8.0f, 0.1f), 0.0f, db()));
    l.add (std::make_unique<APF> (juce::ParameterID { "air", 1 }, "Luft", juce::NormalisableRange<float> (-8.0f, 8.0f, 0.1f), 0.0f, db()));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "tube", 1 }, u8 ("R\xc3\xb6hre"), false));
    l.add (std::make_unique<APF> (juce::ParameterID { "out", 1 }, "Ausgang", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db()));
    l.add (std::make_unique<APF> (juce::ParameterID { "echo", 1 }, "Echo", juce::NormalisableRange<float> (0.0f, 60.0f, 0.1f, 0.7f), 0.0f, percent()));
    l.add (std::make_unique<APF> (juce::ParameterID { "echotime", 1 }, "Echo Zeit", juce::NormalisableRange<float> (60.0f, 700.0f, 1.0f, 0.6f), 350.0f, ms()));
    l.add (std::make_unique<APF> (juce::ParameterID { "hall", 1 }, "Hall", juce::NormalisableRange<float> (0.0f, 60.0f, 0.1f, 0.7f), 0.0f, percent()));
    l.add (std::make_unique<APF> (juce::ParameterID { "halltime", 1 }, u8 ("Hall L\xc3\xa4nge"), juce::NormalisableRange<float> (0.4f, 6.0f, 0.05f, 0.5f), 1.8f, seconds()));
    return l;
}

const std::vector<StimmeAudioProcessor::Preset>& StimmeAudioProcessor::presets()
{
    static const std::vector<Preset> p = {
        { "Standard",                            { { "hpf", 80 },  { "dsfreq", 6000 }, { "dsamount", 3 },   { "comp", 3 },   { "warmth", 0 },    { "presence", 0 },  { "air", 0 },  { "tube", 0 }, { "out", 0 } } },
        { "Soul-Gesang \xe2\x80\x93 warm",       { { "hpf", 90 },  { "dsfreq", 6500 }, { "dsamount", 4 },   { "comp", 5 },   { "warmth", 2 },    { "presence", 1.5f },{ "air", 2 }, { "tube", 1 }, { "out", -1.0f } } },
        { "Blues \xe2\x80\x93 rau mit Biss",     { { "hpf", 110 }, { "dsfreq", 6000 }, { "dsamount", 3 },   { "comp", 6 },   { "warmth", 1 },    { "presence", 3.5f },{ "air", 0 }, { "tube", 1 }, { "out", -1.0f } } },
        { "Ballade \xe2\x80\x93 nah & offen",    { { "hpf", 80 },  { "dsfreq", 7000 }, { "dsamount", 5 },   { "comp", 5 },   { "warmth", 1.5f }, { "presence", 0.5f },{ "air", 4 }, { "tube", 0 }, { "out", -1.0f } } },
        { "Rock \xe2\x80\x93 nach vorne",        { { "hpf", 120 }, { "dsfreq", 6000 }, { "dsamount", 5 },   { "comp", 7 },   { "warmth", -1 },   { "presence", 4 },  { "air", 3 },  { "tube", 1 }, { "out", 0 } } },
        { "Background-Chor",                     { { "hpf", 200 }, { "dsfreq", 6500 }, { "dsamount", 6 },   { "comp", 6 },   { "warmth", -2 },   { "presence", -2 }, { "air", 2 },  { "tube", 0 }, { "out", 1.0f } } },
        { "Scharfe Stimme z\xc3\xa4hmen",        { { "hpf", 90 },  { "dsfreq", 5500 }, { "dsamount", 8 },   { "comp", 4 },   { "warmth", 1.5f }, { "presence", -2.5f },{ "air", -1 },{ "tube", 1 }, { "out", 0 } } },
        { "Sprache / Ansage",                    { { "hpf", 100 }, { "dsfreq", 6000 }, { "dsamount", 6 },   { "comp", 6.5f },{ "warmth", 1 },    { "presence", 2 },  { "air", 1 },  { "tube", 0 }, { "out", 0 } } },
        { "Mundharmonika",                       { { "hpf", 150 }, { "dsfreq", 8000 }, { "dsamount", 0 },   { "comp", 5 },   { "warmth", 3 },    { "presence", 2 },  { "air", -3 }, { "tube", 1 }, { "out", -1.5f } } },
    };
    return p;
}

void StimmeAudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size()))
        return;
    currentProgram = index;
    for (auto& [id, value] : presets()[(size_t) index].values)
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
}

const juce::String StimmeAudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, (int) presets().size())
               ? juce::String (juce::CharPointer_UTF8 (presets()[(size_t) index].name)) : juce::String();
}

StimmeAudioProcessor::StimmeAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildStimme", createLayout())
{
    for (size_t i = 0; i < values.size(); ++i) values[i] = apvts.getRawParameterValue (ids[i]);
}

stimme::Settings StimmeAudioProcessor::getSettings() const
{
    const auto v = [this] (size_t i) { return values[i]->load(); };
    stimme::Settings s;
    s.hpf = v (0); s.dsfreq = v (1); s.dsamount = v (2); s.comp = v (3); s.warmth = v (4); s.presence = v (5); s.air = v (6); s.out = v (7);
    s.tube = v (8) > 0.5f; s.listen = v (9) > 0.5f;
    s.echo = v (10); s.echoMs = v (11); s.hall = v (12); s.hallSeconds = v (13);
    return s;
}

void StimmeAudioProcessor::applySettings (const stimme::Settings& s)
{
    const float v[] = { s.hpf, s.dsfreq, s.dsamount, s.comp, s.warmth, s.presence, s.air, s.out, s.tube ? 1.0f : 0.0f, s.listen ? 1.0f : 0.0f, s.echo, s.echoMs, s.hall, s.hallSeconds };
    for (size_t i = 0; i < values.size(); ++i)
        if (auto* p = apvts.getParameter (ids[i]))
        {
            p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v[i])); p->endChangeGesture();
        }
}

double StimmeAudioProcessor::getTailLengthSeconds() const
{
    const auto s = getSettings();
    return juce::jmax (s.echo > 0 ? 1.5 : 0.0, s.hall > 0 ? (double) s.hallSeconds : 0.0);
}

bool StimmeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (out == mono || out == stereo) && (in == out || (in == mono && out == stereo));      // Mono → Stereo: für den Hall
}

void StimmeAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    strip.prepare (sr, getSettings());
    updateLoops();
    vuCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
    vuState = 0;
}

void StimmeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), numCh = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels(), 2);
    if (numCh == 0 || n == 0)
        return;
    if (numCh > 1 && getTotalNumInputChannels() == 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);
    float* d[2] = { buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : nullptr };
    take.feed (d[0], d[1], n);

    // Vorbild oder eigene Aufnahme in Schleife statt des Eingangs, mit kurzer Blende beim Umschalten
    const int wanted = monitor.load();
    const juce::SpinLock::ScopedTryLockType tl (loopLock);
    const auto playLoop = [&] (const juce::AudioBuffer<float>& b, int& pos)
    {
        const int len = tl.isLocked() ? b.getNumSamples() : 0;
        for (int i = 0; i < n; ++i)
        {
            if (len > 0 && pos >= len) pos = 0;
            for (int ch = 0; ch < numCh; ++ch) d[ch][i] = len > 0 ? b.getSample (juce::jmin (ch, b.getNumChannels() - 1), pos) : 0.0f;
            ++pos;
        }
    };
    if (monitorNow == hearTake) playLoop (ownLoop, ownPos);
    strip.process (getSettings(), d[0], d[1], n);
    if (monitorNow == hearReference) playLoop (refLoop, refPos);
    if (wanted != monitorNow || monitorFade < 1.0f)
    {
        const float step = 1.0f / (0.008f * (float) sr);
        for (int i = 0; i < n; ++i)
        {
            monitorFade = juce::jlimit (0.0f, 1.0f, monitorFade + (wanted != monitorNow ? -step : step));
            for (int ch = 0; ch < numCh; ++ch) d[ch][i] *= monitorFade;
        }
        if (monitorFade <= 0.0f) { monitorNow = wanted; refPos = ownPos = 0; }
    }

    float pk = 0;
    for (int i = 0; i < n; ++i)
    {
        for (int ch = 0; ch < numCh; ++ch) pk = juce::jmax (pk, std::abs (d[ch][i]));
        vuState += (std::abs (d[0][i]) - vuState) * vuCoef;
    }
    compGrDb.store (strip.compGrDb);
    deEssGrDb.store (strip.deEssGrDb);
    vuOut.store (vuState);
    peakOut.store (juce::jmax (pk, peakOut.load()));
}

//==============================================================================
bool StimmeAudioProcessor::openReference (const juce::File& f, juce::String& error)
{
    vorbild::Recording r;
    if (! r.open (f, error)) return false;
    reference = std::move (r);
    setReferenceStart (reference.findStart (excerpt));
    return true;
}

// Erst wenn das Fenster aufgeht: Beim Öffnen eines Projekts soll niemand auf eine Aufnahme warten
void StimmeAudioProcessor::restoreReference()
{
    const auto path = apvts.state.getProperty ("vorbild").toString();
    if (! juce::File::isAbsolutePath (path) || juce::File (path) == reference.file) return;
    vorbild::Recording r; juce::String error;
    if (! r.open (juce::File (path), error)) return;
    const double start = apvts.state.getProperty ("vorbildStart", 0.0);
    reference = std::move (r); result = {}; stage = noReference;
    setReferenceStart (start);
}

void StimmeAudioProcessor::setReferenceStart (double seconds)
{
    refStart = juce::jlimit (0.0, juce::jmax (0.0, reference.seconds - excerpt), seconds);
    apvts.state.setProperty ("vorbild", reference.file.getFullPathName(), nullptr);
    apvts.state.setProperty ("vorbildStart", refStart, nullptr);
    readReference();
    if (stage != waiting && stage != recording) stage = refSound.getNumSamples() > 0 ? ready : noReference;
    if (stage == ready && hasTake()) useTake (own);                  // gleich mit der vorhandenen Aufnahme neu abgleichen
    ++version;
}

void StimmeAudioProcessor::readReference()
{
    refSound.setSize (2, 0);
    if (reference.isOpen()) vorbild::Recording::read (reference.file, refStart, juce::jmin (excerpt, reference.seconds), vorbild::rate, refSound);
    updateLoops();
}

// Beide Schleifen in der Samplerate des Projekts; das Vorbild so laut wie die eigene Stimme
void StimmeAudioProcessor::updateLoops()
{
    const auto convert = [this] (const float* x, int len)
    {
        auto y = irtools::resample (irtools::Buf (x, x + len), vorbild::rate / sr);
        const size_t f = juce::jmin (y.size() / 2, (size_t) (0.02 * sr));
        for (size_t i = 0; i < f; ++i) { const float g = (float) i / (float) f; y[i] *= g; y[y.size() - 1 - i] *= g; }
        return y;
    };
    juce::AudioBuffer<float> a, b;
    if (const int len = refSound.getNumSamples(); len > 0)
    {
        const double have = vorbild::loudnessOf (refSound.getReadPointer (0), refSound.getReadPointer (1), len);
        const double want = result.ok && ! own.empty() ? result.before.lufs : -20.0;
        const float gain = juce::Decibels::decibelsToGain ((float) juce::jlimit (-24.0, 24.0, want - have));
        for (int c = 0; c < 2; ++c)
        {
            const auto y = convert (refSound.getReadPointer (c), len);
            if (c == 0) a.setSize (2, (int) y.size());
            a.copyFrom (c, 0, y.data(), (int) y.size(), gain);
        }
    }
    if (! own.empty())
    {
        const auto y = convert (own.data(), (int) own.size());
        b.setSize (1, (int) y.size()); b.copyFrom (0, 0, y.data(), (int) y.size());
    }
    const juce::SpinLock::ScopedLockType sl (loopLock);
    std::swap (refLoop, a); std::swap (ownLoop, b);
}

void StimmeAudioProcessor::startTake()
{
    if (refSound.getNumSamples() == 0) return;
    matcher.cancel();
    setMonitor (live);
    take.arm (sr);
    stage = waiting; ++version;
    startTimerHz (15);
}

void StimmeAudioProcessor::stopTake()
{
    if (stage != waiting && stage != recording) return;
    take.stop();
    if (take.get() == vorbild::Take::finished) timerCallback();
    else { stage = result.ok ? matched : ready; ++version; }
}

void StimmeAudioProcessor::useTake (std::vector<float> x)
{
    if (refSound.getNumSamples() == 0) return;
    own = std::move (x);
    if (showBefore) applySettings (before); else if (! result.ok) before = getSettings();      // „Vorher“ bleibt der Stand vor dem ersten Abgleich
    showBefore = false;
    before.listen = false;
    matcher.start (refSound, own, before);
    stage = matching; ++version;
    startTimerHz (15);
}

void StimmeAudioProcessor::timerCallback()
{
    if (stage == waiting || stage == recording)
    {
        const auto t = take.get();
        if (t == vorbild::Take::finished)
        {
            double rate = sr;
            auto x = take.take (rate);
            useTake (irtools::resample (x, rate / vorbild::rate));
        }
        else if (const auto now = t == vorbild::Take::recording ? recording : waiting; now != stage) { stage = now; ++version; }
    }
    else if (stage == matching)
    {
        if (! matcher.done) return;
        result = matcher.result;
        stage = result.ok ? matched : failed;
        if (result.ok) { after = result.settings; showBefore = false; applySettings (after); }
        updateLoops();
        ++version;
        stopTimer();
    }
    else stopTimer();
}

void StimmeAudioProcessor::setShowBefore (bool b)
{
    if (! result.ok || b == showBefore) return;
    (showBefore ? before : after) = getSettings();                   // was inzwischen von Hand verändert wurde, bleibt
    showBefore = b;
    applySettings (b ? before : after);
    ++version;
}

void StimmeAudioProcessor::setMonitor (int m)
{
    if (m == hearReference && refSound.getNumSamples() == 0) m = live;
    if (m == hearTake && own.empty()) m = live;
    monitor = m; ++version;
}

void StimmeAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void StimmeAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml (*xml);
    currentProgram = juce::jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("program", 0));
    apvts.replaceState (tree);
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->convertTo0to1 (rp->convertFrom0to1 (rp->getValue())));
}

juce::AudioProcessorEditor* StimmeAudioProcessor::createEditor() { return new kb::ScaledEditor (*this, new StimmeAudioProcessorEditor (*this)); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StimmeAudioProcessor(); }
