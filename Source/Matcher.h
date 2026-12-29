#pragma once

// Stellt den Gesangskanal nach einem Vorbild ein: Die eigene, unbearbeitete Aufnahme läuft im Hintergrund immer wieder
// durch denselben Kanalzug, bis Klangfarbe, Zischlaute, Dichte und Raum dem Vorbild möglichst nahe kommen.
// Verglichen werden nur Eigenschaften, die nicht davon abhängen, was gesungen wird.

#include <juce_dsp/juce_dsp.h>
#include "Strip.h"
#include "RoomEar.h"
#include "LoudnessDsp.h"
#include "Reference.h"

namespace vorbild
{
constexpr int numBands = 45;                                         // 1/6 Oktave ab 90 Hz bis 14,5 kHz
inline double bandHz (int i) { return 90.0 * std::pow (2.0, i / 6.0); }

struct Voice                                                         // was eine Gesangsaufnahme ausmacht
{
    bool ok = false;
    std::array<float, numBands> tone {};                             // mittlerer Klang der Töne in dB, 400 … 2500 Hz = 0
    float hiss = 0, hissHz = 7000;                                   // Zischlaute gegenüber den Tönen in dB, und wo sie liegen
    int numHiss = 0;                                                 // Anzahl der 10-ms-Bilder mit Zischlauten
    float spread = 0;                                                // Abstand laut/leise beim Singen in dB (klein = dicht)
    float lowest = 150;                                              // tiefster gesungener Ton, ungefähr
    double lufs = -100;
};

inline float percentile (std::vector<float> v, double p) { return lupe::percentile (std::move (v), p); }

inline double loudnessOf (const float* l, const float* r, int n)
{
    loudness::Meter m; m.prepare (rate, 2);
    for (int i = 0; i < n; ++i) m.process (l[i], r[i], true);
    return m.integrated;
}

inline Voice listen (const float* x, int len)                        // mono, 48 kHz
{
    Voice v;
    constexpr int order = 11, N = 1 << order, hop = 480;
    const int frames = (len - N) / hop + 1;
    if (frames < 150) return v;
    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> win ((size_t) N, juce::dsp::WindowingFunction<float>::hann, false);
    std::vector<std::vector<float>> P ((size_t) frames, std::vector<float> ((size_t) N / 2 + 1));
    std::vector<float> d ((size_t) N * 2), all ((size_t) frames), body ((size_t) frames), top ((size_t) frames);
    const auto bin = [] (double hz) { return juce::jlimit (1, N / 2, juce::roundToInt (hz * N / rate)); };
    const auto db = [] (double p) { return (float) (10.0 * std::log10 (p + 1.0e-12)); };
    for (int f = 0; f < frames; ++f)
    {
        std::copy_n (x + f * hop, N, d.begin());
        win.multiplyWithWindowingTable (d.data(), (size_t) N);
        fft.performFrequencyOnlyForwardTransform (d.data(), true);
        double a = 0, b = 0, t = 0;
        for (int i = bin (80.0); i <= bin (14000.0); ++i)
        {
            const float p = d[(size_t) i] * d[(size_t) i]; P[(size_t) f][(size_t) i] = p;
            a += p; if (i < bin (3000.0)) b += p; if (i >= bin (4500.0)) t += p;
        }
        for (int i = 1; i < bin (80.0); ++i) P[(size_t) f][(size_t) i] = d[(size_t) i] * d[(size_t) i];
        for (int i = bin (14000.0) + 1; i <= N / 2; ++i) P[(size_t) f][(size_t) i] = d[(size_t) i] * d[(size_t) i];
        all[(size_t) f] = db (a); body[(size_t) f] = db (b); top[(size_t) f] = db (t);
    }
    const float loud = percentile (body, 0.95);
    std::vector<int> sung, hiss;
    for (int f = 0; f < frames; ++f)
    {
        if (top[(size_t) f] > body[(size_t) f] && top[(size_t) f] > loud - 38.0f) hiss.push_back (f);
        else if (body[(size_t) f] > loud - 26.0f) sung.push_back (f);
    }
    if (sung.size() < 80) return v;

    std::vector<double> mean ((size_t) N / 2 + 1, 0.0);
    for (int f : sung) for (size_t i = 0; i < mean.size(); ++i) mean[i] += P[(size_t) f][i] / (double) sung.size();
    const auto bands = [&] (const std::vector<double>& m)
    {
        std::array<float, numBands> o {};
        for (int k = 0; k < numBands; ++k)
        {
            const double lo = bandHz (k) * std::pow (2.0, -1.0 / 6.0) * N / rate, hi = bandHz (k) * std::pow (2.0, 1.0 / 6.0) * N / rate;      // Drittel breit
            double s = 0, w = 0;
            for (int i = (int) lo; i <= (int) hi + 1 && i <= N / 2; ++i) { const double q = juce::jlimit (0.0, 1.0, juce::jmin (i + 0.5 - lo, hi - i + 0.5)); s += q * m[(size_t) i]; w += q; }
            o[(size_t) k] = (float) (10.0 * std::log10 (s / juce::jmax (1.0e-6, w) + 1.0e-14));
        }
        return o;
    };
    v.tone = bands (mean);
    float mid = 0; int n = 0;
    for (int k = 0; k < numBands; ++k) if (bandHz (k) >= 400 && bandHz (k) <= 2500) { mid += v.tone[(size_t) k]; ++n; }
    for (float& t : v.tone) t = juce::jmax (-80.0f, t - mid / (float) n);
    for (int k = 0; k < 20; ++k) if (v.tone[(size_t) k] > -14.0f) { v.lowest = (float) bandHz (k); break; }

    v.numHiss = (int) hiss.size();
    if (v.numHiss >= 8)
    {
        std::vector<float> a, b;
        for (int f : hiss) a.push_back (top[(size_t) f]);
        for (int f : sung) b.push_back (body[(size_t) f]);
        v.hiss = percentile (a, 0.8) - percentile (b, 0.7);
        std::fill (mean.begin(), mean.end(), 0.0);
        for (int f : hiss) for (size_t i = 0; i < mean.size(); ++i) mean[i] += P[(size_t) f][i];
        const auto h = bands (mean);
        float best = -200;
        for (int k = 0; k < numBands; ++k) if (bandHz (k) > 3800 && bandHz (k) < 11500 && h[(size_t) k] > best) { best = h[(size_t) k]; v.hissHz = (float) bandHz (k); }
    }

    // Dichte: Wie verschieden laut sind die Silben? Nur ihre lautesten Stellen zählen, denn dazwischen klingt der Hall
    std::vector<float> level ((size_t) frames), peaks;
    for (int f = 0; f < frames; ++f) { double q = 0; int m = 0; for (int k = -3; k <= 3; ++k) if (f + k >= 0 && f + k < frames) { q += std::pow (10.0, body[(size_t) (f + k)] * 0.1); ++m; } level[(size_t) f] = db (q / m); }
    for (int f : sung)
    {
        bool highest = true;
        for (int k = -10; k <= 10 && highest; ++k) if (k != 0 && f + k >= 0 && f + k < frames) highest = level[(size_t) (f + k)] < level[(size_t) f] || (juce::exactlyEqual (level[(size_t) (f + k)], level[(size_t) f]) && k > 0);
        if (highest) peaks.push_back (level[(size_t) f]);
    }
    if (peaks.size() < 10) for (int f : sung) peaks.push_back (level[(size_t) f]);
    v.spread = percentile (peaks, 0.92) - percentile (peaks, 0.2);
    v.lufs = loudnessOf (x, x, len);
    v.ok = true;
    return v;
}

struct Result
{
    bool ok = false;
    stimme::Settings settings;
    Voice wanted, before, after;                                     // Vorbild, eigene Stimme vorher und nachher
    bool hasHiss = false;
};

// Hallmaße einer Aufnahme: Anteil und Länge, wie die angelernten Bäume sie schätzen
struct Space { float wet = 0, logTime = 0, echoMs = 0, echoMix = 0, echoScore = 0; bool ok = false; };
Space listenToSpace (const float* x, int len);

class Matcher : private juce::Thread
{
public:
    Matcher() : juce::Thread ("Klangbild Stimme Vorbild") {}
    ~Matcher() override { stopThread (10000); }
    // reference: stereo, 48 kHz; own: die eigene Aufnahme ohne Bearbeitung, mono, 48 kHz
    void start (juce::AudioBuffer<float> reference, std::vector<float> own, stimme::Settings from)
    {
        stopThread (10000);
        ref = std::move (reference); take = std::move (own); first = from; progress = 0; done = false;
        startThread (juce::Thread::Priority::low);
    }
    void cancel() { stopThread (10000); done = false; }
    bool isRunning() const { return isThreadRunning(); }
    std::atomic<float> progress { 0 };
    std::atomic<bool> done { false };
    Result result;                                                   // gültig, wenn done

    static Result match (const juce::AudioBuffer<float>& reference, const std::vector<float>& own, stimme::Settings from, const std::function<bool (float)>& keepGoing);
private:
    void run() override
    {
        auto r = match (ref, take, first, [this] (float p) { progress = p; return ! threadShouldExit(); });
        if (threadShouldExit()) return;
        result = std::move (r); done = true;
    }
    juce::AudioBuffer<float> ref;
    std::vector<float> take;
    stimme::Settings first;
};
} // namespace vorbild
