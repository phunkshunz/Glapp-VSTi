#pragma once
// TID-remsan (GLAPP XL): 16 staplar, en per 16-del i takten. Dra upp = längre, ner = kortare, mitten = rak.
// Dubbelklick nollar en stapel. Överst syns takten som den låter: fälten är lika breda som 16-delarna blir.

#include "PluginProcessor.h"
#include "Gui.h"

class TidRemsa : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TidRemsa (GlappProcessor& p) : proc (p) {}

    void paint (juce::Graphics& g) override
    {
        using namespace ArmColours;
        auto r = getLocalBounds().toFloat();
        g.setColour (ground); g.fillRoundedRectangle (r, 3.0f);
        const bool pa = proc.apvts.getRawParameterValue ("tidpa")->load() > 0.5f;
        float v[16], f[16], sum = 0;
        for (int i = 0; i < 16; ++i) { v[i] = varde (i); f[i] = std::exp2 ((v[i] - 0.5f) * 2.0f); sum += f[i]; }
        int spelar = -1;
        if (proc.uiPlaying.load())
        {
            const double bp = std::max (0.25, proc.uiBarPpq.load()), q = proc.uiPpq.load();
            spelar = juce::jlimit (0, 15, (int) ((q - std::floor (q / bp) * bp) / bp * 16.0));
        }
        auto inner = r.reduced (4.0f, 3.0f);
        auto tidsrad = inner.removeFromTop (5.0f);
        float x = tidsrad.getX();
        for (int i = 0; i < 16; ++i)
        {
            const float w = tidsrad.getWidth() * (pa ? f[i] / sum : 1.0f / 16.0f);
            g.setColour (i == spelar ? sodium : (i % 4 == 0 ? line2.brighter (0.3f) : line2));
            g.fillRect (juce::Rectangle<float> (x, tidsrad.getY(), w, tidsrad.getHeight()).reduced (0.5f, 0.0f));
            x += w;
        }
        inner.removeFromTop (3.0f);
        const float cw = inner.getWidth() / 16.0f, midY = inner.getCentreY();
        g.setColour (line); g.drawHorizontalLine ((int) midY, inner.getX(), inner.getRight());
        for (int i = 0; i < 16; ++i)
        {
            auto col = juce::Rectangle<float> (inner.getX() + i * cw, inner.getY(), cw, inner.getHeight()).reduced (2.0f, 0.0f);
            const float y = col.getBottom() - v[i] * col.getHeight();
            auto bar = juce::Rectangle<float>::leftTopRightBottom (col.getX(), std::min (y, midY), col.getRight(), std::max (y, midY));
            g.setColour ((i == spelar ? sodium : (v[i] > 0.5f ? sodiumDk : cold)).withAlpha (pa ? 1.0f : 0.35f));
            g.fillRect (bar.withHeight (std::max (2.0f, bar.getHeight())));
        }
    }

    void mouseDown (const juce::MouseEvent& e) override { senaste = -1; satt (e); }
    void mouseDrag (const juce::MouseEvent& e) override { satt (e); }
    void mouseUp (const juce::MouseEvent&) override { senaste = -1; }
    void mouseDoubleClick (const juce::MouseEvent& e) override { const int i = stapel (e.position.x); if (i >= 0) skriv ("tidsteg" + juce::String (i), 0.5f); }

private:
    GlappProcessor& proc;
    int senaste = -1;

    float varde (int i) const { return proc.apvts.getRawParameterValue ("tidsteg" + juce::String (i))->load(); }
    juce::Rectangle<float> staplar() const { auto in = getLocalBounds().toFloat().reduced (4.0f, 3.0f); in.removeFromTop (8.0f); return in; }
    int stapel (float x) const
    {
        auto in = staplar();
        if (x < in.getX() || x >= in.getRight()) return -1;
        return juce::jlimit (0, 15, (int) ((x - in.getX()) / (in.getWidth() / 16.0f)));
    }
    void satt (const juce::MouseEvent& e)
    {
        const int i = stapel (e.position.x);
        if (i < 0) return;
        auto in = staplar();
        float v = juce::jlimit (0.0f, 1.0f, (in.getBottom() - e.position.y) / in.getHeight());
        if (std::abs (v - 0.5f) < 0.05f) v = 0.5f;   // snäpp till rakt
        if (senaste >= 0 && std::abs (i - senaste) > 1)
            for (int k = std::min (i, senaste) + 1; k < std::max (i, senaste); ++k) skriv ("tidsteg" + juce::String (k), v);
        skriv ("tidsteg" + juce::String (i), v);
        senaste = i;
        if (proc.apvts.getRawParameterValue ("tidpa")->load() < 0.5f) skriv ("tidpa", 1.0f);   // man ritar = man vill höra det
    }
    void skriv (const juce::String& id, float v)
    {
        if (auto* p = proc.apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); }
        repaint();
    }
};
