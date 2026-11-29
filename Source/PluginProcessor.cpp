#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <memory>

namespace
{
constexpr auto stateType = "WAWA_PANDA";
constexpr int footControllerCC = 4;
constexpr double handoffSeconds = 0.020;
constexpr float minimumCameraSmoothingMs = 8.0f;

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // ID 和版本提示写入宿主工程，后续只增加新参数，保持现有 ID 稳定。
    const auto addFloat = [&layout](const char* id, const char* name, const char* unit,
                                    float minimum, float maximum, float step, float initial)
    {
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> { minimum, maximum, step },
            initial, juce::AudioParameterFloatAttributes().withLabel(unit)));
    };

    using namespace WahParameterID;
    addFloat(sweepRange, "Sweep Range", "Hz", 1000.0f, 4000.0f, 1.0f, 2200.0f);
    addFloat(resonance, "Resonance", "Q", 0.7f, 12.0f, 0.01f, 4.5f);
    addFloat(mix, "Mix", "%", 0.0f, 100.0f, 0.1f, 65.0f);
    addFloat(sensitivity, "Sensitivity", "%", 25.0f, 200.0f, 1.0f, 100.0f);
    addFloat(attack, "Attack", "ms", 0.0f, 200.0f, 1.0f, 24.0f);
    addFloat(release, "Release", "ms", 0.0f, 500.0f, 1.0f, 120.0f);
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { mode, 1 }, "Mode", juce::StringArray { "Manual", "Camera" }, 0));
    addFloat(manualPosition, "Manual Position", "%", 0.0f, 100.0f, 0.1f, 50.0f);
    return layout;
}
}

WawaPandaAudioProcessor::WawaPandaAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, stateType, createParameterLayout()),
      sweepRange(parameters.getRawParameterValue(WahParameterID::sweepRange)),
      resonance(parameters.getRawParameterValue(WahParameterID::resonance)),
      mix(parameters.getRawParameterValue(WahParameterID::mix)),
      sensitivity(parameters.getRawParameterValue(WahParameterID::sensitivity)),
      attack(parameters.getRawParameterValue(WahParameterID::attack)),
      release(parameters.getRawParameterValue(WahParameterID::release)),
      mode(parameters.getRawParameterValue(WahParameterID::mode)),
      manualPosition(parameters.getRawParameterValue(WahParameterID::manualPosition))
{
}

const juce::String WawaPandaAudioProcessor::getName() const { return JucePlugin_Name; }
bool WawaPandaAudioProcessor::acceptsMidi() const { return true; }
bool WawaPandaAudioProcessor::producesMidi() const { return false; }
bool WawaPandaAudioProcessor::isMidiEffect() const { return false; }
double WawaPandaAudioProcessor::getTailLengthSeconds() const { return 0.25; }

void WawaPandaAudioProcessor::prepareToPlay(double sampleRate, int)
{
    previousManualPosition = readManualPosition();
    manualTarget = previousManualPosition;
    usedCamera = false;
    handoff.reset(sampleRate, handoffSeconds);
    handoff.setCurrentAndTargetValue(1.0);
    wah.prepare(sampleRate, readFilterSettings(), manualTarget);
}

void WawaPandaAudioProcessor::releaseResources() {}

void WawaPandaAudioProcessor::reset()
{
    wah.reset();
}

bool WawaPandaAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto output = layouts.getMainOutputChannelSet();
    // 效果器使用匹配的输入和输出总线，兼容单声道和立体声轨道。
    return layouts.getMainInputChannelSet() == output
        && (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo());
}

bool WawaPandaAudioProcessor::supportsDoublePrecisionProcessing() const { return true; }

WahFilter::Settings WawaPandaAudioProcessor::readFilterSettings() const noexcept
{
    return {
        sweepRange->load(std::memory_order_relaxed),
        resonance->load(std::memory_order_relaxed),
        mix->load(std::memory_order_relaxed) / 100.0f,
        attack->load(std::memory_order_relaxed),
        release->load(std::memory_order_relaxed)
    };
}

float WawaPandaAudioProcessor::readManualPosition() const noexcept
{
    return manualPosition->load(std::memory_order_relaxed) / 100.0f;
}

std::optional<float> WawaPandaAudioProcessor::readCameraPosition() const noexcept
{
    if (mode->load(std::memory_order_relaxed) < 0.5f || isNonRealtime())
        return std::nullopt;
    if (const auto camera = cameraControl.latest())
        return juce::jlimit(0.0f, 1.0f, *camera * (sensitivity->load(std::memory_order_relaxed) / 100.0f));
    return std::nullopt;
}

template <typename Sample>
void WawaPandaAudioProcessor::processAudio(juce::AudioBuffer<Sample>& audio,
                                          const juce::MidiBuffer& midi) noexcept
{
    juce::ScopedNoDenormals noDenormals;
    const auto restored = stateRestored.exchange(false, std::memory_order_acquire);
    const auto newPosition = readManualPosition();

    // 摄像头工作时也记录手动/MIDI 值，断开时能回到正确的踏板位置。
    if (restored || !juce::exactlyEqual(newPosition, previousManualPosition))
    {
        previousManualPosition = newPosition;
        manualTarget = newPosition;
    }

    const auto cameraPosition = readCameraPosition();
    const auto cameraActive = cameraPosition.has_value();
    if (usedCamera != cameraActive)
    {
        // 从实际扫频位置过渡，即使起音和释放设为 0 ms 也不会跳变。
        usedCamera = cameraActive;
        handoffStart = wah.getPosition();
        handoff.setCurrentAndTargetValue(0.0);
        handoff.setTargetValue(1.0);
    }

    wah.setTargets(readFilterSettings());
    auto event = midi.cbegin();
    const auto end = midi.cend();
    auto* const* samples = audio.getArrayOfWritePointers();
    const auto channelCount = audio.getNumChannels();

    for (int frame = 0; frame < audio.getNumSamples(); ++frame)
    {
        while (event != end && (*event).samplePosition <= frame)
        {
            const auto message = *event++;
            // 直接读取 MIDI 字节，避免构造长消息时在音频线程分配内存。
            if (message.numBytes == 3 && (message.data[0] & 0xf0) == 0xb0
                && message.data[1] == footControllerCC)
            {
                manualTarget = static_cast<double>(message.data[2] & 0x7f) / 127.0;
            }
        }

        auto target = cameraActive ? static_cast<double>(*cameraPosition) : manualTarget;
        if (handoff.isSmoothing())
        {
            target = handoffStart + handoff.getCurrentValue() * (target - handoffStart);
            handoff.getNextValue();
        }
        wah.advance(target, cameraActive ? minimumCameraSmoothingMs : 0.0f);
        for (int channel = 0; channel < channelCount; ++channel)
        {
            auto& sample = samples[channel][frame];
            sample = static_cast<Sample>(wah.processSample(channel, static_cast<double>(sample)));
        }
    }

    // 每个音频块只公布一次读数，绘制始终由编辑器线程负责。
    visualPosition.store(static_cast<float>(wah.getPosition()), std::memory_order_relaxed);
    visualFrequency.store(static_cast<float>(wah.getCentreFrequency()), std::memory_order_relaxed);
    visualRevision.fetch_add(1, std::memory_order_release);
}

void WawaPandaAudioProcessor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    processAudio(audio, midi);
}

void WawaPandaAudioProcessor::processBlock(juce::AudioBuffer<double>& audio, juce::MidiBuffer& midi)
{
    processAudio(audio, midi);
}

bool WawaPandaAudioProcessor::hasEditor() const { return true; }

WawaPandaAudioProcessor::WahVisualState WawaPandaAudioProcessor::getWahVisualState() const noexcept
{
    const auto revision = visualRevision.load(std::memory_order_acquire);
    return { visualPosition.load(std::memory_order_relaxed), visualFrequency.load(std::memory_order_relaxed), revision };
}

int WawaPandaAudioProcessor::getEditorZoom() const noexcept
{
    return editorZoom.load(std::memory_order_relaxed);
}

void WawaPandaAudioProcessor::setEditorZoom(int percentage) noexcept
{
    editorZoom.store(juce::jlimit(minimumEditorZoom, maximumEditorZoom, percentage), std::memory_order_relaxed);
}

MouthRange WawaPandaAudioProcessor::getMouthRange() const noexcept
{
    const juce::SpinLock::ScopedLockType lock(mouthRangeLock);
    return mouthRange;
}

void WawaPandaAudioProcessor::setMouthRange(MouthRange newRange) noexcept
{
    const juce::SpinLock::ScopedLockType lock(mouthRangeLock);
    mouthRange = newRange.isValid() ? newRange : MouthRange {};
}

juce::AudioProcessorEditor* WawaPandaAudioProcessor::createEditor()
{
    return new WawaPandaAudioProcessorEditor(*this);
}

int WawaPandaAudioProcessor::getNumPrograms() { return 1; }
int WawaPandaAudioProcessor::getCurrentProgram() { return 0; }
void WawaPandaAudioProcessor::setCurrentProgram(int) {}

const juce::String WawaPandaAudioProcessor::getProgramName(int index)
{
    return index == 0 ? juce::String("Default") : juce::String();
}

void WawaPandaAudioProcessor::changeProgramName(int, const juce::String&) {}

void WawaPandaAudioProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    auto snapshot = parameters.copyState();
    snapshot.setProperty("editorZoom", getEditorZoom(), nullptr);
    const auto range = getMouthRange();
    snapshot.setProperty("mouthClosed", static_cast<double>(range.closed), nullptr);
    snapshot.setProperty("mouthOpen", static_cast<double>(range.open), nullptr);
    if (const auto xml = snapshot.createXml())
        copyXmlToBinary(*xml, destination);
}

void WawaPandaAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    // 阶段 1 的空状态会保留当前参数。有效的阶段 2 状态会退出临时 MIDI 控制。
    if (const auto xml = getXmlFromBinary(data, sizeInBytes); xml && xml->hasTagName(stateType))
    {
        // 界面设置随工程保存。旧工程以 100% 打开。
        setEditorZoom(xml->getIntAttribute("editorZoom", 100));
        const MouthRange defaults;
        setMouthRange({ static_cast<float>(xml->getDoubleAttribute("mouthClosed", defaults.closed)),
                        static_cast<float>(xml->getDoubleAttribute("mouthOpen", defaults.open)) });
        parameters.replaceState(juce::ValueTree::fromXml(*xml));
        stateRestored.store(true, std::memory_order_release);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new WawaPandaAudioProcessor();
}
