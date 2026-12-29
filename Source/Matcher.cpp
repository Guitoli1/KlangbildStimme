#include "Matcher.h"
#include "RoomTrees.h"

namespace vorbild
{
constexpr float echoLimit = 21.5f;                                   // gesprochene und gesungene Silben ähneln sich auch von selbst

Space listenToSpace (const float* x, int len)
{
    Space s;
    auto h = room::listen (x, len);
    if (! h.ok) return s;
    room::judge (h);
    std::array<float, room::numEchoTraits + room::numHallTraits> t {};
    std::copy (h.echo.begin(), h.echo.end(), t.begin());
    std::copy (h.hall.begin(), h.hall.end(), t.begin() + room::numEchoTraits);
    s.wet = lupe::askForest (room::hallMixTrees, t.data()) + room::hallMixBase;
    s.logTime = lupe::askForest (room::hallTimeTrees, t.data()) + room::hallTimeBase;
    s.echoMs = h.settings.echoMs; s.echoMix = h.echo[0] > echoLimit ? h.settings.echoMix : 0.0f; s.echoScore = h.echo[0];
    s.ok = true;
    return s;
}

namespace
{
constexpr int block = 512;
std::vector<float> render (const std::vector<float>& in, const stimme::Settings& s, float* maxHiss = nullptr)       // mono hinein, Mitte heraus
{
    stimme::Strip strip; strip.prepare (rate, s);
    std::vector<float> l (in), r (in);
    float h = 0;
    for (size_t p = 0; p < l.size(); p += block) { strip.process (s, l.data() + p, r.data() + p, (int) juce::jmin ((size_t) block, l.size() - p)); h = juce::jmax (h, strip.deEssGrDb); }
    for (size_t i = 0; i < l.size(); ++i) l[i] = 0.5f * (l[i] + r[i]);
    if (maxHiss != nullptr) *maxHiss = h;
    return l;
}
// Wirkung eines Klangreglers bei 1 dB auf die Bänder
std::array<float, numBands> shapeOf (int which)
{
    std::array<float, numBands> o {};
    const double g = 3.0;
    const auto c = which == 0 ? eq::makePeak (rate, stimme::warmthHz, stimme::warmthQ, g) : which == 1 ? eq::makePeak (rate, stimme::presenceHz, stimme::presenceQ, g) : eq::makeHighShelf (rate, stimme::airHz, stimme::airQ, g);
    eq::BandCoeffs b; b.stage[0] = c; b.numStages = 1;
    float mid = 0; int n = 0;
    for (int k = 0; k < numBands; ++k)
    {
        o[(size_t) k] = (float) (eq::magnitudeDb (b, bandHz (k), rate) / g);
        if (bandHz (k) >= 400 && bandHz (k) <= 2500) { mid += o[(size_t) k]; ++n; }
    }
    for (float& v : o) v -= mid / (float) n;
    return o;
}
}

Result Matcher::match (const juce::AudioBuffer<float>& reference, const std::vector<float>& own, stimme::Settings s, const std::function<bool (float)>& keepGoing)
{
    Result r;
    std::vector<float> ref ((size_t) reference.getNumSamples());
    for (size_t i = 0; i < ref.size(); ++i) ref[i] = 0.5f * (reference.getSample (0, (int) i) + reference.getSample (1, (int) i));
    r.wanted = listen (ref.data(), (int) ref.size());
    r.before = listen (own.data(), (int) own.size());
    if (! r.wanted.ok || ! r.before.ok) return r;
    float step = 0;
    const float steps = 60.0f;
    const auto go = [&] { step += 1.0f; return keepGoing (juce::jmin (0.99f, step / steps)); };

    // Trittschall: richtet sich nach der eigenen Stimme, knapp unter dem tiefsten Ton
    s.hpf = juce::jlimit (60.0f, 180.0f, std::round (r.before.lowest * 0.7f / 5.0f) * 5.0f);
    s.listen = false; s.out = 0; s.warmth = s.presence = s.air = 0; s.comp = 3; s.echo = s.hall = 0;
    r.hasHiss = r.wanted.numHiss >= 8 && r.before.numHiss >= 8;
    if (r.hasHiss) s.dsamount = 0;                                   // sonst bleibt der De-Esser, wie er war
    if (r.before.numHiss >= 8) s.dsfreq = juce::jlimit (3500.0f, 9000.0f, std::round (r.before.hissHz * 0.75f / 100.0f) * 100.0f);

    const std::array<std::array<float, numBands>, 3> shapes { shapeOf (0), shapeOf (1), shapeOf (2) };
    const auto fitTone = [&]
    {
        const auto now = listen (render (own, s).data(), (int) own.size());
        // Kleinste Quadrate mit Zurückhaltung: Zwei Stimmen sind auch ohne Regler nie gleich
        double A[3][4] = {};
        for (int k = 0; k < numBands; ++k)
        {
            const double f = bandHz (k), here = juce::jmin (r.wanted.tone[(size_t) k], r.before.tone[(size_t) k]),
                         w = f < 150 || here < -62.0 ? 0.0 : f < 200 ? 0.4 : 1.0, d = juce::jlimit (-9.0f, 9.0f, r.wanted.tone[(size_t) k] - now.tone[(size_t) k]);
            for (int i = 0; i < 3; ++i) { for (int j = 0; j < 3; ++j) A[i][j] += w * shapes[(size_t) i][(size_t) k] * shapes[(size_t) j][(size_t) k]; A[i][3] += w * shapes[(size_t) i][(size_t) k] * d; }
        }
        const float old[3] = { s.warmth, s.presence, s.air };
        for (int i = 0; i < 3; ++i) { constexpr double hold = 1.5; A[i][i] += hold; A[i][3] -= hold * old[i]; }
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) if (i != j) { const double q = A[j][i] / A[i][i]; for (int k = 0; k < 4; ++k) A[j][k] -= q * A[i][k]; }
        float* g[3] = { &s.warmth, &s.presence, &s.air }; const float lim[3] = { 4.0f, 5.0f, 5.0f };
        for (int i = 0; i < 3; ++i) *g[i] = juce::jlimit (-lim[i], lim[i], old[i] + (float) (A[i][3] / A[i][i]));
    };
    // Regler, der ein Maß stetig kleiner macht: durch Halbieren suchen
    const auto bisect = [&] (float& value, float lo, float hi, float wanted, const std::function<float (const Voice&)>& measure)
    {
        for (int i = 0; i < 5; ++i)
        {
            value = 0.5f * (lo + hi);
            const auto now = listen (render (own, s).data(), (int) own.size());
            if (measure (now) > wanted) lo = value; else hi = value;
            if (! go()) return false;
        }
        value = 0.5f * (lo + hi);
        return true;
    };

    constexpr float usual = 4.0f;
    const auto space = listenToSpace (ref.data(), (int) ref.size());
    for (int round = 0; round < 3; ++round)
    {
        fitTone(); if (! go()) return r;
        if (! bisect (s.comp, 0.0f, 9.0f, r.wanted.spread, [] (const Voice& v) { return v.spread; })) return r;
        s.comp = juce::jlimit (1.0f, 7.0f, usual + 0.75f * (s.comp - usual));      // wer anders singt, ist auch ohne Kompressor anders laut und leise
        if (r.hasHiss && ! bisect (s.dsamount, 0.0f, 9.0f, r.wanted.hiss, [] (const Voice& v) { return v.hiss; })) return r;
        fitTone(); if (! go()) return r;

        // Raum: Hall in verschiedenen Längen auf die eigene Aufnahme legen, bis beide gleich hallig wirken
        if (round == 1 && space.ok)
        {
            auto dry = s; dry.echo = dry.hall = 0;
            const auto x = render (own, dry);
            if (space.echoMix > 0) { s.echoMs = space.echoMs; s.echo = juce::jmin (50.0f, space.echoMix); }
            float best = 1.0e9f, mix = 0, seconds = s.hallSeconds;
            std::vector<float> y (x.size()), hl (x.size());
            room::Echo echo; echo.prepare (rate); echo.setTime (s.echoMs); echo.setFeedback (stimme::echoRepeat);
            std::vector<float> e (x); if (s.echo > 0) for (float& v : e) v += s.echo * 0.01f * echo.process (v);
            for (float t : { 0.7f, 1.1f, 1.7f, 2.6f, 4.0f })
            {
                room::Hall hall; hall.prepare (rate); hall.setTime (t);
                for (size_t i = 0; i < e.size(); ++i) { float a, b; hall.process (e[i], a, b); hl[i] = 0.5f * (a + b); }
                for (float m : { 0.0f, 4.0f, 8.0f, 13.0f, 19.0f, 27.0f, 38.0f })
                {
                    if (m < 1.0f && t > 0.8f) continue;
                    const float h = m * 0.01f * juce::MathConstants<float>::halfPi;
                    for (size_t i = 0; i < y.size(); ++i) y[i] = e[i] * std::cos (h) + hl[i] * std::sin (h);
                    const auto q = listenToSpace (y.data(), (int) y.size());
                    const float dw = (q.wet - space.wet) / 5.0f, dt = (q.logTime - space.logTime) / 0.35f, d = dw * dw + dt * dt * (m > 0 ? 1.0f : 0.3f);
                    if (d < best) { best = d; mix = m; seconds = t; }
                    if (! go()) return r;
                }
            }
            s.hall = mix; if (mix > 0) s.hallSeconds = seconds;
        }
    }
    // auf die Stelle runden, die man am Regler sieht; am Ende so laut wie ohne Plugin
    const auto tidy = [] (float v, float q) { return std::round (v / q) * q; };
    s.warmth = tidy (s.warmth, 0.1f); s.presence = tidy (s.presence, 0.1f); s.air = tidy (s.air, 0.1f); s.comp = tidy (s.comp, 0.1f); s.dsamount = tidy (s.dsamount, 0.1f);
    auto y = render (own, s);
    r.after = listen (y.data(), (int) y.size());
    s.out = juce::jlimit (-12.0f, 12.0f, tidy ((float) (r.before.lufs - r.after.lufs), 0.1f));
    r.settings = s; r.ok = true;
    keepGoing (1.0f);
    return r;
}
} // namespace vorbild
