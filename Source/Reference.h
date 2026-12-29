#pragma once

// Das Vorbild (eine Aufnahme von der Festplatte) und die eigene Aufnahme (einmal kurz gesungen)

#include <juce_audio_formats/juce_audio_formats.h>
#include "IrTools.h"

namespace vorbild
{
constexpr double rate = 48000.0;

inline juce::AudioFormatManager& formats()
{
    static juce::AudioFormatManager fm;
    static const bool ready = [] { fm.registerBasicFormats(); return true; }();
    juce::ignoreUnused (ready);
    return fm;
}

class Recording
{
public:
    static constexpr int numPeaks = 1200;
    juce::File file;
    double seconds = 0;
    std::vector<float> peaks;                                        // Wellenform, größter Wert 1
    bool isOpen() const { return seconds > 0; }

    bool open (const juce::File& f, juce::String& error)             // liest einmal durch
    {
        const auto u = [] (const char* s) { return juce::String::fromUTF8 (s); };
        std::unique_ptr<juce::AudioFormatReader> r (formats().createReaderFor (f));
        if (r == nullptr || r->lengthInSamples < 1 || r->sampleRate < 8000 || r->numChannels == 0) { error = "Nicht lesbar: " + f.getFileName(); return false; }
        if ((double) r->lengthInSamples < 4.0 * r->sampleRate) { error = u ("Die Aufnahme ist zu kurz, ein paar gesungene Zeilen sollten es sein"); return false; }
        std::vector<float> p ((size_t) numPeaks, 0.0f);
        constexpr int block = 32768;
        juce::AudioBuffer<float> b ((int) juce::jmin (2u, r->numChannels), block);
        float top = 0;
        for (juce::int64 pos = 0; pos < r->lengthInSamples; pos += block)
        {
            const int n = (int) juce::jmin ((juce::int64) block, r->lengthInSamples - pos);
            if (! r->read (&b, 0, n, pos, true, b.getNumChannels() > 1)) { error = "Nicht lesbar: " + f.getFileName(); return false; }
            for (int c = 0; c < b.getNumChannels(); ++c)
                for (int i = 0; i < n; ++i)
                {
                    const float v = std::abs (b.getSample (c, i));
                    if (! std::isfinite (v)) { error = "Fehlerhafte Datei: " + f.getFileName(); return false; }
                    auto& q = p[(size_t) ((pos + i) * numPeaks / r->lengthInSamples)];
                    q = juce::jmax (q, v); top = juce::jmax (top, v);
                }
        }
        if (top < 1.0e-4f) { error = u ("In dieser Aufnahme ist nichts zu hören"); return false; }
        for (float& v : p) v /= top;
        file = f; seconds = (double) r->lengthInSamples / r->sampleRate; peaks = std::move (p);
        return true;
    }
    double findStart (double length) const                           // die Stelle, an der am meisten gesungen wird
    {
        if (seconds <= length) return 0;
        const int w = juce::jlimit (1, numPeaks, (int) (length / seconds * numPeaks));
        double best = -1; int at = 0;
        for (int i = 0; i + w <= numPeaks; i += juce::jmax (1, w / 4))
        {
            double s = 0;
            for (int k = 0; k < w; ++k) s += juce::jmin (0.4f, peaks[(size_t) (i + k)]);
            if (s > best) { best = s; at = i; }
        }
        return (double) at / numPeaks * seconds;
    }
    static bool read (const juce::File& f, double start, double length, double targetRate, juce::AudioBuffer<float>& out)      // stereo
    {
        std::unique_ptr<juce::AudioFormatReader> r (formats().createReaderFor (f));
        if (r == nullptr || r->sampleRate < 8000) return false;
        const auto from = juce::jlimit ((juce::int64) 0, r->lengthInSamples, (juce::int64) (start * r->sampleRate));
        const int n = (int) juce::jmin (r->lengthInSamples - from, (juce::int64) (juce::jlimit (0.5, 60.0, length) * r->sampleRate));
        if (n < 4096) return false;
        juce::AudioBuffer<float> b (2, n);
        if (! r->read (&b, 0, n, from, true, true)) return false;
        if (r->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, n);
        for (int c = 0; c < 2; ++c)
        {
            irtools::Buf x (b.getReadPointer (c), b.getReadPointer (c) + n);
            for (float& v : x) if (! std::isfinite (v)) v = 0;
            x = irtools::resample (x, r->sampleRate / targetRate);
            if (c == 0) out.setSize (2, (int) x.size());
            out.copyFrom (c, 0, x.data(), juce::jmin (out.getNumSamples(), (int) x.size()));
        }
        return true;
    }
};

// Nimmt auf, sobald gesungen wird, und hört nach einer längeren Pause von selbst auf
class Take
{
public:
    enum State { idle = 0, waiting, recording, finished };
    static constexpr double maxSeconds = 40.0, minSeconds = 5.0, pause = 3.0;
    void arm (double sampleRate)                                     // Message-Thread
    {
        std::vector<float> fresh ((size_t) (maxSeconds * sampleRate));
        const juce::SpinLock::ScopedLockType sl (lock);
        buffer.swap (fresh); sr = sampleRate; filled = 0; quiet = 0;
        state = waiting;
    }
    void stop() { const juce::SpinLock::ScopedLockType sl (lock); if (state == recording && filled > minSeconds * sr) state = finished; else state = idle; }
    void cancel() { const juce::SpinLock::ScopedLockType sl (lock); state = idle; }
    State get() const { return (State) state.load(); }
    double seconds() const { return (double) filled.load() / sr; }
    void feed (const float* l, const float* r, int n)                // Audio-Thread; r darf fehlen
    {
        if (state != waiting && state != recording) return;
        const juce::SpinLock::ScopedTryLockType sl (lock);
        if (! sl.isLocked()) return;
        const auto a = juce::FloatVectorOperations::findMinAndMax (l, n);
        const float top = juce::jmax (-a.getStart(), a.getEnd());
        if (state == waiting) { if (top < 0.02f) return; state = recording; loudest = top; }
        loudest = juce::jmax (loudest, top);
        size_t f = (size_t) filled.load();
        for (int i = 0; i < n && f < buffer.size(); ++i) buffer[f++] = r != nullptr ? 0.5f * (l[i] + r[i]) : l[i];
        filled = (int) f;
        quiet = top < juce::jmax (0.003f, loudest * 0.03f) ? quiet + n : 0;
        if (f >= buffer.size()) state = finished;
        else if (quiet > pause * sr) state = (double) f > (minSeconds + pause) * sr ? finished : waiting;
        if (state == waiting) filled = 0;                            // nur kurz geräuspert
    }
    std::vector<float> take (double& sampleRate)                     // Message-Thread, wenn finished
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        std::vector<float> r;
        if (state != finished) return r;
        r.assign (buffer.begin(), buffer.begin() + juce::jmax (0, filled.load() - juce::jmax (0, quiet - (int) (0.3 * sr))));
        sampleRate = sr; state = idle; buffer.clear(); filled = 0;
        return r;
    }
private:
    juce::SpinLock lock;
    std::vector<float> buffer;
    std::atomic<int> filled { 0 }, state { idle };
    int quiet = 0;
    float loudest = 0;
    double sr = 48000;
};
} // namespace vorbild
