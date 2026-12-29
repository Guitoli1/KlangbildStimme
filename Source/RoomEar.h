#pragma once

// Hört Echo und Hall aus einer fertigen Aufnahme heraus.
// Echo: Eine Wiederholung ist eine genaue, leisere Kopie. Im Cepstrum (Spektrum des logarithmierten Spektrums) steht
// dafür bei der Echozeit eine schmale Spitze, bei jeder weiteren Wiederholung eine kleinere. Noch einmal gespielte
// Töne erzeugen das nicht, weil sie nie samplegenau gleich sind.
// Hall: Er füllt die Lücken nach kurzen Tönen und lässt sie gleichmäßig ausklingen. Wie stark, schätzen angelernte Bäume.

#include <juce_dsp/juce_dsp.h>
#include "RoomFx.h"
#include "SoundPrint.h"

namespace room
{
constexpr int numEchoTraits = 12, numHallTraits = 88;

struct Heard
{
    bool ok = false;
    float echoMs = 0;                                                // stärkste Spitze
    std::array<float, numEchoTraits> echo {};
    std::array<float, numHallTraits> hall {};
    Settings settings;                                               // was daraus folgt; Anteil 0 = nichts gehört
};
void judge (Heard&);                                                 // füllt settings (RoomEar.cpp)

// Cepstrum eines Abschnitts, auf 12 kHz heruntergerechnet; Gewicht auf lo … hi Hz
inline std::vector<float> cepstrum (const std::vector<float>& x, double lo, double hi)
{
    constexpr double rate = 12000.0;
    int order = 12;
    while ((1 << order) < (int) x.size()) ++order;
    const int N = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> d ((size_t) N * 2, 0.0f);
    std::copy (x.begin(), x.end(), d.begin());
    fft.performFrequencyOnlyForwardTransform (d.data(), true);
    std::vector<double> l ((size_t) N / 2 + 1), sum ((size_t) N / 2 + 2, 0.0);
    double top = 0;
    for (int i = 0; i <= N / 2; ++i) top = juce::jmax (top, (double) d[(size_t) i]);
    for (int i = 0; i <= N / 2; ++i) { l[(size_t) i] = std::log ((double) d[(size_t) i] * d[(size_t) i] + top * top * 1.0e-9 + 1.0e-30); sum[(size_t) i + 1] = sum[(size_t) i] + l[(size_t) i]; }
    // Nur die feine Welligkeit zählt: geglätteten Verlauf (rund 25 Hz) abziehen
    const int w = juce::jmax (4, (int) (25.0 * N / rate));
    std::fill (d.begin(), d.end(), 0.0f);
    double norm = 0;
    for (int i = 0; i <= N / 2; ++i)
    {
        const double f = i * rate / N;
        if (f < lo || f > hi) continue;
        const int a = juce::jmax (0, i - w), b = juce::jmin (N / 2, i + w);
        const double g = juce::jmin (1.0, (f - lo) / 60.0, (hi - f) / 200.0);
        const double v = juce::jlimit (-4.0, 4.0, l[(size_t) i] - (sum[(size_t) b + 1] - sum[(size_t) a]) / (b - a + 1)) * g;
        norm += g;
        d[(size_t) (2 * i)] = (float) v;
    }
    fft.performRealOnlyInverseTransform (d.data());
    std::vector<float> c ((size_t) (1.45 * rate));
    const float s = (float) (N / juce::jmax (1.0, norm));            // Welligkeit a·2cos(ωT) ergibt a
    for (size_t i = 0; i < c.size() && i < (size_t) N / 2; ++i) c[i] = d[i] * s * 0.5f;
    return c;
}

// x: mono, 48 kHz
inline Heard listen (const float* x, int len)
{
    Heard r;
    if (len < 2 * 48000) return r;

    // auf 12 kHz
    std::vector<float> y ((size_t) len / 4);
    {
        std::array<eq::Coeffs, 3> c { eq::makeLowPass (48000.0, 4800.0, 0.518), eq::makeLowPass (48000.0, 4800.0, 0.707), eq::makeLowPass (48000.0, 4800.0, 1.932) };
        std::array<eq::BiquadState, 3> z;
        for (int i = 0; i < len; ++i)
        {
            float v = x[i];
            for (size_t k = 0; k < 3; ++k) v = z[k].process (c[k], v);
            if (i % 4 == 3) y[(size_t) i / 4] = v;
        }
    }
    // Zwei Bänder: Bandechos eiern, oben ist ihre Kopie deshalb nicht mehr genau
    std::array<std::vector<float>, 2> c { cepstrum (y, 90.0, 900.0), cepstrum (y, 500.0, 4000.0) };
    auto level = [&] (size_t b, double ms, double tol)                                       // Spitze im Umkreis, leicht verschmiert
    {
        const auto& v = c[b];
        const int a = juce::jmax (3, (int) ((ms - tol) * 12.0)), e = juce::jmin ((int) v.size() - 4, (int) ((ms + tol) * 12.0));
        float best = 0; int at = 0;
        for (int i = a; i <= e; ++i) { float s = 0; for (int k = -2; k <= 2; ++k) s += v[(size_t) (i + k)]; if (std::abs (s) > std::abs (best)) { best = s; at = i; } }
        return std::pair { best, at / 12.0 };
    };
    std::array<float, 2> noise {};
    for (size_t b = 0; b < 2; ++b)
    {
        std::vector<float> a;
        for (int i = 60 * 12; i < 1400 * 12; i += 5) { float s = 0; for (int k = -2; k <= 2; ++k) s += c[b][(size_t) (i + k)]; a.push_back (std::abs (s)); }
        noise[b] = juce::jmax (1.0e-5f, lupe::percentile (a, 0.5));
    }
    double at = 0; float score = 0;
    for (int i = 55 * 12; i < 710 * 12; ++i)
    {
        float s = 0;
        for (size_t b = 0; b < 2; ++b) { float v = 0; for (int k = -2; k <= 2; ++k) v += c[b][(size_t) (i + k)]; s = juce::jmax (s, v / noise[b]) + 0.3f * juce::jmin (s, juce::jmax (0.0f, v / noise[b])); }
        // tiefe Töne hinterlassen auch Spitzen, aber nur bei kurzen Zeiten
        s *= (float) juce::jlimit (0.3, 1.0, 0.3 + 0.7 * (i / 12.0 - 55.0) / 40.0);
        if (s > score) { score = s; at = i / 12.0; }
    }
    // Ist die Hälfte oder ein Drittel davon auch deutlich da, war es die zweite oder dritte Wiederholung
    for (int part : { 2, 3 })
        if (at / part > 60.0)
        {
            const auto [a0, t0] = level (0, at / part, 1.5); const auto [a1, t1] = level (1, at / part, 1.0);
            if (juce::jmax (a0 / noise[0], a1 / noise[1]) > 0.55f * score) { at = a0 / noise[0] > a1 / noise[1] ? t0 : t1; break; }
        }
    r.echoMs = (float) at;
    const auto l1 = level (0, at, 0.8).first, h1 = level (1, at, 0.5).first, l2 = level (0, at * 2, 1.6).first, h2 = level (1, at * 2, 1.0).first, l3 = level (0, juce::jmin (1400.0, at * 3), 2.4).first;
    r.echo = { score, l1, h1, l2, h2, l3, l1 / noise[0], h1 / noise[1], l2 / noise[0], h2 / noise[1], (float) at, noise[0] };

    // Hall: Pegelverlauf in 28 schmalen Bändern (250 Hz … 5,7 kHz) alle 10 ms. Nach dem Ende eines Tons fällt ein trockenes
    // Band rasch ins Leere, mit Hall nur bis zum Hallpegel und dann gleichmäßig weiter
    std::vector<float> t;
    {
        constexpr double low = 24000.0;
        constexpr int order = 10, N = 1 << order, hop = 240, numBands = 28;
        std::vector<float> z ((size_t) len / 2);
        for (size_t i = 0; i < z.size(); ++i) z[i] = 0.25f * (i > 0 ? x[2 * i - 1] : 0.0f) + 0.5f * x[2 * i] + 0.25f * x[2 * i + 1];
        juce::dsp::FFT fft (order);
        juce::dsp::WindowingFunction<float> win ((size_t) N, juce::dsp::WindowingFunction<float>::hann, false);
        const int frames = ((int) z.size() - N) / hop + 1;
        std::vector<std::vector<float>> amp ((size_t) numBands, std::vector<float> ((size_t) frames)), db = amp;
        std::array<std::pair<int, int>, numBands> range;
        for (int k = 0; k < numBands; ++k)
        {
            const double c = 250.0 * std::pow (2.0, k / 6.0), half = std::pow (2.0, 1.0 / 12.0), bin = low / N;
            const int a = juce::jmax (1, (int) (c / half / bin));
            range[(size_t) k] = { a, juce::jmax (a + 1, (int) std::ceil (c * half / bin)) };
        }
        std::vector<float> d ((size_t) N * 2);
        for (int f = 0; f < frames; ++f)
        {
            std::copy_n (z.begin() + f * hop, N, d.begin());
            win.multiplyWithWindowingTable (d.data(), (size_t) N);
            fft.performFrequencyOnlyForwardTransform (d.data(), true);
            for (size_t k = 0; k < (size_t) numBands; ++k)
            {
                float e = 0;
                for (int i = range[k].first; i < range[k].second; ++i) e += d[(size_t) i] * d[(size_t) i];
                amp[k][(size_t) f] = std::sqrt (e / (float) (range[k].second - range[k].first));
            }
        }
        for (size_t k = 0; k < (size_t) numBands; ++k)
        {
            std::vector<float> l ((size_t) frames);
            for (size_t f = 0; f < l.size(); ++f) l[f] = 20.0f * std::log10 (amp[k][f] + 1.0e-5f);
            const float top = lupe::percentile (l, 0.97);
            for (size_t f = 0; f < l.size(); ++f) db[k][f] = juce::jmax (-60.0f, l[f] - top);
        }
        auto add = [&t] (const std::vector<float>& v, std::initializer_list<double> ps, size_t need = 3) { for (double p : ps) t.push_back (v.size() >= need ? lupe::percentile (v, p) : -1.0f); };
        for (auto [from, to] : { std::pair { 0, 10 }, { 10, 20 }, { 20, numBands } })
        {
            std::vector<float> knee, slope, early;
            for (int k = from; k < to; ++k)
            {
                const auto& raw = db[(size_t) k];
                std::vector<float> g (raw.size());
                for (size_t i = 0; i < g.size(); ++i) g[i] = (raw[i > 0 ? i - 1 : 0] + raw[i] + raw[juce::jmin (raw.size() - 1, i + 1)]) / 3.0f;
                int last = -20;
                for (int i = 1; i + 61 < (int) g.size(); ++i)
                {
                    auto fall = [&] (int j) { return g[(size_t) j] - g[(size_t) j + 8]; };
                    const float v = fall (i);
                    if (v < 7.0f || g[(size_t) i] < -22.0f || v < fall (i - 1) || v < fall (i + 1) || i - last < 8) continue;
                    last = i;
                    knee.push_back (v);
                    const int s = i + 8;
                    int m = 0;
                    while (m < 44 && g[(size_t) (s + m + 1)] - g[(size_t) (s + m)] <= 1.2f) ++m;
                    if (m < 10) continue;
                    double sx = 0, sy = 0, sxy = 0, sxx = 0;
                    for (int j = 0; j < m; ++j) { const double y2 = g[(size_t) (s + j)]; sx += j; sy += y2; sxy += j * y2; sxx += (double) j * j; }
                    slope.push_back ((float) (-(m * sxy - sx * sy) / (m * sxx - sx * sx) * 100.0));             // dB/s
                    const int q = juce::jmin (m, 12);
                    early.push_back (-(g[(size_t) (s + q - 1)] - g[(size_t) s]) / (float) q * 100.0f);
                }
            }
            add (knee, { 0.5, 0.8 }); add (slope, { 0.2, 0.4, 0.6, 0.8 }); add (early, { 0.3, 0.6 });
            t.push_back ((float) knee.size() / (float) frames * 100.0f); t.push_back ((float) slope.size() / (float) (knee.size() + 1));
            for (size_t step : { (size_t) 5, (size_t) 10, (size_t) 20 })
            {
                std::vector<float> f;
                for (int k = from; k < to; ++k) { const auto& g = db[(size_t) k]; for (size_t i = 0; i + 20 < g.size(); ++i) if (g[i] > -25.0f) f.push_back (g[i] - g[i + step]); }
                add (f, { 0.75, 0.9, 0.97 });
            }
            std::vector<float> valley;
            for (int k = from; k < to; ++k)
            {
                const auto& g = db[(size_t) k];
                for (size_t i = 0; i + 30 <= g.size(); i += 15) { const auto [a, b] = std::minmax_element (g.begin() + (std::ptrdiff_t) i, g.begin() + (std::ptrdiff_t) i + 30); valley.push_back (*b - *a); }
            }
            add (valley, { 0.3, 0.6, 0.9 });
            // Wie schnell schwankt der Pegel? Hall verschmiert die schnellen Schwankungen
            constexpr int mo = 11, M = 1 << mo;
            juce::dsp::FFT mf (mo);
            std::array<double, 6> e {};
            std::vector<float> h ((size_t) M * 2);
            for (int k = from; k < to; ++k)
            {
                const auto& v = amp[(size_t) k];
                const int n = juce::jmin (M, frames);
                double mean = 1.0e-9; for (int i = 0; i < n; ++i) mean += v[(size_t) i] / n;
                std::fill (h.begin(), h.end(), 0.0f);
                for (int i = 0; i < n; ++i) h[(size_t) i] = (float) (v[(size_t) i] / mean) - 1.0f;
                mf.performFrequencyOnlyForwardTransform (h.data(), true);
                for (int i = 1; i < M / 2; ++i)
                {
                    const double hz = i * 100.0 / M;
                    const int b = hz < 0.3 ? -1 : hz < 1 ? 0 : hz < 2 ? 1 : hz < 4 ? 2 : hz < 8 ? 3 : hz < 16 ? 4 : hz < 32 ? 5 : -1;
                    if (b >= 0) e[(size_t) b] += (double) h[(size_t) i] * h[(size_t) i];
                }
            }
            double all = 1.0e-12; for (double v : e) all += v;
            for (double v : e) t.push_back ((float) std::log (v / all + 1.0e-6));
        }
    }
    for (float v : { score, l1, l2, (float) at }) t.push_back (v);
    jassert ((int) t.size() == numHallTraits);
    for (size_t i = 0; i < r.hall.size() && i < t.size(); ++i) r.hall[i] = std::isfinite (t[i]) ? t[i] : 0.0f;
    r.ok = true;
    return r;
}
} // namespace room
