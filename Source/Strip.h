#pragma once

// Der ganze Gesangskanal als ein Baustein. Das Plugin spielt damit, und „Vorbild“ probiert damit im Hintergrund
// Einstellungen aus: Was dort gut klingt, klingt im Plugin deshalb genauso.

#include <juce_audio_basics/juce_audio_basics.h>
#include "StimmeDsp.h"
#include "RoomFx.h"

namespace stimme
{
struct Settings
{
    float hpf = 80, dsfreq = 6000, dsamount = 3, comp = 3, warmth = 0, presence = 0, air = 0, out = 0;
    bool tube = false, listen = false;
    float echo = 0, echoMs = 350, hall = 0, hallSeconds = 1.8f;      // Anteile in Prozent
};
constexpr float echoRepeat = 2.5f;                                   // 0 … 10 wie in Klangbild Echo

inline float compMakeupDb (float amount) { return juce::jmax (0.0f, amount - 2.5f) * 0.8f; }
constexpr double warmthHz = 250.0, warmthQ = 0.8, presenceHz = 4500.0, presenceQ = 0.9, airHz = 12000.0, airQ = 0.70710678;

class Strip
{
public:
    float compGrDb = 0, deEssGrDb = 0;                               // größte Absenkung im letzten Block

    void prepare (double sampleRate, const Settings& s)
    {
        sr = sampleRate;
        deEsser.prepare (sr); comp.prepare (sr);
        for (auto& ch : st) for (auto& f : ch) f.reset();
        lastFilter.fill (-1.0e9f);
        for (auto* v : { &smMakeup, &smOut, &smTube, &smEcho, &smHall }) v->reset (sr, 0.03);
        smMakeup.setCurrentAndTargetValue (1.0f);
        smOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (s.out));
        smTube.setCurrentAndTargetValue (s.tube ? 1.0f : 0.0f);
        smEcho.setCurrentAndTargetValue (s.echo * 0.01f); smHall.setCurrentAndTargetValue (s.hall * 0.01f);
        roomOn = false;
        echo.prepare (sr); hall.prepare (sr);
    }

    void process (const Settings& s, float* l, float* r, int n)      // r darf fehlen
    {
        const int numCh = r != nullptr ? 2 : 1;
        updateFilters (s);
        comp.setAmount (s.comp);
        smMakeup.setTargetValue (juce::Decibels::decibelsToGain (compMakeupDb (s.comp)));
        smOut.setTargetValue (juce::Decibels::decibelsToGain (s.out));
        smTube.setTargetValue (s.tube ? 1.0f : 0.0f);
        smEcho.setTargetValue (s.listen ? 0.0f : s.echo * 0.01f); smHall.setTargetValue (s.listen ? 0.0f : s.hall * 0.01f);
        // Echo und Hall kosten nur Rechenzeit, wenn sie gebraucht werden
        const bool wantRoom = smEcho.getTargetValue() > 0 || smHall.getTargetValue() > 0 || smEcho.isSmoothing() || smHall.isSmoothing();
        if (wantRoom && ! roomOn) { echo.reset(); hall.reset(); }
        roomOn = wantRoom;
        if (roomOn) { echo.setTime (s.echoMs); echo.setFeedback (echoRepeat); hall.setTime (s.hallSeconds); }

        float* d[2] = { l, r };
        float maxComp = 0, maxDs = 0;
        for (int i = 0; i < n; ++i)
        {
            float x[2] = { d[0][i], d[1] ? d[1][i] : 0.0f };
            // 1) Trittschallfilter
            for (int ch = 0; ch < numCh; ++ch)
                x[ch] = st[(size_t) ch][hp2].process (c[hp2], st[(size_t) ch][hp1].process (c[hp1], x[ch]));
            const float mono = numCh > 1 ? 0.5f * (x[0] + x[1]) : x[0];

            // 2) De-Esser (gekoppelt)
            const float dsGain = deEsser.computeGain (mono, s.dsamount);
            maxDs = juce::jmax (maxDs, deEsser.getReductionDb());
            for (int ch = 0; ch < numCh; ++ch)
                x[ch] = deEsser.apply (ch, x[ch], dsGain, s.listen);

            // 3) Kompressor (nach dem De-Esser, damit Zischlaute ihn nicht auslösen)
            const float gr = s.listen ? 0.0f : (float) comp.process (numCh > 1 ? 0.5f * (x[0] + x[1]) : x[0]);
            maxComp = juce::jmax (maxComp, gr);
            const float g = juce::Decibels::decibelsToGain (-gr) * (s.listen ? 1.0f : smMakeup.getNextValue());
            const float og = smOut.getNextValue(), tube = smTube.getNextValue();

            // 4) Klang und optionale Röhrenwärme
            float y[2] = { 0, 0 };
            for (int ch = 0; ch < numCh; ++ch)
            {
                float v = x[ch] * g;
                if (! s.listen)
                {
                    v = st[(size_t) ch][warmth].process (c[warmth], v);
                    v = st[(size_t) ch][presence].process (c[presence], v);
                    v = st[(size_t) ch][air].process (c[air], v);
                    if (tube > 0.001f)
                    {
                        const float sat = (std::tanh (2.2f * v + 0.1f) - std::tanh (0.1f)) / 2.2f;   // weich, leicht unsymmetrisch
                        v += tube * (sat * 1.08f - v);
                    }
                }
                y[ch] = v;
            }

            // 5) Echo und Hall
            if (roomOn)
            {
                const float m = numCh > 1 ? 0.5f * (y[0] + y[1]) : y[0], e = smEcho.getNextValue() * echo.process (m);
                float hl, hr;
                hall.process (m + e, hl, hr);
                const float h = smHall.getNextValue() * juce::MathConstants<float>::halfPi, dry = std::cos (h), wet = std::sin (h);
                if (numCh > 1) { y[0] = (y[0] + e) * dry + hl * wet; y[1] = (y[1] + e) * dry + hr * wet; }
                else y[0] = (y[0] + e) * dry + 0.5f * (hl + hr) * wet;
            }
            for (int ch = 0; ch < numCh; ++ch) d[ch][i] = y[ch] * og;
        }
        compGrDb = maxComp; deEssGrDb = maxDs;
    }

private:
    void updateFilters (const Settings& s)
    {
        const std::array<float, 5> now { s.hpf, s.dsfreq, s.warmth, s.presence, s.air };
        if (now == lastFilter) return;
        lastFilter = now;
        c[hp1]      = eq::makeHighPass (sr, s.hpf, 0.70710678);
        c[hp2]      = eq::makeHighPass (sr, s.hpf * 0.6, 0.55);      // weicher Übergang, zusammen ~12 dB/Okt
        c[warmth]   = eq::makePeak (sr, warmthHz, warmthQ, s.warmth);
        c[presence] = eq::makePeak (sr, presenceHz, presenceQ, s.presence);
        c[air]      = eq::makeHighShelf (sr, airHz, airQ, s.air);
        deEsser.setFrequency (s.dsfreq);
    }
    enum { hp1, hp2, warmth, presence, air, numStages };
    double sr = 48000.0;
    DeEsser deEsser;
    Compressor comp;
    std::array<eq::Coeffs, numStages> c;
    std::array<std::array<eq::BiquadState, numStages>, 2> st;
    std::array<float, 5> lastFilter {};
    juce::SmoothedValue<float> smMakeup, smOut, smTube, smEcho, smHall;
    room::Echo echo;
    room::Hall hall;
    bool roomOn = false;
};
} // namespace stimme
