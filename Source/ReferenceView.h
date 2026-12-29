#pragma once

// Sichtfenster „Vorbild“: Wellenform mit dem Ausschnitt, der gerade angehört wird, darunter Klangkurven und Ergebnis

#include "PluginProcessor.h"
#include "VintageUI.h"

class ReferenceView : public juce::Component, public juce::SettableTooltipClient
{
public:
    ReferenceView (StimmeAudioProcessor& p, VintageLookAndFeel& l) : proc (p), lnf (l) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void()> onOpen;
    juce::String error;

    void paint (juce::Graphics& g) override
    {
        using namespace vintage;
        const auto u = [] (const char* s) { return juce::String::fromUTF8 (s); };
        const auto b = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0d0f11)); g.fillRoundedRectangle (b, 4.0f);
        const auto text = [&] (const juce::String& t, juce::Rectangle<float> r, float size, juce::Colour c, juce::Justification j = juce::Justification::centredLeft)
        { g.setColour (c); g.setFont (lnf.labelFontRegular (size)); g.drawText (t, r, j, true); };

        const auto& ref = proc.getReference();
        if (! ref.isOpen())
        {
            auto r = b.reduced (18.0f, 14.0f);
            text (error.isNotEmpty() ? error : u ("Welche Stimme klingt so, wie du es dir wünschst?"), r.removeFromTop (30.0f), 19.0f, error.isNotEmpty() ? lampAmber : cream);
            text (u ("Aufnahme hereinziehen oder VORBILD LADEN, am besten nur den Gesang."), r.removeFromTop (24.0f), 15.0f, cream.withAlpha (0.7f));
            text (u ("Aus einem fertigen Song holt ihn in Logic der Stem Splitter heraus."), r.removeFromTop (24.0f), 15.0f, cream.withAlpha (0.7f));
            return;
        }
        // Wellenform
        const auto w = wave();
        const double len = ref.seconds, from = proc.getReferenceStart(), to = juce::jmin (len, from + StimmeAudioProcessor::excerpt);
        g.setColour (juce::Colour (0xff1c2024)); g.fillRect (w);
        const auto xFor = [&] (double s) { return w.getX() + w.getWidth() * (float) (s / len); };
        g.setColour (gold.withAlpha (0.18f)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xFor (from), w.getY(), xFor (to), w.getBottom()));
        for (float x = w.getX(); x < w.getRight(); x += 2.0f)
        {
            const double s = (x - w.getX()) / w.getWidth() * len;
            const float a = ref.peaks[(size_t) juce::jlimit (0, vorbild::Recording::numPeaks - 1, (int) (s / len * vorbild::Recording::numPeaks))] * (w.getHeight() * 0.5f - 2.0f) + 0.5f;
            g.setColour (s >= from && s <= to ? gold : cream.withAlpha (0.35f));
            g.fillRect (x, w.getCentreY() - a, 1.3f, 2.0f * a);
        }
        g.setColour (gold); g.drawRect (juce::Rectangle<float>::leftTopRightBottom (xFor (from), w.getY(), xFor (to), w.getBottom()), 1.2f);

        auto r = b.reduced (12.0f, 8.0f).withTop (w.getBottom() + 6.0f);
        const auto stage = proc.getStage();
        const auto& res = proc.getResult();
        // Zustand
        juce::String line; juce::Colour c = cream;
        switch (stage)
        {
            case StimmeAudioProcessor::waiting:   line = u ("Jetzt singen, oder deine Gesangsspur in Logic abspielen"); c = lampAmber; break;
            case StimmeAudioProcessor::recording: line = u ("Nimmt auf: ") + juce::String (juce::roundToInt (proc.getProgress())) + " s" + (proc.getProgress() < 12 ? u (", ein bisschen mehr hilft") : u (", eine Pause beendet die Aufnahme")); c = lampRed; break;
            case StimmeAudioProcessor::matching:  line = u ("Vergleicht und probiert Einstellungen: ") + juce::String (juce::roundToInt (100.0f * proc.getProgress())) + " %"; c = gold; break;
            case StimmeAudioProcessor::matched:   line = proc.isShowingBefore() ? u ("Zu hören ist deine Einstellung von vorher") : u ("Eingestellt. Die Feinheiten machst du mit den Reglern"); break;
            case StimmeAudioProcessor::failed:    line = u ("Das hat nicht geklappt, es war zu wenig Gesang zu hören"); c = lampAmber; break;
            case StimmeAudioProcessor::noReference:
            case StimmeAudioProcessor::ready:
            default:                              line = u ("Als Nächstes JETZT SINGEN: zwei, drei Zeilen, egal welches Lied"); break;
        }
        if (error.isNotEmpty()) { line = error; c = lampAmber; }
        text (line, r.removeFromTop (22.0f), 16.0f, c);
        if (stage == StimmeAudioProcessor::matching)
        {
            const auto bar = r.removeFromTop (10.0f).reduced (0.0f, 3.0f);
            g.setColour (cream.withAlpha (0.15f)); g.fillRect (bar); g.setColour (gold); g.fillRect (bar.withWidth (bar.getWidth() * proc.getProgress()));
            return;
        }
        if (! res.ok) { text (ref.file.getFileNameWithoutExtension(), r.removeFromTop (20.0f), 13.5f, cream.withAlpha (0.5f)); return; }

        // Zahlen links, Klangkurven rechts
        auto left = r.removeFromLeft (r.getWidth() * 0.47f);
        const auto num = [] (float v) { return juce::String (v, 1).replaceCharacter ('.', ','); };
        const float h = juce::jmin (20.0f, left.getHeight() / 4.0f);
        const auto row = [&] (const juce::String& name, const juce::String& a, const juce::String& n, const juce::String& v, juce::Colour col)
        {
            auto q = left.removeFromTop (h);
            text (name, q.removeFromLeft (q.getWidth() * 0.34f), 13.0f, col);
            const float cw = q.getWidth() / 3.0f;
            text (a, q.removeFromLeft (cw), 13.0f, col.withMultipliedAlpha (0.75f)); text (n, q.removeFromLeft (cw), 13.0f, col); text (v, q, 13.0f, gold.withAlpha (col.getFloatAlpha()));
        };
        row ({}, "vorher", "jetzt", "Vorbild", cream.withAlpha (0.5f));
        row (u ("Laut zu leise"), num (res.before.spread) + " dB", num (res.after.spread) + " dB", num (res.wanted.spread) + " dB", cream);
        if (res.hasHiss) row ("Zischlaute", num (res.before.hiss) + " dB", num (res.after.hiss) + " dB", num (res.wanted.hiss) + " dB", cream);
        if (res.settings.echo > 0) row ("Echo", "ohne", juce::String (juce::roundToInt (res.settings.echo)) + " %", juce::String (juce::roundToInt (res.settings.echoMs)) + " ms", cream);
        row ("Hall", "trocken", res.settings.hall > 0 ? juce::String (juce::roundToInt (res.settings.hall)) + " %" : juce::String ("trocken"), res.settings.hall > 0 ? num (res.settings.hallSeconds) + " s" : juce::String(), cream);

        const auto plot = r.withTrimmedLeft (12.0f).reduced (0.0f, 2.0f);
        const auto px = [&] (int k) { return plot.getX() + plot.getWidth() * (float) k / (float) (vorbild::numBands - 1); };
        g.setColour (cream.withAlpha (0.08f)); g.fillRect (plot);
        const auto curve = [&] (const vorbild::Voice& v, juce::Colour col, float width)
        {
            juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (plot.toNearestInt());
            juce::Path p;
            for (int k = 0; k < vorbild::numBands; ++k) { const float y = plot.getY() + plot.getHeight() * juce::jlimit (0.0f, 1.0f, (24.0f - v.tone[(size_t) k]) / 76.0f); if (k == 0) p.startNewSubPath (px (k), y); else p.lineTo (px (k), y); }
            g.setColour (col); g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved));
        };
        curve (res.before, cream.withAlpha (0.35f), 1.2f); curve (res.wanted, gold, 2.0f); curve (res.after, cream, 1.8f);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto& ref = proc.getReference();
        if (! ref.isOpen()) { if (onOpen) onOpen(); return; }
        dragging = wave().expanded (0.0f, 4.0f).contains (e.position);
        if (dragging) mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        const auto w = wave();
        wantedStart = (e.position.x - w.getX()) / w.getWidth() * proc.getReference().seconds - 0.5 * StimmeAudioProcessor::excerpt;
        moved = true;
    }
    void mouseUp (const juce::MouseEvent&) override { if (dragging && moved) proc.setReferenceStart (wantedStart); dragging = moved = false; }

private:
    juce::Rectangle<float> wave() const { return getLocalBounds().toFloat().reduced (10.0f, 8.0f).withHeight (36.0f); }
    StimmeAudioProcessor& proc;
    VintageLookAndFeel& lnf;
    bool dragging = false, moved = false;
    double wantedStart = 0;
};
