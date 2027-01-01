#include "plugin/StateSerializer.h"
#include "dsp/Parameters.h"

#include <cmath>
#include <cstdlib>

namespace subtria::plugin
{

namespace
{

bool tryParseFiniteDouble(const juce::var& value, double& out) noexcept
{
    if (value.isVoid() || value.isUndefined())
        return false;

    if (value.isBool())
    {
        out = static_cast<bool>(value) ? 1.0 : 0.0;
        return true;
    }

    if (value.isInt() || value.isInt64() || value.isDouble())
    {
        const double d = static_cast<double>(value);
        if (!std::isfinite(d))
            return false;
        out = d;
        return true;
    }

    const juce::String text = value.toString().trim();
    if (text.isEmpty())
        return false;

    const auto utf8 = text.toRawUTF8();
    char* endPtr = nullptr;
    const double parsed = std::strtod(utf8, &endPtr);
    if (endPtr == utf8 || *endPtr != '\0' || !std::isfinite(parsed))
        return false;

    out = parsed;
    return true;
}

void setParamValue(juce::ValueTree& state, const juce::Identifier& id, double value)
{
    static const juce::Identifier kParamTag("PARAM");
    static const juce::Identifier kIdProp("id");
    static const juce::Identifier kValueProp("value");

    auto child = state.getChildWithProperty(kIdProp, id.toString());
    if (!child.isValid())
    {
        child = juce::ValueTree(kParamTag);
        child.setProperty(kIdProp, id.toString(), nullptr);
        state.addChild(child, -1, nullptr);
    }

    child.setProperty(kValueProp, value, nullptr);
}

double readSanitizedGain(const juce::ValueTree& incoming, const char* paramId)
{
    static const juce::Identifier kIdProp("id");
    static const juce::Identifier kValueProp("value");

    const auto child = incoming.getChildWithProperty(kIdProp, juce::String(paramId));
    if (!child.isValid())
        return static_cast<double>(dsp::kDefaultGainDb);

    double parsed = 0.0;
    if (!tryParseFiniteDouble(child.getProperty(kValueProp), parsed))
        return static_cast<double>(dsp::kDefaultGainDb);

    return static_cast<double>(dsp::sanitizeGainDb(static_cast<float>(parsed)));
}

double readSanitizedBypass(const juce::ValueTree& incoming, const char* paramId)
{
    static const juce::Identifier kIdProp("id");
    static const juce::Identifier kValueProp("value");

    const auto child = incoming.getChildWithProperty(kIdProp, juce::String(paramId));
    if (!child.isValid())
        return dsp::kDefaultBypass ? 1.0 : 0.0;

    double parsed = 0.0;
    if (!tryParseFiniteDouble(child.getProperty(kValueProp), parsed))
        return dsp::kDefaultBypass ? 1.0 : 0.0;

    return (parsed >= 0.5) ? 1.0 : 0.0;
}

} // namespace

void serializeState(juce::AudioProcessorValueTreeState& apvts, juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty(kSchemaVersionProperty, kStateSchemaVersion, nullptr);

    if (const auto xml = state.createXml())
        juce::AudioProcessor::copyXmlToBinary(*xml, destData);
}

bool deserializeState(juce::AudioProcessorValueTreeState& apvts, const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return false;

    const auto xml = juce::AudioProcessor::getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType()))
        return false;

    const auto incoming = juce::ValueTree::fromXml(*xml);
    if (!incoming.isValid() || incoming.getType() != apvts.state.getType())
        return false;

    auto sanitized = apvts.copyState();
    sanitized.setProperty(kSchemaVersionProperty, kStateSchemaVersion, nullptr);

    setParamValue(sanitized, juce::Identifier(dsp::kInputTrimParamId), readSanitizedGain(incoming, dsp::kInputTrimParamId));
    setParamValue(sanitized, juce::Identifier(dsp::kOutputParamId), readSanitizedGain(incoming, dsp::kOutputParamId));
    setParamValue(sanitized, juce::Identifier(dsp::kBypassParamId), readSanitizedBypass(incoming, dsp::kBypassParamId));

    apvts.replaceState(sanitized);
    return true;
}

} // namespace subtria::plugin
