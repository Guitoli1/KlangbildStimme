#pragma once

// Echo und Hall der Lupe: dieselbe Rechnung wie in Klangbild Echo und Klangbild Platte, damit gesicherte Presets
// dort genauso klingen. Was hier nicht einstellbar ist, steht unten als fester Wert und geht mit ins Preset.

#include <juce_audio_basics/juce_audio_basics.h>
#include "EchoDsp.h"
#include "PlateDsp.h"
#include "EQDsp.h"

namespace room
{
constexpr float echoAge = 2.0f, echoDrive = 2.0f, echoTone = 5.0f;                                       // 0 … 10 wie in Klangbild Echo
constexpr float hallDamping = 45.0f, hallPre = 15.0f, hallLowCut = 150.0f, hallWidth = 100.0f, hallMod = 30.0f;   // wie in Klangbild Platte
constexpr float maxEchoMs = 700.0f;
// Umrechnung für das Modul Raum im Kanalzug (Bandecho und Federhall), auf gleiche Lautstärke von Echo und Hall gemessen
constexpr float raumEcho = 1.45f, raumFeedback = 11.5f, raumHall = 0.66f;

struct Settings
{
    float echoMs = 350, echoRepeat = 3, echoMix = 0;                 // ms, 0 … 10, %
    float hallSeconds = 1.8f, hallMix = 0;                           // s, %
};

class Echo
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        tape.prepare ((int) (0.75 * 1.05 * sr) + 64);
        hp.setCutoff (110.0, sr);
        const float age = echoAge * 0.1f;
        const double fc = 1400.0 * std::pow (6.0, echoTone * 0.1) * (1.0 - 0.45 * age);
        lp.setCutoff (fc, sr); lp2.setCutoff (fc * 1.6, sr);
        wowDepth = 0.0004f + 0.0045f * age * age; flutterDepth = 0.00008f + 0.0009f * age * age;
        glide = 1.0f - (float) std::exp (-1.0 / (0.12 * sr));
        delay = -1; reset();
    }
    void reset() { tape.reset(); hp.reset(); lp.reset(); lp2.reset(); wow = flutter = drift = 0; }
    void setTime (float ms) { target = juce::jlimit (30.0f, maxEchoMs, ms) * 0.001 * sr; if (delay < 0) delay = target; }
    void setFeedback (float f) { fb = f * 0.115f; }

    float process (float x) noexcept                                 // nur der Echo-Anteil bei 100 %
    {
        delay += (target - delay) * glide;
        advance (wow, 0.55); advance (flutter, 7.3); advance (drift, 0.13);
        constexpr double twoPi = 6.283185307179586;
        const float mod = 1.0f + wowDepth * (float) (std::sin (twoPi * wow) + 0.5 * std::sin (twoPi * drift)) + flutterDepth * (float) std::sin (twoPi * flutter);
        const float a = tape.read (juce::jmax (4.0f, (float) delay * mod));
        const float g = 1.0f + 0.3f * echoDrive;
        float rec = x + fb * a;
        rec = std::tanh (rec * g) / g;
        tape.push (lp2.lp (lp.lp (hp.hp (rec))));
        return a * wetScale;
    }
private:
    void advance (double& p, double hz) noexcept { p += hz / sr; if (p >= 1.0) p -= 1.0; }
    const float wetScale = std::pow (1.0f + 0.3f * echoDrive, 0.35f) * 1.25f;
    echo::TapeLine tape;
    echo::OnePole hp, lp, lp2;
    double sr = 48000, wow = 0, flutter = 0, drift = 0, delay = -1, target = 0;
    float glide = 0, fb = 0, wowDepth = 0, flutterDepth = 0;
};

class Hall
{
public:
    void prepare (double sampleRate)
    {
        reverb.prepare (sampleRate, 0.26);
        lowCut = eq::makeHighPass (sampleRate, hallLowCut, 0.7071);
        l.reset(); r.reset(); now = -1;
    }
    void reset() { reverb.reset(); l.reset(); r.reset(); }
    void setTime (float seconds)
    {
        if (juce::exactlyEqual (seconds, now)) return;
        now = seconds;
        reverb.setParams (seconds, damping * 0.01f, pre, hallMod * 0.01f);
        scale = std::pow (2.0f / seconds, 0.15f);
    }
    void process (float x, float& outL, float& outR) noexcept        // nur der Hall-Anteil bei 100 %
    {
        reverb.process (x, outL, outR);
        outL = (float) l.process (lowCut, outL) * scale; outR = (float) r.process (lowCut, outR) * scale;
    }
    float damping = hallDamping, pre = hallPre;                      // beim Anlernen verändert
private:
    plate::Reverb reverb;
    eq::Coeffs lowCut;
    eq::BiquadState l, r;
    float now = -1, scale = 1;
};
} // namespace room
