#include "plugin/StateSerializer.h"

#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdlib>

namespace subtria::plugin
{

namespace
{

bool tryParseStrictInt(const juce::String& text, int& out) noexcept
{
    const juce::String trimmed = text.trim();
    if (trimmed.isEmpty())
        return false;

    const auto utf8 = trimmed.toRawUTF8();
    char* endPtr = nullptr;
    errno = 0;
    const long parsed = std::strtol(utf8, &endPtr, 10);
    if (errno != 0 || endPtr == utf8 || *endPtr != '\0')
        return false;

    if (parsed < static_cast<long>(INT_MIN) || parsed > static_cast<long>(INT_MAX))
        return false;

    out = static_cast<int>(parsed);
    return true;
}

bool tryParseStrictFiniteDouble(const juce::var& value, double& out) noexcept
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
    errno = 0;
    const double parsed = std::strtod(utf8, &endPtr);
    if (errno != 0 || endPtr == utf8 || *endPtr != '\0' || !std::isfinite(parsed))
        return false;

    out = parsed;
    return true;
}

bool tryReadRequiredGainDb(const juce::ValueTree& incoming, const char* paramId, float& out)
{
    static const juce::Identifier kIdProp("id");
    static const juce::Identifier kValueProp("value");

    const auto child = incoming.getChildWithProperty(kIdProp, juce::String(paramId));
    if (!child.isValid() || !child.hasProperty(kValueProp))
        return false;

    double parsed = 0.0;
    if (!tryParseStrictFiniteDouble(child.getProperty(kValueProp), parsed))
        return false;

    if (parsed < static_cast<double>(dsp::kMinGainDb)
        || parsed > static_cast<double>(dsp::kMaxGainDb))
        return false;

    out = static_cast<float>(parsed);
    return true;
}

bool tryReadRequiredBypass(const juce::ValueTree& incoming, const char* paramId, bool& out)
{
    static const juce::Identifier kIdProp("id");
    static const juce::Identifier kValueProp("value");

    const auto child = incoming.getChildWithProperty(kIdProp, juce::String(paramId));
    if (!child.isValid() || !child.hasProperty(kValueProp))
        return false;

    double parsed = 0.0;
    if (!tryParseStrictFiniteDouble(child.getProperty(kValueProp), parsed))
        return false;

    if (dsp::isExactEqual(parsed, 0.0))
    {
        out = false;
        return true;
    }

    if (dsp::isExactEqual(parsed, 1.0))
    {
        out = true;
        return true;
    }

    return false;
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

} // namespace

void serializeState(juce::AudioProcessorValueTreeState& apvts, juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty(kSchemaVersionProperty, kStateSchemaVersion, nullptr);

    if (const auto xml = state.createXml())
        juce::AudioProcessor::copyXmlToBinary(*xml, destData);
}

bool deserializeState(juce::AudioProcessorValueTreeState& apvts,
                      const void* data,
                      int sizeInBytes,
                      dsp::Parameters* outParams)
{
    if (data == nullptr || sizeInBytes <= 0)
        return false;

    const auto xml = juce::AudioProcessor::getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType()))
        return false;

    if (!xml->hasAttribute(kSchemaVersionProperty))
        return false;

    int version = 0;
    if (!tryParseStrictInt(xml->getStringAttribute(kSchemaVersionProperty), version))
        return false;

    if (version != kStateSchemaVersion)
        return false;

    const auto incoming = juce::ValueTree::fromXml(*xml);
    if (!incoming.isValid() || incoming.getType() != apvts.state.getType())
        return false;

    dsp::Parameters parsed{};
    if (!tryReadRequiredGainDb(incoming, dsp::kInputTrimParamId, parsed.inputTrimDb))
        return false;
    if (!tryReadRequiredGainDb(incoming, dsp::kOutputParamId, parsed.outputDb))
        return false;
    if (!tryReadRequiredBypass(incoming, dsp::kBypassParamId, parsed.bypass))
        return false;

    auto validated = apvts.copyState();
    validated.setProperty(kSchemaVersionProperty, kStateSchemaVersion, nullptr);
    setParamValue(validated, juce::Identifier(dsp::kInputTrimParamId), static_cast<double>(parsed.inputTrimDb));
    setParamValue(validated, juce::Identifier(dsp::kOutputParamId), static_cast<double>(parsed.outputDb));
    setParamValue(validated, juce::Identifier(dsp::kBypassParamId), parsed.bypass ? 1.0 : 0.0);

    apvts.replaceState(validated);
    if (outParams != nullptr)
        *outParams = parsed;

    return true;
}

} // namespace subtria::plugin
