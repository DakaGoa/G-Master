#include "PluginEditor.h"

namespace gm
{
namespace col
{
    const juce::Colour bg0 { 0xff06070d }, panel { 0x0bffffff }, border { 0x1cffffff },
        text { 0xffe8ebff }, dim { 0xff8189b0 }, faint { 0xff4c5378 },
        cyan { 0xff00e5ff }, magenta { 0xffff2bd6 }, violet { 0xff8a5cff }, lime { 0xffb6ff3b }, amber { 0xffffb02e }, red { 0xffff4d6d };
}

static juce::Font uiFont (float h, const char* style = "Regular", float kern = 0.0f)
{
    return juce::Font (juce::FontOptions ("Segoe UI", style, h)).withExtraKerningFactor (kern);
}

static void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, juce::Colour accent)
{
    g.setColour (col::panel);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (col::border);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
    g.setColour (accent);
    g.fillRoundedRectangle (r.getX() + 16.0f, r.getY() + 15.0f, 3.0f, 12.0f, 1.5f);
    g.setColour (col::text);
    g.setFont (uiFont (11.5f, "Bold", 0.18f));
    g.drawText (title, juce::Rectangle<float> (r.getX() + 26.0f, r.getY() + 10.0f, r.getWidth() - 40.0f, 22.0f), juce::Justification::centredLeft);
}

//==============================================================================
class GMLook : public juce::LookAndFeel_V4
{
public:
    GMLook()
    {
        namespace C = juce::Colours;
        setColour (juce::Slider::textBoxTextColourId, col::text);
        setColour (juce::Slider::textBoxOutlineColourId, C::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, C::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, col::violet.withAlpha (0.5f));
        setColour (juce::TextEditor::textColourId, col::text);
        setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff161a30));
        setColour (juce::TextEditor::focusedOutlineColourId, col::cyan);
        setColour (juce::Label::textColourId, col::text);
        setColour (juce::ComboBox::textColourId, col::text);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff11142a));
        setColour (juce::PopupMenu::textColourId, col::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::violet.withAlpha (0.4f));
        setColour (juce::PopupMenu::highlightedTextColourId, C::white);
        setColour (juce::TextButton::textColourOffId, col::text);
        setColour (juce::TextButton::textColourOnId, C::white);
        setColour (juce::CaretComponent::caretColourId, col::cyan);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        using PST = juce::PathStrokeType;
        const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
        const float size = juce::jmin (b.getWidth(), b.getHeight());
        const auto c = b.getCentre();
        const float radius = size * 0.5f, track = juce::jmax (2.5f, size * 0.055f), arcR = radius - track;
        const float angle = a0 + pos * (a1 - a0);
        const float from = (bool) s.getProperties()["bipolar"] ? (a0 + a1) * 0.5f : a0;

        juce::Path bg;
        bg.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
        g.setColour (juce::Colour (0x1affffff));
        g.strokePath (bg, PST (track, PST::curved, PST::rounded));

        if (std::abs (angle - from) > 0.01f)
        {
            juce::Path v;
            v.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
            juce::ColourGradient grad (col::cyan, c.x - radius, c.y + radius, col::magenta, c.x + radius, c.y - radius, false);
            grad.addColour (0.5, col::violet);
            g.setGradientFill (grad);
            g.setOpacity (0.22f);
            g.strokePath (v, PST (track * 3.2f, PST::curved, PST::rounded));
            g.setOpacity (1.0f);
            g.strokePath (v, PST (track, PST::curved, PST::rounded));
        }

        const float bodyR = arcR - track * 1.7f;
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (c.x - bodyR, c.y - bodyR + 2.5f, bodyR * 2.0f, bodyR * 2.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2e3354), c.x, c.y - bodyR, juce::Colour (0xff12152a), c.x, c.y + bodyR, false));
        g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
        g.setColour (juce::Colour (0x2effffff));
        g.drawEllipse (c.x - bodyR + 0.5f, c.y - bodyR + 0.5f, bodyR * 2.0f - 1.0f, bodyR * 2.0f - 1.0f, 1.0f);

        juce::Path p;
        p.addRoundedRectangle (-1.4f, -bodyR + 3.0f, 2.8f, bodyR * 0.5f, 1.4f);
        g.setColour (s.isMouseOverOrDragging() ? col::cyan : juce::Colours::white.withAlpha (0.92f));
        g.fillPath (p, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const float rad = 7.0f;
        if ((bool) b.getProperties()["accent"])
        {
            const float pulse = b.getProperties().getWithDefault ("pulse", 1.0f);
            g.setGradientFill (juce::ColourGradient (col::magenta, r.getX(), r.getY(), col::violet, r.getRight(), r.getBottom(), false));
            g.setOpacity ((down ? 0.7f : (over ? 1.0f : 0.88f)) * (0.55f + 0.45f * pulse));
            g.fillRoundedRectangle (r, rad);
            g.setOpacity (1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.25f));
            g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
            return;
        }
        const bool on = b.getToggleState();
        g.setColour (on ? col::cyan.withAlpha (0.16f) : juce::Colour (over ? 0x1cffffffu : 0x0fffffffu));
        g.fillRoundedRectangle (r, rad);
        g.setColour (on ? col::cyan.withAlpha (0.85f) : col::border);
        g.drawRoundedRectangle (r, rad, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return uiFont (juce::jmin (13.0f, (float) h * 0.46f), "Bold", 0.08f); }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (juce::Colour (0xff12152b));
        g.fillRoundedRectangle (r, 7.0f);
        g.setColour (box.isMouseOver (true) ? col::violet.withAlpha (0.8f) : col::border);
        g.drawRoundedRectangle (r, 7.0f, 1.0f);
        juce::Path arrow;
        const float ax = (float) w - 18.0f, ay = (float) h * 0.5f;
        arrow.addTriangle (ax - 4.5f, ay - 2.0f, ax + 4.5f, ay - 2.0f, ax, ay + 3.0f);
        g.setColour (col::cyan);
        g.fillPath (arrow);
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return uiFont (14.5f, "Semibold"); }
    juce::Font getPopupMenuFont() override { return uiFont (14.0f); }
    juce::Font getLabelFont (juce::Label&) override { return uiFont (12.5f, "Semibold"); }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (12, 1, box.getWidth() - 36, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }
};

//==============================================================================
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& s, const char* pid, juce::String captionText, bool bipolar)
        : caption (std::move (captionText))
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);   // text box is built before the LookAndFeel applies
        slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        slider.setColour (juce::Slider::textBoxTextColourId, col::text);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 16);
        slider.getProperties().set ("bipolar", bipolar);
        addAndMakeVisible (slider);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, pid, slider);
        if (auto* p = s.getParameter (pid))
            slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (col::dim);
        g.setFont (uiFont (10.5f, "Bold", 0.12f));
        g.drawText (caption, getLocalBounds().removeFromTop (16), juce::Justification::centred);
    }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedTop (16)); }

    juce::Slider slider;

private:
    juce::String caption;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
class SpectrumView : public juce::Component
{
public:
    explicit SpectrumView (GMasterProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); }

    void paint (juce::Graphics& g) override
    {
        const auto plot = getLocalBounds().toFloat().reduced (16.0f, 12.0f).withTrimmedTop (28.0f).withTrimmedBottom (14.0f);
        const double sr = proc.getRate() > 0 ? proc.getRate() : 48000.0;
        auto xOf = [&] (double f) { return plot.getX() + plot.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); };
        auto fOf = [&] (float x) { return 20.0 * std::pow (1000.0, (double) ((x - plot.getX()) / plot.getWidth())); };
        constexpr float topDb = -12.0f, botDb = -102.0f;
        auto yOf = [&] (float db) { return plot.getY() + plot.getHeight() * (topDb - db) / (topDb - botDb); };

        g.setFont (uiFont (10.0f, "Semibold"));
        for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
        {
            const float x = xOf (f);
            g.setColour (juce::Colour (0x0fffffff));
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (col::faint);
            g.drawText (f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f),
                        juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 1.0f, 40.0f, 14.0f), juce::Justification::centred);
        }
        for (float db = topDb - 12.0f; db > botDb; db -= 12.0f)
        {
            g.setColour (juce::Colour (0x0affffff));
            g.drawHorizontalLine (juce::roundToInt (yOf (db)), plot.getX(), plot.getRight());
        }

        auto curve = [&] (const std::vector<float>& s)
        {
            juce::Path p;
            const double binHz = sr / GMasterProcessor::fftSize;
            const int nb = (int) s.size();
            for (float x = plot.getX(); x <= plot.getRight() + 0.5f; x += 2.0f)
            {
                const double f0 = fOf (x), b0 = f0 / binHz, b1 = fOf (x + 2.0f) / binHz;
                float db = -200.0f;
                if (b1 - b0 < 1.0)
                {
                    const int i = juce::jlimit (0, nb - 2, (int) b0);
                    db = s[(size_t) i] + (s[(size_t) i + 1] - s[(size_t) i]) * (float) (b0 - i);
                }
                else
                    for (int i = (int) b0; i <= juce::jmin (nb - 1, (int) b1); ++i) db = juce::jmax (db, s[(size_t) i]);
                db += 4.5f * (float) std::log2 (f0 / 1000.0);   // display tilt: a balanced mix reads flat
                const float y = juce::jlimit (plot.getY(), plot.getBottom(), yOf (db));
                if (x == plot.getX()) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            return p;
        };
        auto filled = [&] (juce::Path p) { p.lineTo (plot.getRight(), plot.getBottom()); p.lineTo (plot.getX(), plot.getBottom()); p.closeSubPath(); return p; };

        const auto pin = curve (proc.getSpectrumIn());
        g.setColour (juce::Colour (0x189aa4d8));
        g.fillPath (filled (pin));
        g.setColour (juce::Colour (0x409aa4d8));
        g.strokePath (pin, juce::PathStrokeType (1.0f));

        const auto pout = curve (proc.getSpectrumOut());
        g.setGradientFill (juce::ColourGradient (col::cyan.withAlpha (0.28f), 0, plot.getY(), col::violet.withAlpha (0.02f), 0, plot.getBottom(), false));
        g.fillPath (filled (pout));
        juce::ColourGradient line (col::violet, plot.getX(), 0, col::magenta, plot.getRight(), 0, false);
        line.addColour (0.45, col::cyan);
        g.setGradientFill (line);
        g.strokePath (pout, juce::PathStrokeType (1.6f));

        // EQ curve on its own +-15 dB scale
        const auto coeffs = proc.eqCoeffs();
        auto eqDb = [&] (double f) { double db = 0; for (auto& c : coeffs) db += c.magnitudeDb (f, sr); return (float) db; };
        const float mid = plot.getCentreY(), scale = plot.getHeight() * 0.42f / 15.0f;
        auto eqY = [&] (double f) { return juce::jlimit (plot.getY(), plot.getBottom(), mid - eqDb (f) * scale); };
        juce::Path eqp;
        for (float x = plot.getX(); x <= plot.getRight() + 0.5f; x += 2.0f)
        {
            const float y = eqY (fOf (x));
            if (x == plot.getX()) eqp.startNewSubPath (x, y); else eqp.lineTo (x, y);
        }
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawHorizontalLine (juce::roundToInt (mid), plot.getX(), plot.getRight());
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.strokePath (eqp, juce::PathStrokeType (1.8f));
        const std::pair<const char*, juce::Colour> handles[] { { id::lowFreq, col::cyan }, { id::lmFreq, col::violet }, { id::presFreq, col::magenta }, { id::airFreq, col::lime } };
        for (auto& [pid, colour] : handles)
        {
            const double f = proc.apvts.getRawParameterValue (pid)->load();
            const float hx = xOf (f), hy = eqY (f);
            g.setColour (colour.withAlpha (0.25f));
            g.fillEllipse (hx - 7.0f, hy - 7.0f, 14.0f, 14.0f);
            g.setColour (colour);
            g.fillEllipse (hx - 3.5f, hy - 3.5f, 7.0f, 7.0f);
        }

        // legend
        g.setFont (uiFont (10.0f, "Bold", 0.1f));
        float lx = plot.getX() + 4.0f;
        const std::pair<const char*, juce::Colour> legend[] { { "INPUT", juce::Colour (0xff9aa4d8) }, { "OUTPUT", col::cyan }, { "EQ CURVE", juce::Colours::white } };
        for (auto& [name, colour] : legend)
        {
            g.setColour (colour);
            g.fillEllipse (lx, plot.getY() + 6.0f, 6.0f, 6.0f);
            g.setColour (col::dim);
            g.drawText (name, juce::Rectangle<float> (lx + 10.0f, plot.getY() + 2.0f, 70.0f, 14.0f), juce::Justification::centredLeft);
            lx += 78.0f;
        }
        g.setColour (col::faint);
        g.drawText ("4.5 dB/OCT TILT", plot.withTrimmedRight (4.0f).removeFromTop (18.0f), juce::Justification::centredRight);
    }

private:
    GMasterProcessor& proc;
};

//==============================================================================
class KickBassView : public juce::Component
{
public:
    explicit KickBassView (GMasterProcessor& p) : proc (p)
    {
        reset.setButtonText ("RESET");
        reset.onClick = [this] { proc.kickBass.resetRequested = true; };
        addAndMakeVisible (reset);
    }

    void resized() override { reset.setBounds (getWidth() - 16 - 64, getHeight() - 12 - 22, 64, 22); }

    void paint (juce::Graphics& g) override
    {
        using KB = KickBassAnalyzer;
        auto area = getLocalBounds().toFloat().reduced (16.0f, 12.0f).withTrimmedTop (28.0f);
        const float bpm = proc.kickBass.bpm.load();
        const auto rep = proc.kickBass.report();
        auto plot = area.removeFromLeft (area.getWidth() * 0.56f).withTrimmedBottom (16.0f);
        area.removeFromLeft (20.0f);

        // ---- beat-synchronous low-end envelope (30-150 Hz), one beat from the kick
        const double binsPerBeat = 60.0 / bpm * 1000.0 / KB::binMs;
        const int last = juce::jmin (KB::numBins, KB::preBins + (int) binsPerBeat);
        float peak = 1e-20f;
        for (int j = 0; j < last; ++j) peak = juce::jmax (peak, proc.kickBass.profile[(size_t) j].load());
        auto xOf = [&] (double j) { return plot.getX() + plot.getWidth() * (float) (j / (last - 1)); };
        auto yOf = [&] (float db) { return plot.getY() + plot.getHeight() * juce::jlimit (0.0f, 1.0f, -db / 36.0f); };

        g.setColour (juce::Colour (0x08ffffff));
        g.fillRoundedRectangle (plot, 6.0f);
        auto zone = [&] (double j0, double j1, juce::Colour c) { g.setColour (c); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (j0), plot.getY(), xOf (j1), plot.getBottom())); };
        zone (KB::preBins - 10, KB::preBins - 2, col::amber.withAlpha (0.10f));
        zone (KB::preBins, KB::preBins + 20, col::magenta.withAlpha (0.12f));
        zone (KB::preBins + 0.3 * binsPerBeat, KB::preBins + 0.9 * binsPerBeat, col::cyan.withAlpha (0.06f));

        g.setFont (uiFont (9.5f, "Bold", 0.1f));
        const char* sixteenths[] { "KICK", "16TH 2", "16TH 3", "16TH 4" };
        for (int k = 0; k < 4; ++k)
        {
            const float x = xOf (KB::preBins + k * binsPerBeat / 4.0);
            g.setColour (juce::Colour (k == 0 ? 0x40ff2bd6u : 0x18ffffffu));
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (k == 0 ? col::magenta : col::faint);
            g.drawText (sixteenths[k], juce::Rectangle<float> (x - 30.0f, plot.getBottom() + 2.0f, 60.0f, 13.0f), juce::Justification::centred);
        }

        if (proc.kickBass.kicks.load() > 0)
        {
            juce::Path p;
            for (int j = 0; j < last; ++j)
            {
                const float y = yOf (powToDb (proc.kickBass.profile[(size_t) j].load() / peak, -60.0f));
                if (j == 0) p.startNewSubPath (xOf (j), y); else p.lineTo (xOf (j), y);
            }
            auto fill = p;
            fill.lineTo (plot.getRight(), plot.getBottom());
            fill.lineTo (plot.getX(), plot.getBottom());
            fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (col::magenta.withAlpha (0.35f), plot.getX(), 0, col::cyan.withAlpha (0.25f), plot.getRight(), 0, false));
            g.fillPath (fill);
            juce::ColourGradient lg (col::magenta, plot.getX(), 0, col::cyan, plot.getRight(), 0, false);
            g.setGradientFill (lg);
            g.strokePath (p, juce::PathStrokeType (1.8f));
        }
        else
        {
            g.setColour (col::dim);
            g.setFont (uiFont (13.0f, "Semibold"));
            g.drawText ("Play your track - detecting kicks...", plot, juce::Justification::centred);
        }
        g.setColour (col::faint);
        g.setFont (uiFont (9.5f, "Bold", 0.1f));
        g.drawText ("LOW END 30-150 HZ, AVERAGED PER BEAT", plot.reduced (8.0f, 4.0f), juce::Justification::topRight);

        // ---- verdict + metrics
        const juce::Colour vc = ! rep.valid ? col::dim : (rep.verdict == 0 ? col::lime : (rep.verdict == 1 ? col::amber : col::red));
        auto badge = area.removeFromTop (28.0f);
        g.setColour (vc.withAlpha (0.14f));
        g.fillRoundedRectangle (badge, 14.0f);
        g.setColour (vc.withAlpha (0.7f));
        g.drawRoundedRectangle (badge.reduced (0.5f), 14.0f, 1.0f);
        g.setColour (vc);
        g.fillEllipse (badge.getX() + 12.0f, badge.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setFont (uiFont (13.0f, "Bold", 0.04f));
        g.drawText (rep.headline.toUpperCase(), badge.withTrimmedLeft (28.0f), juce::Justification::centredLeft);
        area.removeFromTop (8.0f);

        auto metric = [&] (const juce::String& name, const juce::String& value, juce::Colour c)
        {
            auto row = area.removeFromTop (19.0f);
            g.setColour (c);
            g.fillEllipse (row.getX() + 2.0f, row.getCentreY() - 3.0f, 6.0f, 6.0f);
            g.setColour (col::dim);
            g.setFont (uiFont (12.0f, "Semibold"));
            g.drawText (name, row.withTrimmedLeft (14.0f), juce::Justification::centredLeft);
            g.setColour (col::text);
            g.setFont (uiFont (12.5f, "Bold"));
            g.drawText (value, row, juce::Justification::centredRight);
        };
        auto grade = [&] (float v, float good, float ok) { return ! rep.valid ? col::faint : (v >= good ? col::lime : (v >= ok ? col::amber : col::red)); };
        const bool sameNote = rep.valid && rep.kickHz == rep.bassHz && rep.overlapPct > 70.0f;
        metric ("Bass ducking before kick", rep.valid ? juce::String (rep.duckDb, 1) + " dB" : "--", grade (rep.duckDb, 6.0f, 3.0f));
        metric ("Kick over bass (low end)", rep.valid ? juce::String (rep.kickOverBassDb, 1) + " dB" : "--", grade (rep.kickOverBassDb, 5.0f, 2.0f));
        metric ("Low-end spectral overlap", rep.valid ? juce::String (juce::roundToInt (rep.overlapPct)) + " %" : "--",
                ! rep.valid ? col::faint : (sameNote ? col::amber : col::lime));
        metric ("Fundamentals kick / bass", rep.valid ? juce::String (juce::roundToInt (rep.kickHz)) + " / " + juce::String (juce::roundToInt (rep.bassHz)) + " Hz" : "--",
                ! rep.valid ? col::faint : (sameNote ? col::amber : col::lime));
        area.removeFromTop (6.0f);

        // ---- kick vs bass low spectrum
        auto bars = area.removeFromTop (54.0f);
        float km = 1e-20f, bm = 1e-20f;
        for (int b = 0; b < KB::numBands; ++b)
        {
            km = juce::jmax (km, proc.kickBass.kickSpec[(size_t) b].load());
            bm = juce::jmax (bm, proc.kickBass.bassSpec[(size_t) b].load());
        }
        const float bw = bars.getWidth() / KB::numBands;
        for (int b = 0; b < KB::numBands; ++b)
        {
            auto cell = juce::Rectangle<float> (bars.getX() + b * bw, bars.getY(), bw, bars.getHeight() - 12.0f).reduced (bw * 0.18f, 0.0f);
            auto hOf = [&] (float v, float m) { return cell.getHeight() * juce::jlimit (0.0f, 1.0f, 1.0f + powToDb (v / m, -30.0f) / 30.0f); };
            const float kh = hOf (proc.kickBass.kickSpec[(size_t) b].load(), km), bh = hOf (proc.kickBass.bassSpec[(size_t) b].load(), bm);
            const float half = cell.getWidth() * 0.5f - 1.0f;
            g.setColour (col::magenta.withAlpha (0.85f));
            g.fillRoundedRectangle (cell.getX(), cell.getBottom() - kh, half, kh, 1.5f);
            g.setColour (col::cyan.withAlpha (0.85f));
            g.fillRoundedRectangle (cell.getRight() - half, cell.getBottom() - bh, half, bh, 1.5f);
            g.setColour (col::faint);
            g.setFont (uiFont (9.0f, "Semibold"));
            g.drawText (juce::String ((int) KB::bandHz[(size_t) b]), juce::Rectangle<float> (bars.getX() + b * bw, bars.getBottom() - 11.0f, bw, 11.0f), juce::Justification::centred);
        }
        g.setFont (uiFont (9.5f, "Bold", 0.1f));
        g.setColour (col::magenta);
        g.drawText ("KICK", bars.withHeight (12.0f), juce::Justification::topLeft);
        g.setColour (col::cyan);
        g.drawText ("BASS", bars.withHeight (12.0f).withTrimmedLeft (36.0f), juce::Justification::topLeft);
        area.removeFromTop (4.0f);

        g.setColour (col::text.withAlpha (0.85f));
        g.setFont (uiFont (11.5f, "Semibold"));
        g.drawFittedText (rep.advice + "   (" + juce::String (proc.kickBass.kicks.load()) + " kicks @ " + juce::String (juce::roundToInt (bpm)) + " BPM)",
                          area.withTrimmedRight (72.0f).toNearestInt(), juce::Justification::topLeft, 3);
    }

private:
    GMasterProcessor& proc;
    juce::TextButton reset;
};

//==============================================================================
class MeterPanel : public juce::Component
{
public:
    struct Data { float in[2] { -100, -100 }, out[2] { -100, -100 }, comp = 0, lim = 0, corr = 1, mom = -100, st = -100, integ = -100, peak = -100, target = -8; } d;
    std::function<void()> onClick;

    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        drawPanel (g, r, "LOUDNESS", col::lime);
        g.setColour (col::faint);
        g.setFont (uiFont (9.5f, "Bold", 0.1f));
        g.drawText ("CLICK TO RESET", juce::Rectangle<float> (r.getWidth() - 120.0f, 10.0f, 104.0f, 22.0f), juce::Justification::centredRight);

        auto fmt = [] (float v) { return v <= -99.0f ? juce::String ("--") : juce::String (v, 1); };
        const bool onTarget = d.st > -99.0f && std::abs (d.st - d.target) < 1.0f;
        g.setColour (col::text);
        g.setFont (uiFont (42.0f, "Light"));
        g.drawText (fmt (d.st), juce::Rectangle<float> (14.0f, 32.0f, 140.0f, 46.0f), juce::Justification::centredLeft);
        g.setColour (col::dim);
        g.setFont (uiFont (9.5f, "Bold", 0.12f));
        g.drawText ("LUFS SHORT-TERM", juce::Rectangle<float> (16.0f, 74.0f, 140.0f, 12.0f), juce::Justification::centredLeft);

        const juce::Rectangle<float> chip (r.getWidth() - 96.0f, 40.0f, 80.0f, 40.0f);
        g.setColour ((onTarget ? col::lime : col::violet).withAlpha (0.14f));
        g.fillRoundedRectangle (chip, 8.0f);
        g.setColour ((onTarget ? col::lime : col::violet).withAlpha (0.7f));
        g.drawRoundedRectangle (chip.reduced (0.5f), 8.0f, 1.0f);
        g.setFont (uiFont (9.0f, "Bold", 0.12f));
        g.drawText ("TARGET", chip.withHeight (18.0f).translated (0, 3.0f), juce::Justification::centred);
        g.setColour (col::text);
        g.setFont (uiFont (15.0f, "Bold"));
        g.drawText (juce::String (d.target, 1), chip.withTrimmedTop (17.0f), juce::Justification::centred);

        const std::pair<const char*, juce::String> stats[] { { "INTEGRATED", fmt (d.integ) }, { "MOMENTARY", fmt (d.mom) }, { "PEAK dB", fmt (d.peak) } };
        const float colW = (r.getWidth() - 32.0f) / 3.0f;
        for (int i = 0; i < 3; ++i)
        {
            const juce::Rectangle<float> cell (16.0f + i * colW, 92.0f, colW, 32.0f);
            g.setColour (col::faint);
            g.setFont (uiFont (9.0f, "Bold", 0.1f));
            g.drawText (stats[i].first, cell.withHeight (12.0f), juce::Justification::centredLeft);
            g.setColour (i == 2 && d.peak > -0.05f ? col::red : col::text);
            g.setFont (uiFont (16.0f, "Semibold"));
            g.drawText (stats[i].second, cell.withTrimmedTop (12.0f), juce::Justification::centredLeft);
        }

        float y = 132.0f;
        // fills the track from `from` to `to` (0..1); a transparent colour means the level gradient
        auto bar = [&] (const char* label, float from, float to, juce::Colour colour, const juce::String& value)
        {
            const juce::Rectangle<float> row (16.0f, y, r.getWidth() - 32.0f, 17.0f);
            y += 17.5f;
            g.setColour (col::dim);
            g.setFont (uiFont (9.5f, "Bold", 0.08f));
            g.drawText (label, row.withWidth (52.0f), juce::Justification::centredLeft);
            g.setColour (col::text);
            g.setFont (uiFont (10.5f, "Semibold"));
            g.drawText (value, row.withTrimmedLeft (row.getWidth() - 42.0f), juce::Justification::centredRight);
            const auto track = juce::Rectangle<float> (row.getX() + 54.0f, row.getCentreY() - 3.0f, row.getWidth() - 54.0f - 48.0f, 6.0f);
            g.setColour (juce::Colour (0x14ffffff));
            g.fillRoundedRectangle (track, 3.0f);
            from = juce::jlimit (0.0f, 1.0f, from);
            to = juce::jlimit (0.0f, 1.0f, to);
            if (to <= from) return track;
            if (colour.isTransparent())
            {
                juce::ColourGradient lg (col::lime, track.getX(), 0, col::red, track.getRight(), 0, false);
                lg.addColour (0.82, col::amber);
                g.setGradientFill (lg);
            }
            else g.setColour (colour);
            g.fillRoundedRectangle (track.withX (track.getX() + track.getWidth() * from).withWidth (juce::jmax (6.0f, track.getWidth() * (to - from))), 3.0f);
            return track;
        };
        auto lvl = [] (float db) { return (db + 60.0f) / 60.0f; };
        bar ("IN  L", 0.0f, lvl (d.in[0]), {}, fmt (d.in[0]));
        bar ("IN  R", 0.0f, lvl (d.in[1]), {}, fmt (d.in[1]));
        bar ("OUT L", 0.0f, lvl (d.out[0]), {}, fmt (d.out[0]));
        bar ("OUT R", 0.0f, lvl (d.out[1]), {}, fmt (d.out[1]));
        bar ("GLUE GR", 0.0f, d.comp / 12.0f, col::amber, "-" + juce::String (d.comp, 1));
        bar ("LIMIT GR", 0.0f, d.lim / 12.0f, col::amber, "-" + juce::String (d.lim, 1));
        const float c = 0.5f + 0.5f * d.corr;   // correlation -1..+1, drawn from the centre
        const auto track = bar ("CORREL", juce::jmin (0.5f, c), juce::jmax (0.5f, c),
                                d.corr > 0.3f ? col::lime : (d.corr > 0.0f ? col::amber : col::red), juce::String (d.corr, 2));
        g.setColour (juce::Colours::white.withAlpha (0.4f));
        g.drawVerticalLine (juce::roundToInt (track.getCentreX()), track.getY() - 2.0f, track.getBottom() + 2.0f);
    }
};

//==============================================================================
struct GMasterEditor::Content : public juce::Component
{
    explicit Content (GMasterProcessor& p) : proc (p), spectrum (p), kickBassView (p)
    {
        setLookAndFeel (&look);
        setOpaque (true);

        struct Def { const char* pid; const char* caption; bool bipolar; };
        const Def defs[] {
            { id::lowCut, "LOW CUT", false }, { id::lowGain, "LOW", true }, { id::lmGain, "LOW-MID", true }, { id::presGain, "PRESENCE", true }, { id::airGain, "AIR", true },
            { id::input, "INPUT", true }, { id::lowFreq, "FREQ", false }, { id::lmFreq, "FREQ", false }, { id::presFreq, "FREQ", false }, { id::airFreq, "FREQ", false },
            { id::compThresh, "THRESHOLD", false }, { id::compRatio, "RATIO", false }, { id::compMix, "MIX", false }, { id::compAttack, "ATTACK", false }, { id::compRelease, "RELEASE", false },
            { id::width, "WIDTH", false }, { id::monoBass, "MONO BASS", false }, { id::drive, "SATURATE", false },
            { id::target, "TARGET LUFS", false }, { id::limGain, "GAIN", false }, { id::ceiling, "CEILING", false }, { id::limRelease, "RELEASE", false } };
        for (auto& d : defs)
        {
            auto kn = std::make_unique<Knob> (proc.apvts, d.pid, d.caption, d.bipolar);
            addAndMakeVisible (*kn);
            knobs[d.pid] = std::move (kn);
        }

        addAndMakeVisible (spectrum);
        addChildComponent (kickBassView);
        addAndMakeVisible (meters);
        meters.onClick = [this] { proc.resetMeters(); };

        for (auto* t : { &tabSpec, &tabKick })
        {
            t->setClickingTogglesState (true);
            t->setRadioGroupId (1);
            addAndMakeVisible (*t);
        }
        tabSpec.setToggleState (true, juce::dontSendNotification);
        tabSpec.onClick = [this] { setTab (false); };
        tabKick.onClick = [this] { setTab (true); };

        const auto& presets = getPresets();
        for (int i = 0; i < (int) presets.size(); ++i)
            presetBox.addItem (i == 0 ? juce::String (presets[0].name) : juce::String (i).paddedLeft ('0', 2) + "   " + presets[(size_t) i].name, i + 1);
        presetBox.setTextWhenNothingSelected ("Custom (Auto Master)");
        presetBox.onChange = [this] { if (presetBox.getSelectedId() > 0) proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
        addAndMakeVisible (presetBox);

        auto step = [this] (int dir)
        {
            const int n = proc.getNumPrograms(), cur = proc.getSelectedPreset();
            proc.setCurrentProgram (cur < 0 ? (dir > 0 ? 0 : n - 1) : (cur + dir + n) % n);
        };
        prevBtn.onClick = [step] { step (-1); };
        nextBtn.onClick = [step] { step (+1); };
        addAndMakeVisible (prevBtn);
        addAndMakeVisible (nextBtn);

        autoBtn.getProperties().set ("accent", true);
        autoBtn.onClick = [this]
        {
            const auto st = proc.getAutoState();
            if (st == GMasterProcessor::AutoState::listening || st == GMasterProcessor::AutoState::matching) proc.cancelAuto();
            else proc.startAuto();
        };
        addAndMakeVisible (autoBtn);

        bypassBtn.setClickingTogglesState (true);
        addAndMakeVisible (bypassBtn);
        bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id::bypass, bypassBtn);
    }

    ~Content() override { setLookAndFeel (nullptr); }

    void setTab (bool kick)
    {
        (kick ? tabKick : tabSpec).setToggleState (true, juce::dontSendNotification);
        spectrum.setVisible (! kick);
        kickBassView.setVisible (kick);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg0);
        g.setGradientFill (juce::ColourGradient (col::violet.withAlpha (0.20f), 180.0f, 30.0f, col::violet.withAlpha (0.0f), 760.0f, 30.0f, true));
        g.fillAll();
        g.setGradientFill (juce::ColourGradient (col::cyan.withAlpha (0.08f), 1040.0f, 720.0f, col::cyan.withAlpha (0.0f), 1040.0f, 160.0f, true));
        g.fillAll();

        // logo: a small psychedelic eye/mandala + wordmark
        const juce::Point<float> c (38.0f, 33.0f);
        juce::ColourGradient lg (col::cyan, c.x - 18.0f, c.y + 18.0f, col::magenta, c.x + 18.0f, c.y - 18.0f, false);
        g.setGradientFill (lg);
        g.drawEllipse (c.x - 17.0f, c.y - 17.0f, 34.0f, 34.0f, 2.0f);
        for (int i = 0; i < 8; ++i)
        {
            juce::Path petal;
            petal.addEllipse (-3.0f, -15.0f, 6.0f, 11.0f);
            g.fillPath (petal, juce::AffineTransform::rotation (juce::MathConstants<float>::twoPi * i / 8.0f).translated (c.x, c.y));
        }
        g.setColour (col::bg0);
        g.fillEllipse (c.x - 5.5f, c.y - 5.5f, 11.0f, 11.0f);
        g.setColour (juce::Colours::white);
        g.fillEllipse (c.x - 2.5f, c.y - 2.5f, 5.0f, 5.0f);

        g.setGradientFill (juce::ColourGradient (col::cyan, 66.0f, 0, col::magenta, 230.0f, 0, false));
        g.setFont (uiFont (27.0f, "Bold", 0.06f));
        g.drawText ("G-MASTER", juce::Rectangle<float> (66.0f, 10.0f, 220.0f, 30.0f), juce::Justification::centredLeft);
        g.setColour (col::dim);
        g.setFont (uiFont (9.5f, "Bold", 0.3f));
        g.drawText ("GOA TRANCE MASTERING SUITE", juce::Rectangle<float> (67.0f, 38.0f, 300.0f, 14.0f), juce::Justification::centredLeft);

        g.setColour (col::border);
        g.drawHorizontalLine (64, 0.0f, (float) getWidth());

        // auto-master status strip
        const auto st = proc.getAutoState();
        const bool busy = st == GMasterProcessor::AutoState::listening || st == GMasterProcessor::AutoState::matching;
        g.setColour (st == GMasterProcessor::AutoState::done ? col::lime : (busy ? col::cyan : col::dim));
        g.fillEllipse (22.0f, 74.0f, 6.0f, 6.0f);
        g.setFont (uiFont (11.5f, "Semibold"));
        g.setColour (busy ? col::text : col::dim);
        g.drawText (status, juce::Rectangle<float> (36.0f, 66.0f, 780.0f, 22.0f), juce::Justification::centredLeft, true);
        if (busy || st == GMasterProcessor::AutoState::done)
        {
            const juce::Rectangle<float> trackR (830.0f, 74.0f, 274.0f, 6.0f);
            g.setColour (juce::Colour (0x14ffffff));
            g.fillRoundedRectangle (trackR, 3.0f);
            g.setGradientFill (juce::ColourGradient (col::magenta, trackR.getX(), 0, col::cyan, trackR.getRight(), 0, false));
            g.fillRoundedRectangle (trackR.withWidth (juce::jmax (6.0f, trackR.getWidth() * progress)), 3.0f);
        }

        drawPanel (g, analyzerArea.toFloat(), kickBassView.isVisible() ? "KICK / BASS CHECK" : "ANALYZER", col::cyan);
        drawPanel (g, eqArea.toFloat(), "INPUT & TONE", col::cyan);
        drawPanel (g, glueArea.toFloat(), "GLUE COMPRESSOR", col::violet);
        drawPanel (g, spaceArea.toFloat(), "SPACE & COLOR", col::magenta);
        drawPanel (g, maxArea.toFloat(), "MAXIMIZER", col::lime);
    }

    void resized() override
    {
        presetBox.setBounds (436, 16, 290, 32);
        prevBtn.setBounds (398, 16, 32, 32);
        nextBtn.setBounds (732, 16, 32, 32);
        autoBtn.setBounds (830, 14, 162, 36);
        bypassBtn.setBounds (1002, 14, 102, 36);

        analyzerArea = { 16, 94, 800, 262 };
        spectrum.setBounds (analyzerArea);
        kickBassView.setBounds (analyzerArea);
        tabKick.setBounds (analyzerArea.getRight() - 14 - 104, analyzerArea.getY() + 9, 104, 24);
        tabSpec.setBounds (tabKick.getX() - 6 - 92, analyzerArea.getY() + 9, 92, 24);
        meters.setBounds (828, 94, 276, 262);

        eqArea = { 16, 368, 420, 336 };
        glueArea = { 448, 368, 250, 336 };
        spaceArea = { 710, 368, 170, 336 };
        maxArea = { 892, 368, 212, 336 };

        auto row = [] (juce::Rectangle<int> area, int top, int h) { return area.reduced (10, 0).withY (area.getY() + top).withHeight (h); };
        auto place = [this] (juce::Rectangle<int> area, std::initializer_list<const char*> ids, int knobW)
        {
            const int colW = area.getWidth() / (int) ids.size();
            int i = 0;
            for (auto* pid : ids)
                knobs[pid]->setBounds (juce::Rectangle<int> (area.getX() + colW * i++, area.getY(), colW, area.getHeight()).withSizeKeepingCentre (knobW, area.getHeight()));
        };
        constexpr int r1 = 42, h1 = 140, r2 = 194, h2 = 124;
        place (row (eqArea, r1, h1), { id::lowCut, id::lowGain, id::lmGain, id::presGain, id::airGain }, 80);
        place (row (eqArea, r2, h2), { id::input, id::lowFreq, id::lmFreq, id::presFreq, id::airFreq }, 66);
        place (row (glueArea, r1, h1), { id::compThresh, id::compRatio, id::compMix }, 76);
        place (row (glueArea, r2, h2), { id::compAttack, id::compRelease }, 70);
        place (row (spaceArea, r1, h1), { id::width, id::monoBass }, 75);
        place (row (spaceArea, r2, h2), { id::drive }, 74);
        place (row (maxArea, r1, h1), { id::target, id::limGain }, 86);
        place (row (maxArea, r2, h2), { id::ceiling, id::limRelease }, 74);
    }

    void poll()
    {
        auto fall = [] (float& v, float target, float rate) { v = target > v ? target : juce::jmax (target, v - rate); };
        auto& d = meters.d;
        for (int ch = 0; ch < 2; ++ch)
        {
            fall (d.in[ch], proc.inPeak[ch].load(), 1.5f);
            fall (d.out[ch], proc.outPeak[ch].load(), 1.5f);
        }
        fall (d.comp, proc.compGR.load(), 0.4f);
        fall (d.lim, proc.limGR.load(), 0.4f);
        d.corr += (proc.correlation.load() - d.corr) * 0.2f;
        d.mom = proc.outLoud.momentary.load();
        d.st = proc.outLoud.shortTerm.load();
        d.integ = proc.outLoud.integrated.load();
        d.peak = proc.truePeakHold.load();
        d.target = proc.apvts.getRawParameterValue (id::target)->load();
        meters.repaint();
        (kickBassView.isVisible() ? static_cast<juce::Component&> (kickBassView) : spectrum).repaint();

        const int sel = proc.getSelectedPreset();
        if (presetBox.getSelectedId() != sel + 1) presetBox.setSelectedId (sel + 1, juce::dontSendNotification);

        const auto st = proc.getAutoState();
        const bool busy = st == GMasterProcessor::AutoState::listening || st == GMasterProcessor::AutoState::matching;
        phase += 0.18f;
        autoBtn.getProperties().set ("pulse", busy ? 0.5f + 0.5f * std::sin (phase) : 1.0f);
        autoBtn.setButtonText (busy ? "CANCEL" : "AUTO MASTER");
        autoBtn.repaint();
        if (status != proc.getAutoStatus() || progress != proc.getAutoProgress())
        {
            status = proc.getAutoStatus();
            progress = proc.getAutoProgress();
            repaint (0, 64, getWidth(), 28);
        }
    }

    GMasterProcessor& proc;
    GMLook look;
    SpectrumView spectrum;
    KickBassView kickBassView;
    MeterPanel meters;
    juce::TextButton tabSpec { "SPECTRUM" }, tabKick { "KICK / BASS" };
    juce::ComboBox presetBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, autoBtn { "AUTO MASTER" }, bypassBtn { "BYPASS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;
    std::map<juce::String, std::unique_ptr<Knob>> knobs;
    juce::Rectangle<int> analyzerArea, eqArea, glueArea, spaceArea, maxArea;
    juce::String status;
    float progress = 0, phase = 0;
};

//==============================================================================
GMasterEditor::GMasterEditor (GMasterProcessor& p)
    : AudioProcessorEditor (p), content (std::make_unique<Content> (p))
{
    addAndMakeVisible (*content);
    content->setBounds (0, 0, baseW, baseH);
    setResizable (true, true);
    setResizeLimits (baseW * 6 / 10, baseH * 6 / 10, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / baseH);
    setSize (baseW, baseH);
    poll();
    startTimerHz (30);
}

GMasterEditor::~GMasterEditor() { stopTimer(); }

void GMasterEditor::resized()
{
    content->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
}

void GMasterEditor::poll() { content->poll(); }
void GMasterEditor::showKickBass (bool shouldShow) { content->setTab (shouldShow); }
} // namespace gm
