#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace
{
constexpr int moduleCount = 3;
constexpr int rateCount = 11;
constexpr float defaultTempo = 120.0f;
constexpr std::array<const char*, moduleCount> prefixes { "chop", "stutter", "reverse" };
constexpr std::array<const char*, moduleCount> names { "CHOP", "STUTTER", "REVERSE" };
constexpr std::array<double, rateCount> beats { 4, 2, 1, 0.5, 1.0 / 3, 0.25, 1.0 / 6,
                                                0.125, 1.0 / 12, 0.0625, 0.03125 };
const juce::StringArray rates { "1 Bar", "1/2", "1/4", "1/8", "1/8T", "1/16",
                                "1/16T", "1/32", "1/32T", "1/64", "1/128" };
const juce::StringArray modes { "Auto", "Manual", "Random" };
juce::String id(int module, const char* suffix) { return juce::String(prefixes[module]) + suffix; }

struct ModulePreset
{
    bool enabled;
    int rate;
    float amount;
    int mode = 0;
};

struct Preset
{
    const char* name;
    ModulePreset chop, stutter, reverse;
    float chaos = 0, mix = 100, output = 0;
};

constexpr Preset presets[] {
    { "Init",              {0, 3, 100}, {0, 5, 65},  {0, 3, 55} },
    { "Vocal Chop",        {1, 3, 78},  {0, 5, 65},  {0, 3, 55} },
    { "Staircase",         {1, 2, 72},  {1, 5, 68},  {0, 3, 55}, 28, 90 },
    { "Broken CD",         {0, 3, 100}, {1, 7, 82, 2}, {0, 3, 55}, 52 },
    { "Digicore",          {1, 5, 94},  {1, 6, 76},  {0, 3, 55}, 19, 94 },
    { "Hyperpop",          {1, 6, 90},  {1, 7, 82},  {1, 5, 54, 2}, 34, 92 },
    { "Reverse Syllables", {0, 3, 100}, {0, 5, 65},  {1, 5, 72}, 0, 90 },
    { "Glitch Adlibs",     {0, 3, 100}, {1, 7, 45, 2}, {1, 5, 36, 2}, 27, 88 },
    { "Buffer Error",      {1, 7, 100, 2}, {1, 9, 68, 2}, {1, 8, 50, 2}, 68 },
    { "Melody Flip",       {0, 3, 100}, {0, 5, 65},  {1, 2, 87}, 10, 96 },
    { "Drum Destroyer",    {1, 5, 100}, {1, 7, 92},  {0, 3, 55}, 16, 100, -2 },
    { "Dariacore",         {1, 7, 100}, {1, 8, 92},  {1, 6, 64}, 76, 96, -2 },
    { "Micro Glitch",      {1, 10, 81}, {1, 10, 85}, {1, 9, 66, 2}, 17, 85 },
    { "Total Chaos",       {1, 5, 100, 2}, {1, 7, 92, 2}, {1, 5, 89, 2}, 100, 100, -2 }
};
constexpr int presetCount = static_cast<int>(std::size(presets));

juce::AudioProcessorValueTreeState::ParameterLayout makeParameters()
{
    juce::AudioProcessorValueTreeState::ParameterLayout result;
    for (int i = 0; i < moduleCount; ++i)
    {
        const auto name = juce::String(names[i]) + " ";
        const auto initial = std::array { presets[0].chop, presets[0].stutter, presets[0].reverse }[i];
        result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id(i, "On"), 1}, name + "Enabled", false));
        result.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{id(i, "Rate"), 1}, name + "Rate", rates, initial.rate));
        result.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id(i, "Amount"), 1},
            name + (i == 0 ? "Depth" : "Amount"), juce::NormalisableRange<float>(0, 100, 1), initial.amount, juce::AudioParameterFloatAttributes{}.withLabel("%")));
        result.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{id(i, "Mode"), 1}, name + "Trigger Mode", modes, 0));
        result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id(i, "Trigger"), 1}, name + "Trigger", false));
    }
    result.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"chaos", 1}, "Chaos",
        juce::NormalisableRange<float>(0, 100, 1), 0.0f, juce::AudioParameterFloatAttributes{}.withLabel("%")));
    result.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"mix", 1}, "Mix",
        juce::NormalisableRange<float>(0, 100, 1), 100.0f, juce::AudioParameterFloatAttributes{}.withLabel("%")));
    result.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"out", 1}, "Out",
        juce::NormalisableRange<float>(-24, 12, 0.1f), 0.0f, juce::AudioParameterFloatAttributes{}.withLabel("dB")));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bypass", 1}, "Bypass", false));
    return result;
}

struct Settings
{
    bool on, held;
    int rate, mode;
    float amount;
};

struct StereoHistory
{
    void prepare(int size, int channels)
    {
        for (int c = 0; c < static_cast<int>(samples.size()); ++c)
            samples[c].resize(c < channels ? static_cast<size_t>(size) : 0);
        capacity = size;
        clear();
    }

    void clear() noexcept { written = 0; cursor = 0; }

    void push(const std::array<float, 2>& frame, int channels) noexcept
    {
        for (int c = 0; c < channels; ++c)
            samples[c][static_cast<size_t>(cursor)] = frame[c];
        if (++cursor == capacity)
            cursor = 0;
        ++written;
    }

    float read(int channel, int64_t absolute) const noexcept
    {
        return samples[channel][static_cast<size_t>(absolute % capacity)];
    }

    std::array<std::vector<float>, 2> samples;
    int capacity = 0, cursor = 0;
    int64_t written = 0;
};

uint64_t randomBits(uint64_t value) noexcept
{
    value = (value ^ (value >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    value = (value ^ (value >> 27)) * UINT64_C(0x94d049bb133111eb);
    return value ^ (value >> 31);
}

float randomUnit(uint64_t key) noexcept
{
    return static_cast<float>(randomBits(key) >> 40) * (1.0f / 16777216.0f);
}

struct Effect
{
    void reset() noexcept
    {
        history.clear();
        nextBeat = startBeat = endBeat = 0;
        base = barOrigin = 0;
        previousRate = previousMode = -1;
        running = active = held = false;
        playbackLength = cursor = 0;
        anchor = 0;
        canRepeat = wasChaotic = manualAttack = false;
        transition = 0;
        chopGain = 1;
        lastDelta = exitDelta = {};
    }

    void startInterval(double boundary, double beatPerSample, double barBeats,
                       const Settings& settings, float chaos, int module, bool immediate) noexcept
    {
        const auto key = static_cast<uint64_t>(static_cast<int64_t>(std::llround(boundary * 3072.0)))
                       * UINT64_C(0x9e3779b97f4a7c15) + static_cast<uint64_t>(module + 1) * 71;
        int rate = settings.rate;
        if (!immediate && randomUnit(key + 1) < chaos)
        {
            const int variation = 1 + static_cast<int>(std::round(chaos * 5));
            const int offset = static_cast<int>(randomUnit(key + 2) * (2 * variation + 1)) - variation;
            rate = juce::jlimit(0, rateCount - 1, rate + offset);
        }

        const double step = rate == 0 ? barBeats : beats[rate];
        startBeat = boundary + (immediate ? 0.0 : step * chaos * 0.55 * randomUnit(key + 3));
        endBeat = boundary + step;
        nextBeat = endBeat;

        float probability = module == 0 ? (settings.mode == 2 ? 0.5f : 1.0f) : settings.amount;
        if (probability > 0 && probability < 1)
            probability = juce::jlimit(0.0f, 1.0f, probability + (randomUnit(key + 4) - 0.5f) * chaos * 0.5f);
        active = settings.mode == 1 ? settings.held : randomUnit(key + 5) < probability;
        manualAttack = immediate;
        if (module == 0)
            return;

        exitDelta = lastDelta;
        transition = 1;
        const int maxLength = (history.capacity - 2) / (module == 1 ? 3 : 2);
        const auto requested = static_cast<int>(std::min(static_cast<double>(maxLength), std::round(step / beatPerSample)));
        const int length = juce::jlimit(1, maxLength, requested);
        // In Auto and Manual, a successful stutter can play the same slice on two consecutive steps.
        // Random mode independently captures a fresh slice for each trigger.
        const bool repeat = active && canRepeat && cursor > 0 && length == playbackLength
                            && settings.mode != 2 && !immediate;
        cursor = 0;
        playbackLength = length;
        if (!repeat)
            anchor = history.written - length;
        active = active && anchor >= 0;
        canRepeat = module == 1 && active && !repeat;
    }

    bool schedule(double beat, double beatPerSample, double barBeats, double currentBarOrigin,
                  const Settings& settings, float chaos, int module) noexcept
    {
        const bool enabled = settings.on && (settings.mode != 1 || settings.held);
        const bool pressed = settings.mode == 1 && settings.held && !held;
        held = settings.held;
        if (!enabled)
        {
            if (running)
            {
                exitDelta = lastDelta;
                transition = 1;
            }
            running = active = canRepeat = false;
            return false;
        }

        if (!running || settings.rate != previousRate || settings.mode != previousMode
            || (wasChaotic && chaos == 0)
            || std::abs(base - (settings.rate == 0 ? barBeats : beats[settings.rate])) > 1.0e-8
            || (settings.rate == 0 && std::abs(std::remainder(currentBarOrigin - barOrigin, barBeats)) > 1.0e-8))
        {
            base = settings.rate == 0 ? barBeats : beats[settings.rate];
            previousRate = settings.rate;
            previousMode = settings.mode;
            barOrigin = currentBarOrigin;
            const double origin = settings.rate == 0 ? barOrigin : 0.0;
            nextBeat = origin + std::ceil((beat - origin - beatPerSample * 0.1) / base) * base;
            active = canRepeat = false;
            if (running)
            {
                exitDelta = lastDelta;
                transition = 1;
            }
        }
        running = true;
        wasChaotic = chaos > 0;

        if (pressed || beat + beatPerSample * 0.1 >= nextBeat)
        {
            startInterval(pressed ? beat : nextBeat, beatPerSample, barBeats, settings, chaos, module, pressed);
            if (pressed)
            {
                const double origin = settings.rate == 0 ? barOrigin : 0.0;
                nextBeat = origin + (std::floor((beat - origin + beatPerSample * 0.1) / base) + 1) * base;
                endBeat = nextBeat;
            }
        }
        return active && beat + beatPerSample * 0.1 >= startBeat;
    }

    bool process(std::array<float, 2>& frame, int channels, double beat, double beatPerSample,
                 double barBeats, double currentBarOrigin, const Settings& settings,
                 float chaos, int module, float smoothing, int edgeSamples) noexcept
    {
        const bool engaged = schedule(beat, beatPerSample, barBeats, currentBarOrigin, settings, chaos, module);
        if (module == 0)
        {
            const bool secondHalf = beat + beatPerSample * 0.1 >= (startBeat + endBeat) * 0.5;
            const bool cut = engaged && (secondHalf != manualAttack);
            const float target = cut ? 1 - settings.amount : 1.0f;
            chopGain += (target - chopGain) * smoothing;
            for (int c = 0; c < channels; ++c)
                frame[c] *= chopGain;
            return cut && settings.amount > 0;
        }

        history.push(frame, channels);
        const bool reversing = module == 2;
        // Repeat seams and reverse boundaries blend into the live signal.
        const bool playing = engaged && cursor < playbackLength
                            && anchor >= history.written - history.capacity;
        const int position = playing ? cursor : 0;
        const int edge = juce::jmax(1, juce::jmin(edgeSamples, playbackLength / 4));
        const float blend = playing ? juce::jlimit(0.0f, 1.0f,
            static_cast<float>(juce::jmin(position, playbackLength - 1 - position)) / static_cast<float>(edge)) : 0.0f;
        const int64_t readPosition = anchor + (reversing ? playbackLength - 1 - position : position);

        for (int c = 0; c < channels; ++c)
        {
            const float delta = playing ? (history.read(c, readPosition) - frame[c]) * blend : 0.0f;
            lastDelta[c] = delta + (exitDelta[c] - delta) * transition;
            frame[c] += lastDelta[c];
        }
        transition = juce::jmax(0.0f, transition - 1.0f / static_cast<float>(edgeSamples));
        if (playing)
            ++cursor;
        return playing;
    }

    StereoHistory history;
    double nextBeat = 0, startBeat = 0, endBeat = 0, base = 0, barOrigin = 0;
    int previousRate = -1, previousMode = -1, playbackLength = 0, cursor = 0;
    int64_t anchor = 0;
    bool active = false, running = false, held = false;
    bool canRepeat = false, wasChaotic = false, manualAttack = false;
    float chopGain = 1, transition = 0;
    std::array<float, 2> lastDelta {}, exitDelta {};
};
}

class Stairglitched final : public juce::AudioProcessor
{
public:
    Stairglitched() : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                                   .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
                     state(*this, nullptr, "Stairglitched", makeParameters())
    {
        for (int i = 0; i < moduleCount; ++i)
        {
            modules[i] = { raw(id(i, "On")), raw(id(i, "Rate")), raw(id(i, "Amount")),
                           raw(id(i, "Mode")), raw(id(i, "Trigger")) };
            activity[i].store(false);
        }
        chaos = raw("chaos");
        mix = raw("mix");
        gain = raw("out");
        bypass = raw("bypass");
    }

    const juce::String getName() const override { return "Stairglitched"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Stairglitched"; }
    void changeProgramName(int, const juce::String&) override {}
    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter("bypass"); }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    bool isBusesLayoutSupported(const BusesLayout& layout) const override
    {
        const auto output = layout.getMainOutputChannelSet();
        return (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo())
               && output == layout.getMainInputChannelSet();
    }

    void prepareToPlay(double sampleRate, int) override
    {
        rateHz = sampleRate;
        // Up to 12 seconds per fragment at the lowest supported tempo in 4/4.
        const int channels = getTotalNumInputChannels();
        effects[1].history.prepare(static_cast<int>(std::ceil(36 * rateHz)) + 4, channels);
        effects[2].history.prepare(static_cast<int>(std::ceil(24 * rateHz)) + 4, channels);
        mixSmooth.reset(rateHz, 0.008);
        gainSmooth.reset(rateHz, 0.012);
        bypassSmooth.reset(rateHz, 0.006);
        mixSmooth.setCurrentAndTargetValue(value(mix) * 0.01f);
        gainSmooth.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(value(gain)));
        bypassSmooth.setCurrentAndTargetValue(value(bypass));
        smoothing = 1.0f - static_cast<float>(std::exp(-1.0 / (0.0007 * rateHz)));
        edgeSamples = juce::jmax(2, static_cast<int>(std::round(rateHz * 0.0015)));
        reset();
        setLatencySamples(0);
    }

    void releaseResources() override {}
    void reset() override
    {
        resetEffects();
        clockValid = false;
        meter.store(0);
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override { render(buffer, false); }
    void processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override { render(buffer, true); }

    void getStateInformation(juce::MemoryBlock& block) override
    {
        auto snapshot = state.copyState();
        snapshot.setProperty("factoryPreset", factoryPreset.load(), nullptr);
        if (auto xml = snapshot.createXml())
            copyXmlToBinary(*xml, block);
    }

    void setStateInformation(const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary(data, size); xml && xml->hasTagName(state.state.getType()))
        {
            auto snapshot = juce::ValueTree::fromXml(*xml);
            state.replaceState(snapshot);
            factoryPreset.store(juce::jlimit(0, presetCount - 1, static_cast<int>(snapshot.getProperty("factoryPreset", 0))));
            revision.fetch_add(1);
        }
    }

    void loadPreset(int index)
    {
        if (!juce::isPositiveAndBelow(index, presetCount))
            return;
        const auto& preset = presets[index];
        const std::array settings { preset.chop, preset.stutter, preset.reverse };
        for (int i = 0; i < moduleCount; ++i)
        {
            setParameter(id(i, "On"), settings[i].enabled ? 1.0f : 0.0f);
            setParameter(id(i, "Rate"), static_cast<float>(settings[i].rate));
            setParameter(id(i, "Amount"), settings[i].amount);
            setParameter(id(i, "Mode"), static_cast<float>(settings[i].mode));
            setParameter(id(i, "Trigger"), 0.0f);
        }
        setParameter("chaos", preset.chaos);
        setParameter("mix", preset.mix);
        setParameter("out", preset.output);
        setParameter("bypass", 0);
        factoryPreset.store(index);
    }

    juce::AudioProcessorValueTreeState state;
    std::array<std::atomic<bool>, moduleCount> activity;
    std::atomic<float> meter { 0 };
    std::atomic<unsigned> renderCount { 0 };
    std::atomic<int> factoryPreset { 0 };

private:
    using Parameter = std::atomic<float>*;
    struct ModuleParameters { Parameter on, rate, amount, mode, trigger; };
    Parameter raw(const juce::String& key) { return state.getRawParameterValue(key); }
    static float value(Parameter parameter) noexcept { return parameter->load(std::memory_order_relaxed); }

    void setParameter(const juce::String& key, float amount)
    {
        auto* parameter = state.getParameter(key);
        const float normalized = parameter->convertTo0to1(amount);
        if (parameter->getValue() != normalized)
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost(normalized);
            parameter->endChangeGesture();
        }
    }

    void resetEffects() noexcept
    {
        for (auto& effect : effects)
            effect.reset();
    }

    void render(juce::AudioBuffer<float>& buffer, bool hostBypass)
    {
        juce::ScopedNoDenormals noDenormals;
        const int channels = buffer.getNumChannels();
        const int count = buffer.getNumSamples();
        if (channels < 1 || channels > 2 || count == 0)
            return;
        std::array<float*, 2> audio { buffer.getWritePointer(0), channels == 2 ? buffer.getWritePointer(1) : nullptr };

        double tempo = defaultTempo;
        double beat = clockValid ? nextPpq : 0.0;
        double barBeats = 4.0;
        double barOrigin = 0.0;
        bool playing = true, hostClock = false;
        juce::Optional<int64_t> positionSamples;
        if (auto* playhead = getPlayHead())
        {
            if (auto position = playhead->getPosition())
            {
                tempo = position->getBpm().orFallback(defaultTempo);
                playing = position->getIsPlaying();
                positionSamples = position->getTimeInSamples();
                if (auto ppq = position->getPpqPosition(); ppq && std::isfinite(*ppq))
                {
                    if (playing)
                        beat = *ppq;
                    hostClock = playing;
                }
                if (auto time = position->getTimeSignature(); time && time->numerator > 0 && time->denominator > 0)
                    barBeats = 4.0 * static_cast<double>(time->numerator) / time->denominator;
                if (auto lastBar = position->getPpqPositionOfLastBarStart(); lastBar && std::isfinite(*lastBar))
                    barOrigin = *lastBar;
            }
        }

        const double beatPerSample = (std::isfinite(tempo) && tempo > 0 ? tempo : defaultTempo) / (60.0 * rateHz);
        const auto currentRevision = revision.load();
        const bool jump = !clockValid || playing != wasPlaying || hostClock != hadHostClock
            || (hostClock && std::abs(beat - nextPpq) > juce::jmax(beatPerSample * 4, previousBeatStep * 4))
            || (playing && positionSamples && hadSamplePosition && *positionSamples != nextSample)
            || currentRevision != appliedRevision;
        if (jump)
        {
            resetEffects();
            if (!hostClock)
                beat = playing && positionSamples ? static_cast<double>(*positionSamples) * beatPerSample : 0.0;
        }
        appliedRevision = currentRevision;
        clockValid = true;
        wasPlaying = playing;
        hadHostClock = hostClock;
        hadSamplePosition = playing && positionSamples.hasValue();
        nextSample = positionSamples.orFallback(0) + count;
        nextPpq = beat + count * beatPerSample;
        previousBeatStep = beatPerSample;

        std::array<Settings, moduleCount> settings {};
        for (int i = 0; i < moduleCount; ++i)
        {
            const auto& params = modules[i];
            settings[i] = { value(params.on) > 0.5f, value(params.trigger) > 0.5f,
                            static_cast<int>(value(params.rate)), static_cast<int>(value(params.mode)),
                            value(params.amount) * 0.01f };
        }
        const auto chaosAmount = value(chaos) * 0.01f;
        mixSmooth.setTargetValue(value(mix) * 0.01f);
        gainSmooth.setTargetValue(juce::Decibels::decibelsToGain(value(gain)));
        bypassSmooth.setTargetValue(hostBypass ? 1.0f : value(bypass));
        float peak = 0;
        std::array<bool, moduleCount> active {};

        for (int sample = 0; sample < count; ++sample)
        {
            std::array<float, 2> dry { audio[0][sample], channels == 2 ? audio[1][sample] : 0.0f };
            auto wet = dry;
            const double sampleBeat = beat + sample * beatPerSample;
            for (int i = 0; i < moduleCount; ++i)
                active[i] = effects[i].process(wet, channels, sampleBeat, beatPerSample, barBeats, barOrigin,
                    settings[i], chaosAmount, i, smoothing, edgeSamples) || active[i];

            const float mixRatio = mixSmooth.getNextValue();
            const float outputGain = gainSmooth.getNextValue();
            const float bypassRatio = bypassSmooth.getNextValue();
            for (int c = 0; c < channels; ++c)
            {
                float output = (dry[c] + (wet[c] - dry[c]) * mixRatio) * outputGain;
                output = juce::jlimit(-4.0f, 4.0f, output);
                const float finalSample = dry[c] + (output - dry[c]) * (1.0f - bypassRatio);
                audio[c][sample] = finalSample;
                peak = juce::jmax(peak, std::abs(finalSample));
            }
        }

        const bool showActivity = bypassSmooth.getCurrentValue() < 0.99f && mixSmooth.getCurrentValue() > 0.001f;
        for (int i = 0; i < moduleCount; ++i)
            activity[i].store(active[i] && showActivity, std::memory_order_relaxed);
        const auto decay = static_cast<float>(std::exp(-count / (rateHz * 0.24)));
        meter.store(juce::jmax(peak, meter.load(std::memory_order_relaxed) * decay), std::memory_order_relaxed);
        renderCount.fetch_add(1, std::memory_order_relaxed);
    }

    std::array<ModuleParameters, moduleCount> modules;
    std::array<Effect, moduleCount> effects;
    Parameter chaos, mix, gain, bypass;
    juce::SmoothedValue<float> mixSmooth, gainSmooth, bypassSmooth;
    std::atomic<unsigned> revision { 0 };
    unsigned appliedRevision = 0;
    double rateHz = 44100, nextPpq = 0, previousBeatStep = 0;
    int64_t nextSample = 0;
    bool clockValid = false, wasPlaying = false, hadHostClock = false, hadSamplePosition = false;
    float smoothing = 1;
    int edgeSamples = 2;
};

#include "Editor.h"

juce::AudioProcessorEditor* Stairglitched::createEditor() { return new StairglitchedEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Stairglitched(); }





