// SPDX-License-Identifier: GPLv3-or-later
// TailSONcale - colours and widget look for the TailSONcale screens (main screen, settings).
// Dark and light palettes; "system" follows the OS dark-mode setting. Fonts stay those of
// SonoLookAndFeel so Korean/CJK text keeps its fallback fonts.
// Header-only: the Android build lists its sources explicitly.

#pragma once

#include <JuceHeader.h>
#include "../SonoLookAndFeel.h"

namespace tailsoncale {

struct Palette
{
    ::juce::Colour bg, card, raised, text, dim, accent, onAccent, ok, warn, off, danger, track, outline;

    static Palette dark()
    {
        return { ::juce::Colour (0xff111316), ::juce::Colour (0xff1b1e23), ::juce::Colour (0xff272b32),
                 ::juce::Colour (0xffe8eaed), ::juce::Colour (0xff9aa0a6), ::juce::Colour (0xff4aa8ff),
                 ::juce::Colour (0xff08121c), ::juce::Colour (0xff3ecf8e), ::juce::Colour (0xfff2b84b),
                 ::juce::Colour (0xff5f6368), ::juce::Colour (0xffe5484d), ::juce::Colour (0xff353b43),
                 ::juce::Colour (0x1affffff) };
    }

    static Palette light()
    {
        return { ::juce::Colour (0xfff3f4f6), ::juce::Colour (0xffffffff), ::juce::Colour (0xffe9ecf0),
                 ::juce::Colour (0xff1f2328), ::juce::Colour (0xff5f6670), ::juce::Colour (0xff1f7ae0),
                 ::juce::Colour (0xffffffff), ::juce::Colour (0xff1a9e63), ::juce::Colour (0xffc98a10),
                 ::juce::Colour (0xff9aa0a6), ::juce::Colour (0xffd13438), ::juce::Colour (0xffd5d9de),
                 ::juce::Colour (0x1f000000) };
    }
};

enum class ThemeMode { System = 0, Dark = 1, Light = 2 };

inline bool themeIsDark (ThemeMode m)
{
    return m == ThemeMode::Dark || (m == ThemeMode::System && ::juce::Desktop::getInstance().isDarkModeActive());
}

class TsLookAndFeel : public SonoLookAndFeel
{
public:
    TsLookAndFeel() { setPalette (Palette::dark()); }

    const Palette& palette() const { return pal; }

    void setPalette (const Palette& p)
    {
        pal = p;
        using namespace ::juce;
        setColourScheme ({ p.bg, p.card, p.card, p.outline, p.text, p.accent, p.onAccent, p.raised, p.text });

        setColour (ResizableWindow::backgroundColourId, p.bg);
        setColour (Label::textColourId, p.text);
        setColour (Label::backgroundColourId, Colours::transparentBlack);
        setColour (Label::outlineColourId, Colours::transparentBlack);
        setColour (TextButton::buttonColourId, p.raised);
        setColour (TextButton::buttonOnColourId, p.accent);
        setColour (TextButton::textColourOffId, p.text);
        setColour (TextButton::textColourOnId, p.onAccent);
        setColour (ToggleButton::textColourId, p.text);
        setColour (ToggleButton::tickColourId, p.accent);
        setColour (ToggleButton::tickDisabledColourId, p.off);
        setColour (Slider::trackColourId, p.accent);
        setColour (Slider::backgroundColourId, p.track);
        setColour (Slider::thumbColourId, p.accent);
        setColour (ComboBox::backgroundColourId, p.raised);
        setColour (ComboBox::textColourId, p.text);
        setColour (ComboBox::outlineColourId, Colours::transparentBlack);
        setColour (ComboBox::arrowColourId, p.dim);
        setColour (PopupMenu::backgroundColourId, p.card);
        setColour (PopupMenu::textColourId, p.text);
        setColour (PopupMenu::highlightedBackgroundColourId, p.accent);
        setColour (PopupMenu::highlightedTextColourId, p.onAccent);
        setColour (TextEditor::backgroundColourId, p.raised);
        setColour (TextEditor::textColourId, p.text);
        setColour (TextEditor::outlineColourId, Colours::transparentBlack);
        setColour (TextEditor::focusedOutlineColourId, p.accent);
        setColour (TextEditor::highlightColourId, p.accent.withAlpha (0.35f));
        setColour (CaretComponent::caretColourId, p.accent);
        setColour (ScrollBar::thumbColourId, p.dim.withAlpha (0.5f));
        setColour (TooltipWindow::backgroundColourId, p.raised);
        setColour (TooltipWindow::textColourId, p.text);
        setColour (TooltipWindow::outlineColourId, p.outline);
        setColour (BubbleComponent::backgroundColourId, p.raised);
        setColour (BubbleComponent::outlineColourId, p.outline);
    }

    ::juce::Font getTextButtonFont (::juce::TextButton&, int buttonHeight) override
    {
        return ::juce::Font (::juce::jmin (15.0f, (float) buttonHeight * 0.5f), ::juce::Font::bold);
    }

    void drawButtonBackground (::juce::Graphics& g, ::juce::Button& b, const ::juce::Colour& background,
                               bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto c = background.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.45f);
        if (down)      c = c.contrasting (0.12f);
        else if (over) c = c.contrasting (0.06f);
        g.setColour (c);
        g.fillRoundedRectangle (r, ::juce::jmin (10.0f, r.getHeight() * 0.5f));
    }

    void drawButtonText (::juce::Graphics& g, ::juce::TextButton& b, bool, bool) override
    {
        g.setFont (getTextButtonFont (b, b.getHeight()));
        const bool on = b.getToggleState();
        auto c = b.findColour (on ? ::juce::TextButton::textColourOnId : ::juce::TextButton::textColourOffId);
        g.setColour (c.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (8, 2), ::juce::Justification::centred, 2, 0.8f);
    }

    // toggle buttons are drawn as a switch on the left, text after it
    void drawToggleButton (::juce::Graphics& g, ::juce::ToggleButton& b, bool over, bool) override
    {
        auto r = b.getLocalBounds();
        const float h = 20.0f, w = 36.0f;
        auto sw = ::juce::Rectangle<float> (w, h).withPosition (1.0f, (float) r.getCentreY() - h * 0.5f);
        const bool on = b.getToggleState();
        const float alpha = b.isEnabled() ? 1.0f : 0.45f;

        g.setColour ((on ? pal.accent : pal.track).withMultipliedAlpha (alpha).contrasting (over ? 0.05f : 0.0f));
        g.fillRoundedRectangle (sw, h * 0.5f);
        auto knob = sw.withWidth (h).reduced (3.0f).translated (on ? w - h : 0.0f, 0.0f);
        g.setColour (::juce::Colours::white.withMultipliedAlpha (alpha));
        g.fillEllipse (knob);

        g.setColour (b.findColour (::juce::ToggleButton::textColourId).withMultipliedAlpha (alpha));
        g.setFont (::juce::Font (14.0f));
        g.drawFittedText (b.getButtonText(), r.withTrimmedLeft ((int) w + 10), ::juce::Justification::centredLeft, 2, 0.8f);
    }

    void drawLinearSlider (::juce::Graphics& g, int x, int y, int width, int height,
                           float pos, float minPos, float maxPos,
                           const ::juce::Slider::SliderStyle style, ::juce::Slider& s) override
    {
        if (style != ::juce::Slider::LinearHorizontal)
        {
            SonoLookAndFeel::drawLinearSlider (g, x, y, width, height, pos, minPos, maxPos, style, s);
            return;
        }
        const float alpha = s.isEnabled() ? 1.0f : 0.45f;
        const float cy = (float) y + (float) height * 0.5f;
        const float th = 4.0f;
        auto track = ::juce::Rectangle<float> ((float) x, cy - th * 0.5f, (float) width, th);
        g.setColour (s.findColour (::juce::Slider::backgroundColourId).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (track, th * 0.5f);
        g.setColour (s.findColour (::juce::Slider::trackColourId).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (track.withRight (pos), th * 0.5f);
        const float k = 16.0f;
        g.setColour (s.findColour (::juce::Slider::thumbColourId).withMultipliedAlpha (alpha));
        g.fillEllipse (pos - k * 0.5f, cy - k * 0.5f, k, k);
        g.setColour (pal.bg.withAlpha (0.9f * alpha));
        g.fillEllipse (pos - 3.0f, cy - 3.0f, 6.0f, 6.0f);
    }

    int getSliderThumbRadius (::juce::Slider&) override { return 8; }

    ::juce::Slider::SliderLayout getSliderLayout (::juce::Slider& s) override
    {
        ::juce::Slider::SliderLayout l;
        l.sliderBounds = s.getLocalBounds().reduced (8, 0);
        return l;
    }

    void drawComboBox (::juce::Graphics& g, int width, int height, bool, int, int, int, int, ::juce::ComboBox& box) override
    {
        auto r = ::juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
        g.setColour (box.findColour (::juce::ComboBox::backgroundColourId).withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.5f));
        g.fillRoundedRectangle (r, ::juce::jmin (10.0f, r.getHeight() * 0.5f));
        ::juce::Path arrow;
        const float ax = (float) width - 18.0f, ay = (float) height * 0.5f;
        arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
        arrow.lineTo (ax, ay + 2.0f);
        arrow.lineTo (ax + 4.0f, ay - 2.0f);
        g.setColour (box.findColour (::juce::ComboBox::arrowColourId));
        g.strokePath (arrow, ::juce::PathStrokeType (1.6f, ::juce::PathStrokeType::curved, ::juce::PathStrokeType::rounded));
    }

    void positionComboBoxText (::juce::ComboBox& box, ::juce::Label& label, ::juce::Drawable*) override
    {
        label.setBounds (10, 1, box.getWidth() - 34, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    ::juce::Font getComboBoxFont (::juce::ComboBox& box) override
    {
        return ::juce::Font (::juce::jmin (14.0f, (float) box.getHeight() * 0.55f));
    }

    void fillTextEditorBackground (::juce::Graphics& g, int width, int height, ::juce::TextEditor& te) override
    {
        g.setColour (te.findColour (::juce::TextEditor::backgroundColourId));
        g.fillRoundedRectangle (::juce::Rectangle<float> ((float) width, (float) height), 8.0f);
    }

    void drawTextEditorOutline (::juce::Graphics& g, int width, int height, ::juce::TextEditor& te) override
    {
        if (te.hasKeyboardFocus (true) && ! te.isReadOnly())
        {
            g.setColour (te.findColour (::juce::TextEditor::focusedOutlineColourId));
            g.drawRoundedRectangle (::juce::Rectangle<float> ((float) width, (float) height).reduced (0.75f), 8.0f, 1.5f);
        }
    }

    void drawScrollbar (::juce::Graphics& g, ::juce::ScrollBar& bar, int x, int y, int width, int height,
                        bool vertical, int thumbStart, int thumbSize, bool over, bool down) override
    {
        if (thumbSize <= 0) return;
        auto thumb = vertical ? ::juce::Rectangle<int> (x + width / 2 - 2, thumbStart, 4, thumbSize)
                              : ::juce::Rectangle<int> (thumbStart, y + height / 2 - 2, thumbSize, 4);
        g.setColour (bar.findColour (::juce::ScrollBar::thumbColourId).withMultipliedAlpha (over || down ? 1.0f : 0.7f));
        g.fillRoundedRectangle (thumb.toFloat(), 2.0f);
    }

    int getDefaultScrollbarWidth() override { return 10; }

private:
    Palette pal;
};

// small drawing helpers shared by the TailSONcale screens
inline void drawCard (::juce::Graphics& g, ::juce::Rectangle<int> r, const Palette& p, float radius = 12.0f)
{
    g.setColour (p.card);
    g.fillRoundedRectangle (r.toFloat(), radius);
    g.setColour (p.outline);
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), radius, 1.0f);
}

inline void drawDot (::juce::Graphics& g, ::juce::Rectangle<int> area, ::juce::Colour c, int size = 8)
{
    g.setColour (c);
    g.fillEllipse (area.withSizeKeepingCentre (size, size).toFloat());
}

} // namespace tailsoncale
