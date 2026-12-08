#include "../Plugin.cpp"
#include <iostream>
#include <stdexcept>

namespace
{
void require(bool condition, const char* problem)
{
    if (!condition)
        throw std::runtime_error(problem);
}

void set(Stairglitched& plugin, const juce::String& id, float value)
{
    auto* parameter = plugin.state.getParameter(id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

float inputAt(int sample) { return static_cast<float>(sample % 1451) * 0.0004f + 0.1f; }

struct Playhead final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo position;
        position.setBpm(120);
        position.setPpqPosition(static_cast<double>(sample) * 2 / sampleRate);
        position.setTimeInSamples(sample);
        position.setIsPlaying(true);
        position.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
        return position;
    }

    int sample = 0;
    double sampleRate = 48000;
};

struct Render
{
    Render(Stairglitched& p, int channels = 2, double rate = 48000) : plugin(p), channels(channels)
    {
        if (channels == 1)
        {
            auto buses = p.getBusesLayout();
            buses.inputBuses.set(0, juce::AudioChannelSet::mono());
            buses.outputBuses.set(0, juce::AudioChannelSet::mono());
            require(p.setBusesLayout(buses), "Mono layout rejected");
        }
        head.sampleRate = rate;
        p.setPlayHead(&head);
        p.setNonRealtime(true);
        p.setRateAndBufferSizeDetails(rate, 521);
        p.prepareToPlay(rate, 521);
    }

    ~Render() { plugin.setPlayHead(nullptr); }

    std::vector<float> run(int count, int blockSize, bool bypass = false)
    {
        std::vector<float> output;
        output.reserve(static_cast<size_t>(count));
        juce::MidiBuffer midi;
        for (int done = 0; done < count;)
        {
            const int size = juce::jmin(blockSize, count - done);
            juce::AudioBuffer<float> buffer(channels, size);
            for (int i = 0; i < size; ++i)
            {
                const float input = inputAt(head.sample + i);
                buffer.setSample(0, i, input);
                if (channels == 2)
                    buffer.setSample(1, i, -input * 0.5f);
            }
            if (bypass)
                plugin.processBlockBypassed(buffer, midi);
            else
                plugin.processBlock(buffer, midi);
            for (int i = 0; i < size; ++i)
            {
                const float wet = buffer.getSample(0, i);
                require(std::isfinite(wet), "Nonfinite output");
                if (channels == 2)
                    require(std::abs(buffer.getSample(1, i) + wet * 0.5f) < 1.0e-6f,
                            "Stereo channels lost alignment");
                output.push_back(wet);
            }
            done += size;
            head.sample += size;
        }
        return output;
    }

    Stairglitched& plugin;
    int channels;
    Playhead head;
};

void enable(Stairglitched& p, int module)
{
    set(p, id(module, "On"), 1);
    set(p, id(module, "Rate"), 10);
    set(p, id(module, "Amount"), 100);
}

void testIndividualModules()
{
    for (int module = 0; module < moduleCount; ++module)
    {
        Stairglitched p;
        enable(p, module);
        Render render(p);
        const auto audio = render.run(2400, 193);
        if (module == 0)
        {
            require(audio[250] == inputAt(250), "Chop altered the open gate");
            require(std::abs(audio[700]) < 0.0001f, "Chop did not close the gate");
        }
        if (module == 1)
        {
            require(std::abs(audio[950] - inputAt(200)) < 1.0e-6f, "Stutter did not replay captured audio");
            require(std::abs(audio[1700] - inputAt(200)) < 1.0e-6f, "Stutter did not repeat the captured slice");
        }
        if (module == 2)
        {
            require(std::abs(audio[950] - inputAt(549)) < 1.0e-6f, "Reverse did not read the slice backward");
            render.head.sample = 0;
            const auto afterSeek = render.run(500, 131);
            require(afterSeek[350] == inputAt(350), "Reverse leaked capture history across a loop or seek");
        }
    }
}

void testManualAndBypass()
{
    Stairglitched p;
    enable(p, 0);
    set(p, "chopMode", 1);
    Render render(p, 1, 192000);
    require(p.getLatencySamples() == 0, "Incorrect latency");
    const auto idle = render.run(1200, 521);
    require(idle[1100] == inputAt(1100), "Manual effect ran without a trigger");
    set(p, "chopTrigger", 1);
    const auto held = render.run(900, 123);
    require(held[700] < 0.005f, "Manual gate did not react to automation");
    set(p, "chopTrigger", 0);
    const auto released = render.run(1000, 137);
    require(std::abs(released[900] - inputAt(3000)) < 0.001f, "Manual gate failed to release");
    set(p, "chopTrigger", 1);
    const auto bypassed = render.run(4000, 317, true);
    require(bypassed[2000] == inputAt(5100), "Host bypass altered dry audio");
}

void testPresetRoundTrip()
{
    Stairglitched a, b;
    a.loadPreset(presetCount - 1);
    set(a, "mix", 73);
    juce::MemoryBlock saved;
    a.getStateInformation(saved);
    b.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    require(b.factoryPreset.load() == presetCount - 1, "Preset label did not survive state restore");
    require(b.state.getRawParameterValue("mix")->load() == 73, "Custom preset edit did not survive state restore");
    Render first(a), second(b);
    const auto original = first.run(48000, 137);
    const auto restored = second.run(48000, 521);
    for (size_t i = 0; i < original.size(); ++i)
        require(std::abs(original[i] - restored[i]) < 1.0e-6f, "Chaos render differed with restored state or block size");
    std::unique_ptr<juce::AudioProcessorEditor> editor(b.createEditor());
    require(editor->isResizable(), "Editor is not resizable");
    const auto preview = editor->createComponentSnapshot(editor->getLocalBounds());
    require(preview.isValid() && preview.getWidth() == 676, "Editor did not render");
}
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    try
    {
        testIndividualModules();
        testManualAndBypass();
        testPresetRoundTrip();
        std::cout << "Stairglitched smoke tests passed\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}


