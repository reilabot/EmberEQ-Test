#include "PluginEditor.h"
#include "PluginProcessor.h"
#include <cmath>
#include <complex>

namespace
{
const juce::Colour background { 0xff121416 };
const juce::Colour panel { 0xff1b1e21 };
const juce::Colour text { 0xffeee8dd };
const juce::Colour muted { 0xff8e969b };
const juce::Colour copper { 0xffdfa070 };
const std::array<juce::Colour, 4> bandColours {
    juce::Colour (0xffdfa070), juce::Colour (0xffa9c797),
    juce::Colour (0xff89bfc9), juce::Colour (0xffbcaae0) };

juce::String parameterID (int index, const char* suffix)
{
    return "band" + juce::String (index + 1) + suffix;
}

float readParameter (const EmberEQAudioProcessor& p, const juce::String& id)
{
    return p.apvts.getRawParameterValue (id)->load (std::memory_order_relaxed);
}

juce::String formatFrequency (double frequency)
{
    return frequency >= 1000.0 ? juce::String (frequency / 1000.0, 2) + " kHz"
                               : juce::String (frequency, 0) + " Hz";
}

void caption (juce::Graphics& g, juce::StringRef label, juce::Rectangle<int> bounds,
              float size = 11.0f, juce::Colour colour = muted,
              juce::Justification justification = juce::Justification::centredLeft)
{
    g.setColour (colour);
    g.setFont (juce::Font (size, juce::Font::plain));
    g.drawText (label, bounds, justification);
}
}

class EmberLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    EmberLookAndFeel()
    {
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, copper.withAlpha (0.35f));
        setColour (juce::Slider::trackColourId, copper);
        setColour (juce::Slider::backgroundColourId, juce::Colour (0xff30353a));
        setColour (juce::Slider::thumbColourId, copper);
        setColour (juce::TextButton::textColourOffId, muted);
        setColour (juce::TextButton::textColourOnId, background);
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff252a2e));
        setColour (juce::TextButton::buttonOnColourId, copper);
        setColour (juce::ToggleButton::textColourId, muted);
        setColour (juce::ToggleButton::tickColourId, copper);
        setColour (juce::ToggleButton::tickDisabledColourId, muted);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff30353a));
        setColour (juce::TooltipWindow::textColourId, text);
        setColour (juce::TooltipWindow::outlineColourId, juce::Colour (0xff464d52));
        setColour (juce::TextEditor::backgroundColourId, panel);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, copper);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float position, float start, float end, juce::Slider& slider) override
    {
        auto area = juce::Rectangle<float> ((float) x, (float) y,
                                            (float) width, (float) height).reduced (7.0f);
        const auto radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
        const auto centre = area.getCentre();
        const auto angle = start + position * (end - start);
        auto knob = juce::Rectangle<float> (radius * 1.59f, radius * 1.59f).withCentre (centre);
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, start, end, true);
        g.setColour (juce::Colour (0xff343a3f));
        g.strokePath (track, juce::PathStrokeType (2.7f, juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));

        const auto normalisedDefault = slider.getName() == "Mix" ? 0.0
            : slider.valueToProportionOfLength (slider.getDoubleClickReturnValue());
        const auto neutral = start + (float) normalisedDefault * (end - start);
        juce::Path active;
        active.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                             juce::jmin (neutral, angle), juce::jmax (neutral, angle), true);
        g.setColour (slider.findColour (juce::Slider::rotarySliderFillColourId));
        g.strokePath (active, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.fillEllipse (knob.translated (0.0f, 2.0f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff41464a), centre.x, knob.getY(),
                                               juce::Colour (0xff25292d), centre.x, knob.getBottom(), false));
        g.fillEllipse (knob);
        g.setColour (juce::Colour (0xff4c5154));
        g.drawEllipse (knob, 0.8f);
        const auto tip = centre.getPointOnCircumference (radius * 0.63f, angle);
        const auto base = centre.getPointOnCircumference (radius * 0.41f, angle);
        g.setColour (text);
        g.drawLine ({ base, tip }, 2.4f);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& colour, bool hover, bool down) override
    {
        auto fill = button.getToggleState() ? button.findColour (juce::TextButton::buttonOnColourId)
                                            : colour;
        if (hover || down) fill = fill.brighter (down ? 0.12f : 0.05f);
        g.setColour (fill);
        g.fillRoundedRectangle (button.getLocalBounds().toFloat(), 5.0f);
        g.setColour (juce::Colours::white.withAlpha (0.045f));
        g.drawRoundedRectangle (button.getLocalBounds().toFloat().reduced (0.5f), 5.0f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int height) override
    {
        return juce::Font (juce::jmin (12.0f, height * 0.45f), juce::Font::bold);
    }
};

class EmberEQGraph final : public juce::Component
{
public:
    explicit EmberEQGraph (EmberEQAudioProcessor& p) : processor (p)
    {
        spectrum.fill (-100.0f);
        setWantsKeyboardFocus (true);
        setTitle ("Equalizer graph");
        setDescription ("Drag a band to change frequency and gain. Scroll to change Q. Arrow keys adjust the selected band.");
    }

    ~EmberEQGraph() override { finishGesture(); }
    std::function<void(int)> onSelection;
    int selected = 0;

    void updateSpectrum (const float* bins)
    {
        for (size_t i = 0; i < spectrum.size(); ++i)
        {
            const auto level = juce::Decibels::gainToDecibels (bins[i] / 1024.0f, -100.0f);
            spectrum[i] = level > spectrum[i] ? level : 0.85f * spectrum[i] + 0.15f * level;
        }
    }

    void decaySpectrum()
    {
        for (auto& bin : spectrum) bin = juce::jmax (-100.0f, bin - 1.1f);
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff171a1d));
        g.fillRoundedRectangle (bounds, 8.0f);
        const auto area = plotArea();

        g.saveState();
        g.reduceClipRegion (area.toNearestInt());
        drawSpectrum (g, area);

        constexpr std::array<float, 10> ticks { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
        for (auto hz : ticks)
        {
            g.setColour (juce::Colours::white.withAlpha (0.055f));
            g.drawVerticalLine (juce::roundToInt (frequencyX (hz)), area.getY(), area.getBottom());
        }
        for (int db = -18; db <= 18; db += 6)
        {
            g.setColour (juce::Colours::white.withAlpha (db == 0 ? 0.18f : 0.055f));
            g.drawHorizontalLine (juce::roundToInt (gainY ((float) db)), area.getX(), area.getRight());
        }

        std::array<Band, 4> bands;
        for (int i = 0; i < 4; ++i) bands[(size_t) i] = currentBand (i);
        juce::Path combined, selectedCurve;
        constexpr int points = 480;
        for (int i = 0; i <= points; ++i)
        {
            const auto x = area.getX() + area.getWidth() * (float) i / points;
            const auto frequencyHz = xFrequency (x);
            double sum = 0.0;
            for (const auto& band : bands) sum += magnitudeDB (band, frequencyHz);
            const auto y = gainY ((float) sum);
            const auto selectedY = gainY ((float) magnitudeDB (bands[(size_t) selected], frequencyHz));
            if (i == 0) { combined.startNewSubPath (x, y); selectedCurve.startNewSubPath (x, selectedY); }
            else { combined.lineTo (x, y); selectedCurve.lineTo (x, selectedY); }
        }
        auto fill = combined;
        fill.lineTo (area.getRight(), gainY (0.0f));
        fill.lineTo (area.getX(), gainY (0.0f));
        fill.closeSubPath();
        g.setColour (copper.withAlpha (0.07f));
        g.fillPath (fill);
        g.setColour (bandColours[(size_t) selected].withAlpha (0.3f));
        g.strokePath (selectedCurve, juce::PathStrokeType (1.2f));
        g.setColour (text.withAlpha (0.92f));
        g.strokePath (combined, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));

        for (int i = 0; i < 4; ++i)
        {
            const auto& band = bands[(size_t) i];
            const auto pos = juce::Point<float> (frequencyX ((float) band.frequency), gainY ((float) band.gain));
            auto colour = bandColours[(size_t) i];
            if (! band.enabled) colour = muted.withAlpha (0.45f);
            if (selected == i)
            {
                g.setColour (colour.withAlpha (0.13f));
                g.fillEllipse (juce::Rectangle<float> (32, 32).withCentre (pos));
                g.setColour (colour.withAlpha (0.4f));
                g.drawEllipse (juce::Rectangle<float> (27, 27).withCentre (pos), 1.0f);
            }
            g.setColour (colour);
            g.fillEllipse (juce::Rectangle<float> (18, 18).withCentre (pos));
            g.setColour (background);
            g.setFont (juce::Font (10.0f, juce::Font::bold));
            g.drawText (juce::String (i + 1), juce::Rectangle<int> (18, 18).withCentre (pos.roundToInt()),
                        juce::Justification::centred);
        }
        g.restoreState();

        caption (g, "FREQUENCY / GAIN", { 16, 8, 180, 17 }, 10.0f);
        caption (g, "POST OUTPUT SPECTRUM", { getWidth() - 190, 8, 174, 17 }, 9.5f,
                 muted.withAlpha (0.7f), juce::Justification::centredRight);
        for (auto hz : ticks)
        {
            auto label = hz >= 1000.0f ? juce::String ((int) (hz / 1000)) + "k" : juce::String ((int) hz);
            caption (g, label, { juce::roundToInt (frequencyX (hz)) - 21, getHeight() - 25, 42, 16 },
                     10.0f, muted, juce::Justification::centred);
        }
        for (int db = -12; db <= 12; db += 6)
            caption (g, (db > 0 ? "+" : "") + juce::String (db),
                     { getWidth() - 34, juce::roundToInt (gainY ((float) db)) - 7, 28, 14 },
                     10.0f, muted, juce::Justification::centred);
        g.setColour (juce::Colours::white.withAlpha (0.055f));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);
    }

    void mouseDown (const juce::MouseEvent& event) override
    {
        grabKeyboardFocus();
        const auto band = findBand (event.position);
        if (band < 0) return;
        selected = band;
        if (onSelection) onSelection (selected);
        processor.apvts.getParameter (parameterID (selected, "Freq"))->beginChangeGesture();
        processor.apvts.getParameter (parameterID (selected, "Gain"))->beginChangeGesture();
        dragging = selected;
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& event) override
    {
        if (dragging < 0) return;
        setParameter (parameterID (dragging, "Freq"), xFrequency (event.position.x));
        setParameter (parameterID (dragging, "Gain"), yGain (event.position.y));
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override { finishGesture(); }

    void mouseDoubleClick (const juce::MouseEvent& event) override
    {
        const auto band = findBand (event.position);
        if (band < 0) return;
        finishGesture();
        auto* parameter = processor.apvts.getParameter (parameterID (band, "Gain"));
        parameter->beginChangeGesture();
        setParameter (parameterID (band, "Gain"), 0.0f);
        parameter->endChangeGesture();
    }

    void mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override
    {
        const auto underMouse = findBand (event.position);
        if (underMouse >= 0 && underMouse != selected)
        {
            selected = underMouse;
            if (onSelection) onSelection (selected);
        }
        const auto id = parameterID (selected, "Q");
        auto* parameter = processor.apvts.getParameter (id);
        parameter->beginChangeGesture();
        setParameter (id, readParameter (processor, id) * std::pow (1.15f, wheel.deltaY * 10.0f));
        parameter->endChangeGesture();
        repaint();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const auto code = key.getKeyCode();
        const auto horizontal = code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey;
        const auto vertical = code == juce::KeyPress::upKey || code == juce::KeyPress::downKey;
        if (! horizontal && ! vertical) return false;
        const auto id = parameterID (selected, horizontal ? "Freq" : "Gain");
        auto value = readParameter (processor, id);
        const auto positive = code == juce::KeyPress::rightKey || code == juce::KeyPress::upKey;
        const auto coarse = key.getModifiers().isShiftDown();
        if (horizontal) value *= std::pow (coarse ? 1.15f : 1.03f, positive ? 1.0f : -1.0f);
        else value += (coarse ? 1.0f : 0.2f) * (positive ? 1.0f : -1.0f);
        auto* parameter = processor.apvts.getParameter (id);
        parameter->beginChangeGesture();
        setParameter (id, value);
        parameter->endChangeGesture();
        return true;
    }

private:
    struct Band { double frequency, gain, q; bool enabled; };
    EmberEQAudioProcessor& processor;
    std::array<float, 1024> spectrum;
    int dragging = -1;

    juce::Rectangle<float> plotArea() const
    {
        return getLocalBounds().toFloat().withTrimmedLeft (22).withTrimmedRight (43)
                                        .withTrimmedTop (32).withTrimmedBottom (32);
    }
    float frequencyX (float hz) const
    {
        const auto a = plotArea();
        return a.getX() + a.getWidth() * std::log (juce::jlimit (20.0f, 20000.0f, hz) / 20.0f) / std::log (1000.0f);
    }
    float xFrequency (float x) const
    {
        const auto a = plotArea();
        return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (x - a.getX()) / a.getWidth()));
    }
    float gainY (float db) const
    {
        const auto a = plotArea();
        return a.getCentreY() - db * a.getHeight() / 42.0f;
    }
    float yGain (float y) const
    {
        const auto a = plotArea();
        return juce::jlimit (-18.0f, 18.0f, (a.getCentreY() - y) * 42.0f / a.getHeight());
    }
    Band currentBand (int index) const
    {
        return { readParameter (processor, parameterID (index, "Freq")),
                 readParameter (processor, parameterID (index, "Gain")),
                 readParameter (processor, parameterID (index, "Q")),
                 readParameter (processor, parameterID (index, "Enabled")) >= 0.5f };
    }
    double magnitudeDB (const Band& band, double frequency) const
    {
        if (! band.enabled) return 0.0;
        const auto sr = juce::jmax (8000.0, processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 44100.0);
        const auto f = juce::jlimit (20.0, sr * 0.45, band.frequency);
        const auto a = std::pow (10.0, band.gain / 40.0);
        const auto omega = juce::MathConstants<double>::twoPi * f / sr;
        const auto alpha = std::sin (omega) / (2.0 * juce::jmax (0.1, band.q));
        const auto cosine = -2.0 * std::cos (omega);
        const auto z = std::polar (1.0, -juce::MathConstants<double>::twoPi * juce::jmin (frequency, sr * 0.49) / sr);
        const auto numerator = (1.0 + alpha * a) + cosine * z + (1.0 - alpha * a) * z * z;
        const auto denominator = (1.0 + alpha / a) + cosine * z + (1.0 - alpha / a) * z * z;
        return 20.0 * std::log10 (juce::jmax (1.0e-9, std::abs (numerator / denominator)));
    }
    void drawSpectrum (juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto sr = processor.getSampleRate();
        if (sr <= 0.0) return;
        juce::Path path;
        path.startNewSubPath (area.getX(), area.getBottom());
        for (int x = (int) area.getX(); x <= (int) area.getRight(); x += 2)
        {
            const auto bin = juce::jlimit (1.0f, 1022.0f, xFrequency ((float) x) * 2048.0f / (float) sr);
            const auto lower = (size_t) bin;
            const auto level = juce::jmap (bin - (float) lower, spectrum[lower], spectrum[lower + 1]);
            const auto y = juce::jmap (juce::jlimit (-90.0f, 0.0f, level), -90.0f, 0.0f,
                                      area.getBottom(), area.getY());
            path.lineTo ((float) x, y);
        }
        path.lineTo (area.getRight(), area.getBottom());
        path.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff819198).withAlpha (0.24f),
                                               0, area.getY(), juce::Colour (0xff819198).withAlpha (0.015f),
                                               0, area.getBottom(), false));
        g.fillPath (path);
        g.setColour (juce::Colour (0xff819198).withAlpha (0.22f));
        g.strokePath (path, juce::PathStrokeType (1.0f));
    }
    int findBand (juce::Point<float> position) const
    {
        int result = -1;
        float distance = 24.0f;
        for (int i = 0; i < 4; ++i)
        {
            const auto b = currentBand (i);
            const auto d = position.getDistanceFrom ({ frequencyX ((float) b.frequency), gainY ((float) b.gain) });
            if (d < distance) { result = i; distance = d; }
        }
        return result;
    }
    void setParameter (const juce::String& id, float value)
    {
        if (auto* parameter = processor.apvts.getParameter (id))
        {
            const auto& range = parameter->getNormalisableRange();
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (
                juce::jlimit (range.start, range.end, value)));
        }
    }
    void finishGesture()
    {
        if (dragging < 0) return;
        processor.apvts.getParameter (parameterID (dragging, "Freq"))->endChangeGesture();
        processor.apvts.getParameter (parameterID (dragging, "Gain"))->endChangeGesture();
        dragging = -1;
    }
};

EmberEQAudioProcessorEditor::EmberEQAudioProcessorEditor (EmberEQAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), theme (std::make_unique<EmberLookAndFeel>()),
      graph (std::make_unique<EmberEQGraph> (p))
{
    setLookAndFeel (theme.get());
    setOpaque (true);
    setResizable (false, false);
    addAndMakeVisible (*graph);
    graph->onSelection = [this] (int band) { selectBand (band); };

    const std::array<const char*, 4> ids { "drive", "tone", "mix", "output" };
    const std::array<const char*, 4> names { "Drive", "Tone", "Mix", "Output" };
    const std::array<const char*, 4> tips {
        "Drive: pushes the signal into smooth saturation. Double-click to reset.",
        "Tone: shapes the saturated signal from darker to brighter. Double-click to reset.",
        "Mix: blends the latency-aligned equalized signal with saturation and tone. 0% keeps EQ only.",
        "Output: final gain after the dry/wet blend. Keep the output meter below 0 dBFS." };
    const std::array<double, 4> defaults { 0.0, 0.0, 100.0, 0.0 };
    for (size_t i = 0; i < mainKnobs.size(); ++i)
    {
        auto& slider = mainKnobs[i];
        slider.setName (names[i]);
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.22f,
                                    juce::MathConstants<float>::pi * 2.78f, true);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 108, 24);
        slider.setColour (juce::Slider::rotarySliderFillColourId, copper);
        slider.setTooltip (tips[i]);
        slider.setDoubleClickReturnValue (true, defaults[i]);
        slider.setMouseDragSensitivity (200);
        addAndMakeVisible (slider);
        mainAttachments[i] = std::make_unique<SliderAttachment> (processor.apvts, ids[i], slider);
        if (i == 0 || i == 3) slider.setTextValueSuffix (" dB");
        else if (i == 2) slider.setTextValueSuffix (" %");
        slider.setNumDecimalPlacesToDisplay (i == 1 || i == 2 ? 0 : 1);
        slider.textFromValueFunction = [i] (double value) {
            return juce::String (value, i == 1 || i == 2 ? 0 : 1);
        };
        slider.updateText();
    }

    for (int i = 0; i < 4; ++i)
    {
        auto& button = bandButtons[(size_t) i];
        button.setButtonText (juce::String (i + 1));
        button.setColour (juce::TextButton::buttonOnColourId, bandColours[(size_t) i]);
        button.setTooltip ("Select EQ band " + juce::String (i + 1));
        button.onClick = [this, i] { selectBand (i); };
        addAndMakeVisible (button);
    }

    for (auto* slider : { &frequency, &gain, &q })
    {
        slider->setSliderStyle (juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle (juce::Slider::TextBoxAbove, false, 130, 24);
        slider->setMouseDragSensitivity (300);
        addAndMakeVisible (*slider);
    }
    frequency.setName ("Selected band frequency");
    frequency.setTooltip ("Center frequency of the selected bell band. You can type an exact value.");
    gain.setName ("Selected band gain");
    gain.setTooltip ("Boost or cut the selected EQ band. Double-click for 0 dB.");
    gain.setDoubleClickReturnValue (true, 0.0);
    q.setName ("Selected band Q");
    q.setTooltip ("Bandwidth: lower Q is wider, higher Q is narrower. You can also scroll over the graph.");
    q.setDoubleClickReturnValue (true, 0.707);
    addAndMakeVisible (bandEnabled);
    bandEnabled.setTooltip ("Enable or disable the selected EQ band.");
    addAndMakeVisible (bypassButton);
    bypassButton.setClickingTogglesState (true);
    bypassButton.setTooltip ("Bypass all processing while preserving the plugin latency.");
    bypassAttachment = std::make_unique<ButtonAttachment> (processor.apvts, "bypass", bypassButton);

    selectBand (0);
    setSize (1020, 680);
    startTimerHz (30);
}

EmberEQAudioProcessorEditor::~EmberEQAudioProcessorEditor()
{
    stopTimer();
    graph.reset();
    setLookAndFeel (nullptr);
}

void EmberEQAudioProcessorEditor::selectBand (int index)
{
    selectedBand = juce::jlimit (0, 3, index);
    graph->selected = selectedBand;
    for (int i = 0; i < 4; ++i)
        bandButtons[(size_t) i].setToggleState (i == selectedBand, juce::dontSendNotification);
    // Destroy old attachments before attaching another parameter to the same control.
    frequencyAttachment.reset(); gainAttachment.reset(); qAttachment.reset(); enabledAttachment.reset();
    frequencyAttachment = std::make_unique<SliderAttachment> (processor.apvts, parameterID (selectedBand, "Freq"), frequency);
    gainAttachment = std::make_unique<SliderAttachment> (processor.apvts, parameterID (selectedBand, "Gain"), gain);
    qAttachment = std::make_unique<SliderAttachment> (processor.apvts, parameterID (selectedBand, "Q"), q);
    enabledAttachment = std::make_unique<ButtonAttachment> (processor.apvts, parameterID (selectedBand, "Enabled"), bandEnabled);
    // Assign formatting after attachment construction (JUCE attaches its parameter formatter).
    frequency.textFromValueFunction = [] (double value) { return formatFrequency (value); };
    frequency.valueFromTextFunction = [] (const juce::String& value) {
        return value.getDoubleValue() * (value.containsIgnoreCase ("k") ? 1000.0 : 1.0);
    };
    gain.setTextValueSuffix (" dB");
    gain.setNumDecimalPlacesToDisplay (1);
    q.setNumDecimalPlacesToDisplay (2);
    gain.textFromValueFunction = [] (double value) { return juce::String (value, 1); };
    q.textFromValueFunction = [] (double value) { return juce::String (value, 2); };
    frequency.updateText(); gain.updateText(); q.updateText();
    const auto colour = bandColours[(size_t) selectedBand];
    for (auto* slider : { &frequency, &gain, &q })
    {
        slider->setColour (juce::Slider::trackColourId, colour);
        slider->setColour (juce::Slider::thumbColourId, colour);
    }
    bandEnabled.setColour (juce::ToggleButton::tickColourId, colour);
    repaint();
}

void EmberEQAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);
    // A small ember mark, drawn entirely as vector geometry.
    juce::Path mark;
    mark.startNewSubPath (39, 30); mark.cubicTo (35, 43, 24, 44, 27, 55);
    mark.cubicTo (30, 66, 48, 65, 50, 54); mark.cubicTo (53, 43, 44, 42, 39, 30);
    g.setColour (copper); g.fillPath (mark);
    g.setColour (background); g.fillEllipse (35, 49, 8, 11);
    caption (g, "EMBER", { 65, 24, 150, 33 }, 28.0f, text);
    caption (g, "EQ", { 178, 28, 58, 29 }, 23.0f, copper);
    caption (g, "SATURATION  +  PARAMETRIC EQ", { 67, 60, 320, 18 }, 10.0f, muted);

    caption (g, "4x", { 475, 31, 36, 22 }, 15.0f, text, juce::Justification::centred);
    caption (g, "OVERSAMPLING", { 446, 56, 94, 15 }, 9.0f, muted, juce::Justification::centred);
    drawMeter (g, { 596.0f, 34.0f, 242.0f, 14.0f }, displayInput, "IN");
    drawMeter (g, { 596.0f, 58.0f, 242.0f, 14.0f }, displayOutput, "OUT");
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine (96, 28.0f, 992.0f);
    caption (g, "EQUALIZER", { 30, 104, 150, 19 }, 10.0f, muted);
    caption (g, "DRAG TO SHAPE  /  SCROLL FOR Q  /  DOUBLE-CLICK TO RESET GAIN",
             { 486, 104, 503, 19 }, 9.0f, muted, juce::Justification::centredRight);

    g.setColour (panel);
    g.fillRoundedRectangle (28.0f, 427.0f, 964.0f, 80.0f, 8.0f);
    caption (g, "BAND", { 44, 435, 160, 15 }, 9.0f);
    caption (g, "FREQUENCY", { 264, 435, 145, 16 }, 9.0f, muted, juce::Justification::centred);
    caption (g, "GAIN", { 451, 435, 145, 16 }, 9.0f, muted, juce::Justification::centred);
    caption (g, "Q / WIDTH", { 638, 435, 145, 16 }, 9.0f, muted, juce::Justification::centred);
    g.setColour (juce::Colours::white.withAlpha (0.055f));
    g.drawVerticalLine (235, 442.0f, 490.0f);
    g.drawVerticalLine (820, 442.0f, 490.0f);

    const std::array<const char*, 4> names { "DRIVE", "TONE", "MIX", "OUTPUT" };
    const std::array<const char*, 4> descriptions { "Soft harmonic colour", "Dark to bright", "EQ only / saturated", "Final level" };
    for (int i = 0; i < 4; ++i)
    {
        const auto x = 28 + i * 241;
        caption (g, names[(size_t) i], { x + 22, 526, 105, 20 }, 12.0f, text);
        caption (g, descriptions[(size_t) i], { x + 22, 548, 121, 17 }, 9.5f);
        if (i == 1) caption (g, "-100       0       +100", { x + 22, 579, 105, 16 }, 9.0f);
        else if (i == 0) caption (g, "0 - 24 dB", { x + 22, 579, 105, 16 }, 9.0f);
        else if (i == 2) caption (g, "0 - 100%", { x + 22, 579, 105, 16 }, 9.0f);
        else caption (g, "-24 / +12 dB", { x + 22, 579, 105, 16 }, 9.0f);
        if (i != 3)
        {
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.drawVerticalLine (x + 241, 531.0f, 624.0f);
        }
    }
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine (644, 28.0f, 992.0f);
    caption (g, "EQ  >  SATURATION  >  TONE  >  MIX  >  OUTPUT", { 30, 651, 550, 18 }, 9.0f);
    const auto isBypassed = readParameter (processor, "bypass") >= 0.5f;
    caption (g, isBypassed ? "BYPASSED" : "EMBER EQ  /  v1.0", { 770, 651, 220, 18 },
             9.0f, isBypassed ? copper : muted, juce::Justification::centredRight);
}

void EmberEQAudioProcessorEditor::drawMeter (juce::Graphics& g, juce::Rectangle<float> area,
                                            float value, const juce::String& name)
{
    const auto db = juce::Decibels::gainToDecibels (value, -90.0f);
    caption (g, name, area.withWidth (28).toNearestInt(), 9.0f);
    auto bar = area.withTrimmedLeft (33).withTrimmedRight (53).reduced (0.0f, 4.0f);
    g.setColour (juce::Colour (0xff30353a));
    g.fillRoundedRectangle (bar, 2.0f);
    g.setColour (db >= 0.0f ? juce::Colour (0xffed786d) : copper.withAlpha (0.8f));
    g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f)), 2.0f);
    caption (g, db <= -80.0f ? "-inf" : juce::String (db, 1),
             area.withTrimmedLeft (area.getWidth() - 48).toNearestInt(), 10.0f,
             db >= 0.0f ? juce::Colour (0xffed786d) : muted, juce::Justification::centredRight);
}

void EmberEQAudioProcessorEditor::resized()
{
    bypassButton.setBounds (883, 37, 109, 32);
    graph->setBounds (28, 130, 964, 283);
    for (int i = 0; i < 4; ++i)
        bandButtons[(size_t) i].setBounds (44 + i * 43, 460, 35, 30);
    frequency.setBounds (254, 452, 165, 45);
    gain.setBounds (441, 452, 165, 45);
    q.setBounds (628, 452, 165, 45);
    bandEnabled.setBounds (850, 455, 120, 35);
    for (int i = 0; i < 4; ++i)
        mainKnobs[(size_t) i].setBounds (28 + i * 241 + 131, 518, 100, 117);
}

void EmberEQAudioProcessorEditor::timerCallback()
{
    displayInput = juce::jmax (processor.inputPeak.exchange (0.0f, std::memory_order_relaxed), displayInput * 0.87f);
    displayOutput = juce::jmax (processor.outputPeak.exchange (0.0f, std::memory_order_relaxed), displayOutput * 0.87f);
    bool receivedSpectrum = false;
    for (int i = 0; i < 4 && processor.popSpectrumBlock (fftBlock); ++i)
    {
        std::fill (fftData.begin(), fftData.end(), 0.0f);
        std::copy (fftBlock.begin(), fftBlock.end(), fftData.begin());
        fftWindow.multiplyWithWindowingTable (fftData.data(), 2048);
        fft.performFrequencyOnlyForwardTransform (fftData.data());
        graph->updateSpectrum (fftData.data());
        receivedSpectrum = true;
    }
    if (! receivedSpectrum) graph->decaySpectrum();
    repaint();
    graph->repaint();
}
