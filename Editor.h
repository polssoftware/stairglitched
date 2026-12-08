#pragma once

namespace
{
const juce::Colour background { 0xff0d0a12 };
const juce::Colour surface { 0xff16111f };
const juce::Colour border { 0xff3b2a4c };
const juce::Colour purple { 0xffbb77ff };
const juce::Colour foreground { 0xffeee8f4 };
const juce::Colour muted { 0xffb2a3c2 };

juce::Font mono(float size)
{
    return juce::Font(juce::FontOptions("Consolas", size, juce::Font::plain));
}

class GlitchLook final : public juce::LookAndFeel_V4
{
public:
    GlitchLook()
    {
        setColour(juce::ComboBox::backgroundColourId, background);
        setColour(juce::ComboBox::outlineColourId, border);
        setColour(juce::ComboBox::textColourId, foreground);
        setColour(juce::ComboBox::arrowColourId, purple);
        setColour(juce::PopupMenu::backgroundColourId, surface);
        setColour(juce::PopupMenu::textColourId, foreground);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff5c3280));
        setColour(juce::PopupMenu::highlightedTextColourId, foreground);
    }

    juce::Font getComboBoxFont(juce::ComboBox&) override { return mono(13); }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float proportion,
                          float start, float end, juce::Slider& slider) override
    {
        const float radius = 0.43f * static_cast<float>(juce::jmin(w, h));
        const auto centre = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                    static_cast<float>(w), static_cast<float>(h)).getCentre();
        const float angle = start + proportion * (end - start);
        juce::Path track, fill;
        track.addCentredArc(centre.x, centre.y, radius, radius, 0, start, end, true);
        fill.addCentredArc(centre.x, centre.y, radius, radius, 0, start, angle, true);
        g.setColour(border);
        g.strokePath(track, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved));
        g.setColour(slider.isMouseOverOrDragging() ? purple.brighter(0.35f) : purple);
        g.strokePath(fill, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved));
        const juce::Rectangle<float> body(centre.x - radius + 7, centre.y - radius + 7,
                                          2 * radius - 14, 2 * radius - 14);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff30243e), body.getTopLeft(),
                                               background, body.getBottomRight(), false));
        g.fillEllipse(body);
        g.setColour(border);
        g.drawEllipse(body, 1);
        g.setColour(foreground);
        g.drawLine({ centre.getPointOnCircumference(radius * 0.31f, angle),
                     centre.getPointOnCircumference(radius - 11, angle) }, 2.25f);
    }
};

class PanelButton final : public juce::Button
{
public:
    explicit PanelButton(juce::String label) : Button(label) {}
    void paintButton(juce::Graphics& g, bool hover, bool down) override
    {
        auto area = getLocalBounds().toFloat().reduced(0.5f);
        const bool selected = getToggleState() || down;
        g.setColour(selected ? juce::Colour(0xff46275d) : (hover ? surface.brighter(0.24f) : background));
        g.fillRoundedRectangle(area, 3);
        g.setColour(selected ? purple : border);
        g.drawRoundedRectangle(area, 3, 1);
        const auto name = getButtonText();
        if (name == "Bypass" || name == "Enable")
        {
            g.setColour(name == "Bypass" && selected ? juce::Colour(0xffff8397) : (selected ? purple : muted));
            const auto centre = area.getCentre();
            juce::Path arc;
            arc.addCentredArc(centre.x, centre.y + 1, 5.5f, 5.5f, 0, 0.72f, 5.56f, true);
            g.strokePath(arc, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawVerticalLine(juce::roundToInt(centre.x), centre.y - 7.0f, centre.y);
            return;
        }
        g.setColour(isEnabled() ? foreground : muted.withAlpha(0.5f));
        g.setFont(mono(name == "<" || name == ">" ? 17.0f : 12.0f));
        g.drawText(name, getLocalBounds(), juce::Justification::centred);
    }
};

class Knob final : public juce::Component
{
public:
    Knob(Stairglitched& processor, const juce::String& parameter, juce::String label, bool small = false)
        : title(std::move(label)), diameter(small ? 58 : 80)
    {
        dial.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        dial.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        dial.setRotaryParameters(juce::MathConstants<float>::pi * 1.23f, juce::MathConstants<float>::pi * 2.77f, true);
        dial.setName(title);
        dial.setTitle(title);
        dial.setTooltip(title + " | Double-click to reset");
        addAndMakeVisible(dial);
        const auto& param = *processor.state.getParameter(parameter);
        dial.setDoubleClickReturnValue(true, param.convertFrom0to1(param.getDefaultValue()));
        dial.onValueChange = [this] { repaint(); };
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state, parameter, dial);
    }

    void resized() override { dial.setBounds((getWidth() - diameter) / 2, 0, diameter, diameter); }

    void paint(juce::Graphics& g) override
    {
        const auto value = dial.getValue();
        const auto display = title == "Rate" ? rates[juce::roundToInt(value)]
                           : title == "Out" ? juce::String(value, 1) + " dB"
                                            : juce::String(juce::roundToInt(value)) + "%";
        g.setFont(mono(14));
        g.setColour(foreground);
        g.drawText(title, 0, diameter + 1, getWidth(), 17, juce::Justification::centred);
        g.setColour(purple);
        g.setFont(mono(12));
        g.drawText(display, 0, diameter + 19, getWidth(), 17, juce::Justification::centred);
    }

private:
    juce::String title;
    int diameter;
    juce::Slider dial;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class ModulePanel final : public juce::Component
{
public:
    ModulePanel(Stairglitched& p, int module)
        : processor(p), index(module), rate(p, id(module, "Rate"), "Rate"),
          amount(p, id(module, "Amount"), module == 0 ? "Depth" : "Amount"),
          onAttach(p.state, id(module, "On"), on),
          triggerAttach(*p.state.getParameter(id(module, "Trigger")), [this](float value) {
              trigger.setToggleState(value > 0.5f, juce::dontSendNotification);
          })
    {
        for (auto* child : std::array<juce::Component*, 5>{ &rate, &amount, &on, &mode, &trigger })
            addAndMakeVisible(*child);
        on.setClickingTogglesState(true);
        on.setTooltip("Enable " + juce::String(names[index]).toLowerCase());
        mode.addItemList(modes, 1);
        mode.setTitle(juce::String(names[index]) + " trigger mode");
        mode.setTooltip("Select trigger mode");
        modeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            p.state, id(module, "Mode"), mode);
        trigger.setTooltip("Hold to trigger in Manual mode");
        trigger.setTriggeredOnMouseDown(true);
        trigger.onStateChange = [this] {
            const bool down = trigger.isDown() && trigger.isEnabled();
            if (down == buttonHeld)
                return;
            buttonHeld = down;
            if (down)
                triggerAttach.beginGesture();
            triggerAttach.setValueAsPartOfGesture(down ? 1.0f : 0.0f);
            if (!down)
                triggerAttach.endGesture();
        };
        triggerAttach.sendInitialUpdate();
        tick();
    }

    ~ModulePanel() override
    {
        if (buttonHeld)
        {
            triggerAttach.setValueAsPartOfGesture(0);
            triggerAttach.endGesture();
        }
    }

    void tick(bool recentAudio = false)
    {
        const bool enabled = on.getToggleState();
        const float alpha = enabled ? 1.0f : 0.48f;
        rate.setAlpha(alpha);
        amount.setAlpha(alpha);
        mode.setAlpha(alpha);
        trigger.setEnabled(enabled && mode.getSelectedId() == 2);
        trigger.setAlpha(alpha);
        const bool active = enabled && recentAudio && processor.activity[index].load(std::memory_order_relaxed);
        if (active)
            phase = (phase + 1) % 21;
        if (active || animated != active || previouslyEnabled != enabled)
            repaint();
        animated = active;
        previouslyEnabled = enabled;
    }

    void resized() override
    {
        on.setBounds(getWidth() - 37, 11, 25, 23);
        const int inner = (getWidth() - 16) / 2;
        rate.setBounds(8, 61, inner, 116);
        amount.setBounds(8 + inner, 61, inner, 116);
        mode.setBounds(12, getHeight() - 35, 90, 24);
        trigger.setBounds(getWidth() - 76, getHeight() - 35, 64, 24);
    }

    void paint(juce::Graphics& g) override
    {
        const auto box = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(surface);
        g.fillRoundedRectangle(box, 5);
        g.setColour(animated ? purple.withAlpha(0.72f) : border);
        g.drawRoundedRectangle(box, 5, 1);
        g.setColour(previouslyEnabled ? foreground : muted);
        g.setFont(mono(17));
        g.drawText(names[index], 12, 11, getWidth() - 54, 25, juce::Justification::centredLeft);
        g.setColour(border);
        g.fillRect(12, 43, getWidth() - 24, 1);
        if (animated)
        {
            const int start = 12 + phase * (getWidth() - 54) / 20;
            g.setColour(purple.withAlpha(0.78f));
            for (int step = 0; step < 5; ++step)
                g.fillRect(start + step * 6, 56 - step * 2, 6, 2);
        }
    }

private:
    Stairglitched& processor;
    int index;
    Knob rate, amount;
    PanelButton on { "Enable" }, trigger { "Trigger" };
    juce::ComboBox mode;
    juce::AudioProcessorValueTreeState::ButtonAttachment onAttach;
    juce::ParameterAttachment triggerAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttach;
    bool buttonHeld = false, animated = false, previouslyEnabled = false;
    int phase = 0;
};

class MainPanel final : public juce::Component, private juce::Timer
{
public:
    explicit MainPanel(Stairglitched& p)
        : processor(p), chop(p, 0), stutter(p, 1), reverse(p, 2), chaos(p, "chaos", "Chaos"),
          output(p, "out", "Out", true), mix(p, "mix", "Mix", true), bypassAttach(p.state, "bypass", bypass)
    {
        setLookAndFeel(&look);
        for (auto* child : std::array<juce::Component*, 10>{
                &chop, &stutter, &reverse, &chaos, &output, &mix, &previous, &next, &preset, &bypass })
            addAndMakeVisible(*child);
        bypass.setClickingTogglesState(true);
        bypass.setTooltip("Bypass Stairglitched");
        previous.setTooltip("Previous preset");
        next.setTooltip("Next preset");
        preset.setTitle("Factory preset");
        for (int i = 0; i < presetCount; ++i)
            preset.addItem(presets[i].name, i + 1);
        displayedPreset = processor.factoryPreset.load() + 1;
        preset.setSelectedId(displayedPreset, juce::dontSendNotification);
        preset.onChange = [this] { processor.loadPreset(preset.getSelectedId() - 1); };
        previous.onClick = [this] { cycle(-1); };
        next.onClick = [this] { cycle(1); };
        startTimerHz(30);
    }

    ~MainPanel() override
    {
        stopTimer();
        setLookAndFeel(nullptr);
    }

    void resized() override
    {
        previous.setBounds(384, 17, 25, 28);
        preset.setBounds(413, 17, 167, 28);
        next.setBounds(584, 17, 25, 28);
        bypass.setBounds(626, 17, 34, 28);
        chop.setBounds(16, 59, 208, 212);
        stutter.setBounds(234, 59, 208, 212);
        reverse.setBounds(452, 59, 208, 212);
        chaos.setBounds(75, 280, 100, 116);
        output.setBounds(482, 297, 74, 95);
        mix.setBounds(572, 297, 74, 95);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(background);
        g.setColour(border);
        g.fillRect(16, 49, 644, 1);
        g.fillRect(16, 278, 644, 1);

        const juce::Rectangle<int> title(20, 11, 355, 37);
        g.setFont(mono(29).boldened());
        g.setColour(foreground);
        g.drawText("Stairglitched", title, juce::Justification::centredLeft);
        for (int strip = 0; strip < 3; ++strip)
        {
            juce::Graphics::ScopedSaveState clip(g);
            g.reduceClipRegion(21 + strip * 44, 23 + strip * 5, 62, 2);
            g.setColour(background);
            g.fillRect(title);
            g.setColour(purple);
            g.drawText("Stairglitched", title.translated(3 - strip * 2, 0), juce::Justification::centredLeft);
        }

        const juce::Rectangle<int> meterFrame(448, 302, 9, 67);
        g.setColour(surface);
        g.fillRect(meterFrame);
        const float db = juce::Decibels::gainToDecibels(displayPeak, -48.0f);
        const auto lit = juce::roundToInt(juce::jlimit(0.0f, 1.0f, (db + 48) / 54) * meterFrame.getHeight());
        g.setColour(db > 0 ? juce::Colour(0xffff8397) : purple);
        g.fillRect(meterFrame.withTrimmedTop(meterFrame.getHeight() - lit));
        g.setColour(border);
        g.drawRect(meterFrame);
        g.setFont(mono(10));
        g.setColour(muted);
        g.drawText("0", 421, 302, 22, 13, juce::Justification::centredRight);
        g.drawText("-24", 421, 331, 22, 13, juce::Justification::centredRight);
        g.drawText("-48", 421, 357, 22, 13, juce::Justification::centredRight);
        g.drawText((db <= -48 ? juce::String("-inf") : juce::String(db, 1)) + " dB",
                   416, 374, 64, 15, juce::Justification::centred);
    }

private:
    void timerCallback() override
    {
        const auto blocks = processor.renderCount.load(std::memory_order_relaxed);
        idleTicks = blocks == lastRenderCount ? juce::jmin(30, idleTicks + 1) : 0;
        lastRenderCount = blocks;
        const bool recentAudio = idleTicks < 4;
        for (auto* panel : { &chop, &stutter, &reverse })
            panel->tick(recentAudio);
        const int selected = processor.factoryPreset.load() + 1;
        if (displayedPreset != selected)
        {
            displayedPreset = selected;
            preset.setSelectedId(selected, juce::dontSendNotification);
        }
        const float peak = recentAudio ? processor.meter.load(std::memory_order_relaxed) : displayPeak * 0.8f;
        if (std::abs(peak - displayPeak) > 0.0003f)
        {
            displayPeak = peak;
            repaint(416, 300, 64, 94);
        }
    }

    void cycle(int delta)
    {
        const int selected = (processor.factoryPreset.load() + delta + presetCount) % presetCount;
        processor.loadPreset(selected);
        preset.setSelectedId(selected + 1, juce::dontSendNotification);
    }

    Stairglitched& processor;
    GlitchLook look;
    ModulePanel chop, stutter, reverse;
    Knob chaos, output, mix;
    PanelButton previous { "<" }, next { ">" }, bypass { "Bypass" };
    juce::ComboBox preset;
    juce::AudioProcessorValueTreeState::ButtonAttachment bypassAttach;
    juce::TooltipWindow tooltips { this, 650 };
    int displayedPreset = 1, idleTicks = 0;
    unsigned lastRenderCount = 0;
    float displayPeak = 0;
};
}

class StairglitchedEditor final : public juce::AudioProcessorEditor
{
public:
    explicit StairglitchedEditor(Stairglitched& p) : AudioProcessorEditor(p), panel(p)
    {
        addAndMakeVisible(panel);
        panel.setSize(676, 406);
        setResizable(true, true);
        setResizeLimits(574, 345, 1352, 812);
        if (auto* limits = getConstrainer())
            limits->setFixedAspectRatio(676.0 / 406.0);
        setSize(676, 406);
    }

    void resized() override
    {
        const float scale = juce::jmin(getWidth() / 676.0f, getHeight() / 406.0f);
        panel.setTransform(juce::AffineTransform::scale(scale).translated(
            (getWidth() - 676 * scale) * 0.5f, (getHeight() - 406 * scale) * 0.5f));
    }

    void paint(juce::Graphics& g) override { g.fillAll(background); }

private:
    MainPanel panel;
};



