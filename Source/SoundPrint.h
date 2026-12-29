#pragma once

// Fingerabdruck einer Gitarrenaufnahme: wie sie klingt (mittlerer Frequenzgang) und wie sie sich verhält
// (Dynamik, Dichte der Obertöne, Ausklingen). Das Verhalten verrät die Zerre, und zwar unabhängig vom EQ:
// Alle Maße beziehen sich auf den zeitlichen Mittelwert des jeweiligen Frequenzbands.

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "IrTools.h"

namespace lupe
{
constexpr double rate = 48000.0;
constexpr int numTraits = 32;
enum Instrument { guitar = 0, bass };

struct Print
{
    irtools::Curve level {};                                         // Leistung je 1/6 Oktave in dB (nicht normiert)
    std::array<float, numTraits> traits {};
    float activeDb = -100;                                           // Pegel in den gespielten Stellen
    bool ok = false;
    irtools::Curve shape() const { auto c = level; const float m = irtools::bandMean (c, 100, 5000); for (float& v : c) v = juce::jmax (-90.0f, v - m); return c; }
};

inline float percentile (std::vector<float> v, double p)
{
    if (v.empty()) return 0;
    const size_t k = (size_t) (p * (double) (v.size() - 1));
    std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) k, v.end());
    return v[k];
}

inline Print makePrint (const float* x, int len, Instrument what = guitar)      // mono, 48 kHz
{
    Print r;
    const int first = what == bass ? 3 : 7;                          // darunter liegen nur Brummen und Trittschall
    constexpr int order = 12, N = 1 << order, hop = 1024;            // 85 ms, alle 21 ms
    if (len < N * 4) return r;
    static thread_local juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) N), d ((size_t) N * 2);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N);
    const int frames = (len - N) / hop + 1;
    std::vector<std::vector<float>> spec ((size_t) frames, std::vector<float> ((size_t) N / 2 + 1));
    std::vector<float> total ((size_t) frames);
    for (int t = 0; t < frames; ++t)
    {
        std::fill (d.begin(), d.end(), 0.0f);
        for (int i = 0; i < N; ++i) d[(size_t) i] = x[t * hop + i] * win[(size_t) i];
        fft.performFrequencyOnlyForwardTransform (d.data(), true);
        double e = 0;
        for (int i = 0; i <= N / 2; ++i) { const float p = d[(size_t) i] * d[(size_t) i] * (4.0f / (1.5f * (float) N * (float) N)) * 2.0f; spec[(size_t) t][(size_t) i] = p; if (i >= first) e += p; }
        total[(size_t) t] = (float) (10.0 * std::log10 (e + 1.0e-12));
    }
    // Pausen zählen nicht
    const float loud = percentile (total, 0.95);
    if (loud < -75.0f) return r;
    std::vector<int> act;
    for (int t = 0; t < frames; ++t) if (total[(size_t) t] > loud - 30.0f) act.push_back (t);
    if (act.size() < 24) return r;

    // Frequenzgang
    std::vector<double> mean ((size_t) N / 2 + 2, 0.0), sum ((size_t) N / 2 + 2, 0.0);
    double e = 0;
    for (int t : act) for (int i = 0; i <= N / 2; ++i) mean[(size_t) i] += spec[(size_t) t][(size_t) i] / (double) act.size();
    for (int i = 0; i <= N / 2; ++i) { sum[(size_t) i + 1] = sum[(size_t) i] + mean[(size_t) i]; if (i >= first) e += mean[(size_t) i]; }
    r.activeDb = (float) (10.0 * std::log10 (e + 1.0e-12));
    const double half = std::pow (2.0, 1.0 / 12.0), bin = rate / N;
    for (int i = 0; i < irtools::numPoints; ++i)
    {
        // Leistung im Band, anteilig an den Rändern: so stimmen auch die Bässe, wo ein Band schmaler ist als ein Bin
        auto cum = [&] (double f) { const double b = juce::jlimit (0.0, (double) N / 2, f / bin + 0.5); const size_t k = (size_t) b; return sum[k] + (b - (double) k) * (sum[juce::jmin (sum.size() - 1, k + 1)] - sum[k]); };
        const double f = irtools::pointFreq (i), w = juce::jmax (f * (half - 1.0 / half), 2.5 * bin);
        const double lo = juce::jmax (0.0, f - w * 0.5), hi = f + w * 0.5;
        r.level[(size_t) i] = (float) (10.0 * std::log10 ((cum (hi) - cum (lo)) / (hi - lo) * f + 1.0e-12));
    }

    // Verhalten: Bänder in dB, jedes auf seinen Mittelwert bezogen
    constexpr int bands = 9;
    const double edge[bands + 1] = { 80, 160, 320, 640, 1280, 2000, 2800, 4000, 5600, 8000 };
    const size_t n = act.size();
    std::vector<std::array<float, bands>> E (n);
    std::array<double, bands> avg {};
    double all = 0;
    for (double v : mean) all += v;
    for (size_t k = 0; k < n; ++k)
        for (int b = 0; b < bands; ++b)
        {
            double s = 0;
            for (int i = (int) (edge[b] / bin); i < (int) (edge[b + 1] / bin); ++i) s += spec[(size_t) act[k]][(size_t) i];
            E[k][(size_t) b] = (float) (10.0 * std::log10 (s + 1.0e-9 * all + 1.0e-20));
            avg[(size_t) b] += E[k][(size_t) b] / (double) n;
        }
    std::vector<float> white (n), high (n), mid (n), low (n), diff (n);
    for (size_t k = 0; k < n; ++k)
    {
        for (int b = 0; b < bands; ++b) E[k][(size_t) b] -= (float) avg[(size_t) b];
        low[k] = (E[k][1] + E[k][2]) * 0.5f; mid[k] = (E[k][3] + E[k][4]) * 0.5f; high[k] = (E[k][5] + E[k][6] + E[k][7]) / 3.0f;
        white[k] = (E[k][1] + E[k][2] + E[k][3] + E[k][4] + E[k][5] + E[k][6]) / 6.0f;
        diff[k] = high[k] - low[k];
    }
    auto spread = [] (const std::vector<float>& v) { return percentile (v, 0.9) - percentile (v, 0.1); };
    // Hängen die Höhen am Anschlag? Und wie schnell ändert sich alles?
    double hh = 0, ll = 0, hl = 0, flux = 0, fluxLow = 0;
    for (size_t k = 0; k < n; ++k) { hh += high[k] * high[k]; ll += low[k] * low[k]; hl += high[k] * low[k]; }
    for (size_t k = 1; k < n; ++k)
    {
        for (int b = 3; b < 8; ++b) flux += std::abs (E[k][(size_t) b] - E[k - 1][(size_t) b]) / 5.0;
        for (int b = 1; b < 3; ++b) fluxLow += std::abs (E[k][(size_t) b] - E[k - 1][(size_t) b]) / 2.0;
    }
    // Wie voll ist es zwischen den Obertönen? 2,5 dB = Rauschen, viel = einzelne saubere Töne
    auto peaky = [&] (double lo, double hi, int width)
    {
        std::vector<float> v;
        for (int t : act)
        {
            double s = 0; int c = 0;
            for (int i = (int) std::ceil (lo / bin); i + width <= (int) (hi / bin); i += width)
            {
                double m = 0, l = 0;
                for (int j = 0; j < width; ++j) { const double p = spec[(size_t) t][(size_t) (i + j)] + 1.0e-13 * all + 1.0e-24; m += p; l += std::log10 (p); }
                s += 10.0 * (std::log10 (m / width) - l / width); ++c;
            }
            v.push_back ((float) (s / c));
        }
        return v;
    };
    const auto p1 = peaky (1000, 4000, 24), p2 = peaky (250, 1000, 16), p3 = peaky (4000, 7000, 24);
    const float m1 = percentile (p1, 0.5), m2 = percentile (p2, 0.5);
    std::vector<float> t { spread (diff), spread (white), spread (high), spread (mid), spread (low), (float) std::sqrt (hh / (double) n),
                           percentile (high, 0.95) - percentile (high, 0.5), percentile (high, 0.5) - percentile (high, 0.05),
                           (float) juce::jlimit (-1.0, 3.0, hl / (ll + 1.0e-6)), (float) (hl / std::sqrt (hh * ll + 1.0e-9)),
                           (float) (flux / (double) (n - 1)), (float) (fluxLow / (double) (n - 1)),
                           m1, m2, percentile (p3, 0.5), percentile (p1, 0.1), percentile (p2, 0.1), percentile (p1, 0.9), m1 - m2 };

    // Kurzzeitverhalten in drei Bändern, je 21 ms: Spitzigkeit, Pegelspanne, Unruhe
    for (auto [lo, hi] : { std::pair { 300.0, 1000.0 }, { 1000.0, 2500.0 }, { 2500.0, 5000.0 } })
    {
        std::array<eq::Coeffs, 4> c { eq::makeHighPass (rate, lo, 0.541), eq::makeHighPass (rate, lo, 1.307), eq::makeLowPass (rate, hi, 0.541), eq::makeLowPass (rate, hi, 1.307) };
        std::array<eq::BiquadState, 4> z;
        constexpr int B = 1024;
        const int blocks = len / B;
        std::vector<double> e2 ((size_t) blocks), e4 ((size_t) blocks), whole ((size_t) blocks); std::vector<float> pk ((size_t) blocks);
        for (int b = 0; b < blocks; ++b)
            for (int i = 0; i < B; ++i)
            {
                double y = x[b * B + i];
                whole[(size_t) b] += y * y / B;
                for (size_t q = 0; q < 4; ++q) y = z[q].process (c[q], y);
                e2[(size_t) b] += y * y / B; e4[(size_t) b] += y * y * y * y / B; pk[(size_t) b] = juce::jmax (pk[(size_t) b], (float) std::abs (y));
            }
        double top = 0;
        for (double v : whole) top = juce::jmax (top, v);
        std::vector<float> kurt, crest, lev, step;
        for (int b = 0; b < blocks; ++b)
        {
            if (whole[(size_t) b] < top * 1.0e-3 || e2[(size_t) b] < 1.0e-20) continue;
            kurt.push_back ((float) (e4[(size_t) b] / (e2[(size_t) b] * e2[(size_t) b]))); crest.push_back ((float) (pk[(size_t) b] / std::sqrt (e2[(size_t) b])));
            lev.push_back ((float) (10.0 * std::log10 (e2[(size_t) b])));
            if (lev.size() > 1) step.push_back (std::abs (lev[lev.size() - 1] - lev[lev.size() - 2]));
        }
        if (step.empty()) step.push_back (0.0f);
        for (float v : { percentile (kurt, 0.5), percentile (crest, 0.5), spread (lev), percentile (step, 0.5) }) t.push_back (v);
    }
    t.push_back (r.activeDb - loud);
    jassert ((int) t.size() == numTraits);
    for (size_t i = 0; i < r.traits.size(); ++i) r.traits[i] = std::isfinite (t[i]) ? t[i] : 0.0f;
    r.ok = true;
    return r;
}
} // namespace lupe
