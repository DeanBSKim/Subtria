#include "plugin/StateSerializer.h"

#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdlib>

namespace subtria::plugin
{

namespace
{

constexpr const char* kPresetIdProperty = "presetId";
constexpr const char* kPresetNameProperty = "presetName";
constexpr const char* kPresetIsFactoryProperty = "presetIsFactory";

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

bool tryReadRequiredFloatInRange(const juce::ValueTree& incoming,
                                 const char* paramId,
                                 float minVal,
                                 float maxVal,
                                 float& out)
{
    static const juce::Identifier kIdProp("id");
    static const juce::Identifier kValueProp("value");

    const auto child = incoming.getChildWithProperty(kIdProp, juce::String(paramId));
    if (!child.isValid() || !child.hasProperty(kValueProp))
        return false;

    double parsed = 0.0;
    if (!tryParseStrictFiniteDouble(child.getProperty(kValueProp), parsed))
        return false;

    if (!dsp::isValidInRange(parsed, static_cast<double>(minVal), static_cast<double>(maxVal)))
        return false;

    out = static_cast<float>(parsed);
    return true;
}

bool tryReadRequiredBool(const juce::ValueTree& incoming, const char* paramId, bool& out)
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

bool readToneParametersStrict(const juce::ValueTree& incoming, dsp::ToneParameters& out)
{
    return tryReadRequiredFloatInRange(incoming, dsp::kPreampDriveParamId, dsp::kMinUnit, dsp::kMaxUnit, out.drive)
        && tryReadRequiredFloatInRange(incoming, dsp::kPreampBlendParamId, dsp::kMinUnit, dsp::kMaxUnit, out.blend)
        && tryReadRequiredFloatInRange(incoming, dsp::kPreampPunchParamId, dsp::kMinUnit, dsp::kMaxUnit, out.punch)
        && tryReadRequiredFloatInRange(incoming, dsp::kPreampHarmonicsParamId, dsp::kMinUnit, dsp::kMaxUnit, out.harmonics)
        && tryReadRequiredFloatInRange(incoming, dsp::kPreampTouchParamId, dsp::kMinUnit, dsp::kMaxUnit, out.touch)
        && tryReadRequiredFloatInRange(incoming, dsp::kPreampLowProtectHzParamId, dsp::kMinLowProtectHz, dsp::kMaxLowProtectHz, out.lowProtectHz)
        && tryReadRequiredFloatInRange(incoming, dsp::kEqBassDbParamId, dsp::kMinEqDb, dsp::kMaxEqDb, out.bassDb)
        && tryReadRequiredFloatInRange(incoming, dsp::kEqContourDbParamId, dsp::kMinEqDb, dsp::kMaxEqDb, out.contourDb)
        && tryReadRequiredFloatInRange(incoming, dsp::kEqTrebleDbParamId, dsp::kMinEqDb, dsp::kMaxEqDb, out.trebleDb)
        && tryReadRequiredFloatInRange(incoming, dsp::kEqMidFreqHzParamId, dsp::kMinMidFreqHz, dsp::kMaxMidFreqHz, out.midFreqHz)
        && tryReadRequiredFloatInRange(incoming, dsp::kEqMidQParamId, dsp::kMinMidQ, dsp::kMaxMidQ, out.midQ)
        && tryReadRequiredFloatInRange(incoming, dsp::kPresetLevelDbParamId, dsp::kMinPresetLevelDb, dsp::kMaxPresetLevelDb, out.presetLevelDb);
}

bool readGlobalParametersStrict(const juce::ValueTree& incoming, dsp::GlobalParameters& out)
{
    return tryReadRequiredBool(incoming, dsp::kGlobalEqEnabledParamId, out.globalEqEnabled)
        && tryReadRequiredFloatInRange(incoming, dsp::kGlobalLowCutHzParamId, dsp::kMinGlobalLowCutHz, dsp::kMaxGlobalLowCutHz, out.globalLowCutHz)
        && tryReadRequiredFloatInRange(incoming, dsp::kGlobalEqLowFreqHzParamId, dsp::kMinGlobalLowFreqHz, dsp::kMaxGlobalLowFreqHz, out.globalLowFreqHz)
        && tryReadRequiredFloatInRange(incoming, dsp::kGlobalEqLowDbParamId, dsp::kMinEqDb, dsp::kMaxEqDb, out.globalLowDb)
        && tryReadRequiredFloatInRange(incoming, dsp::kGlobalEqHighFreqHzParamId, dsp::kMinGlobalHighFreqHz, dsp::kMaxGlobalHighFreqHz, out.globalHighFreqHz)
        && tryReadRequiredFloatInRange(incoming, dsp::kGlobalEqHighDbParamId, dsp::kMinEqDb, dsp::kMaxEqDb, out.globalHighDb)
        && tryReadRequiredFloatInRange(incoming, dsp::kOutputParamId, dsp::kMinGainDb, dsp::kMaxGainDb, out.outputDb);
}

void writeGlobalParametersToValueTree(juce::ValueTree& state, const dsp::GlobalParameters& g)
{
    setParamValue(state, juce::Identifier(dsp::kGlobalEqEnabledParamId), g.globalEqEnabled ? 1.0 : 0.0);
    setParamValue(state, juce::Identifier(dsp::kGlobalLowCutHzParamId), static_cast<double>(g.globalLowCutHz));
    setParamValue(state, juce::Identifier(dsp::kGlobalEqLowFreqHzParamId), static_cast<double>(g.globalLowFreqHz));
    setParamValue(state, juce::Identifier(dsp::kGlobalEqLowDbParamId), static_cast<double>(g.globalLowDb));
    setParamValue(state, juce::Identifier(dsp::kGlobalEqHighFreqHzParamId), static_cast<double>(g.globalHighFreqHz));
    setParamValue(state, juce::Identifier(dsp::kGlobalEqHighDbParamId), static_cast<double>(g.globalHighDb));
    setParamValue(state, juce::Identifier(dsp::kOutputParamId), static_cast<double>(g.outputDb));
}

} // namespace

void writeToneParametersToValueTree(juce::ValueTree& state, const dsp::ToneParameters& t)
{
    setParamValue(state, juce::Identifier(dsp::kPreampDriveParamId), static_cast<double>(t.drive));
    setParamValue(state, juce::Identifier(dsp::kPreampBlendParamId), static_cast<double>(t.blend));
    setParamValue(state, juce::Identifier(dsp::kPreampPunchParamId), static_cast<double>(t.punch));
    setParamValue(state, juce::Identifier(dsp::kPreampHarmonicsParamId), static_cast<double>(t.harmonics));
    setParamValue(state, juce::Identifier(dsp::kPreampTouchParamId), static_cast<double>(t.touch));
    setParamValue(state, juce::Identifier(dsp::kPreampLowProtectHzParamId), static_cast<double>(t.lowProtectHz));
    setParamValue(state, juce::Identifier(dsp::kEqBassDbParamId), static_cast<double>(t.bassDb));
    setParamValue(state, juce::Identifier(dsp::kEqContourDbParamId), static_cast<double>(t.contourDb));
    setParamValue(state, juce::Identifier(dsp::kEqTrebleDbParamId), static_cast<double>(t.trebleDb));
    setParamValue(state, juce::Identifier(dsp::kEqMidFreqHzParamId), static_cast<double>(t.midFreqHz));
    setParamValue(state, juce::Identifier(dsp::kEqMidQParamId), static_cast<double>(t.midQ));
    setParamValue(state, juce::Identifier(dsp::kPresetLevelDbParamId), static_cast<double>(t.presetLevelDb));
}

void serializeState(juce::AudioProcessorValueTreeState& apvts,
                    juce::MemoryBlock& destData,
                    const PresetMetadata& meta)
{
    auto state = apvts.copyState();
    state.setProperty(kSchemaVersionProperty, kStateSchemaVersion, nullptr);
    state.setProperty(kPresetIdProperty, meta.id, nullptr);
    state.setProperty(kPresetNameProperty, meta.name, nullptr);
    state.setProperty(kPresetIsFactoryProperty, meta.isFactory, nullptr);

    if (const auto xml = state.createXml())
        juce::AudioProcessor::copyXmlToBinary(*xml, destData);
}

bool deserializeState(juce::AudioProcessorValueTreeState& apvts,
                      const void* data,
                      int sizeInBytes,
                      dsp::Parameters* outParams,
                      PresetMetadata* outMeta)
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

    if (version != 1 && version != kStateSchemaVersion)
        return false;

    const auto incoming = juce::ValueTree::fromXml(*xml);
    if (!incoming.isValid() || incoming.getType() != apvts.state.getType())
        return false;

    dsp::Parameters parsed{};
    PresetMetadata meta{};

    if (!tryReadRequiredFloatInRange(incoming, dsp::kInputTrimParamId,
                                     dsp::kMinGainDb, dsp::kMaxGainDb,
                                     parsed.input.inputTrimDb))
        return false;

    if (!tryReadRequiredBool(incoming, dsp::kBypassParamId, parsed.instance.bypass))
        return false;

    if (version == 1)
    {
        // Strict v1 migration: keep v1 trim/output/bypass verbatim, initialize new modules neutrally.
        if (!tryReadRequiredFloatInRange(incoming, dsp::kOutputParamId,
                                         dsp::kMinGainDb, dsp::kMaxGainDb,
                                         parsed.global.outputDb))
            return false;
        parsed.tone = dsp::ToneParameters{};
        parsed.global.globalEqEnabled = false;
        parsed.global.globalLowCutHz = dsp::kDefaultGlobalLowCutHz;
        parsed.global.globalLowFreqHz = dsp::kDefaultGlobalLowFreqHz;
        parsed.global.globalLowDb = dsp::kDefaultEqDb;
        parsed.global.globalHighFreqHz = dsp::kDefaultGlobalHighFreqHz;
        parsed.global.globalHighDb = dsp::kDefaultEqDb;
        meta = PresetMetadata{"init", "Init", true};
    }
    else
    {
        if (!readToneParametersStrict(incoming, parsed.tone))
            return false;
        if (!readGlobalParametersStrict(incoming, parsed.global))
            return false;

        meta.id = incoming.getProperty(kPresetIdProperty, "init").toString().trim();
        meta.name = incoming.getProperty(kPresetNameProperty, "Init").toString().trim();
        meta.isFactory = static_cast<bool>(incoming.getProperty(kPresetIsFactoryProperty, true));
        if (meta.id.isEmpty())
            meta.id = "init";
        if (meta.name.isEmpty())
            meta.name = "Init";
    }

    auto validated = apvts.copyState();
    validated.setProperty(kSchemaVersionProperty, kStateSchemaVersion, nullptr);
    validated.setProperty(kPresetIdProperty, meta.id, nullptr);
    validated.setProperty(kPresetNameProperty, meta.name, nullptr);
    validated.setProperty(kPresetIsFactoryProperty, meta.isFactory, nullptr);

    setParamValue(validated, juce::Identifier(dsp::kInputTrimParamId), static_cast<double>(parsed.input.inputTrimDb));
    writeToneParametersToValueTree(validated, parsed.tone);
    writeGlobalParametersToValueTree(validated, parsed.global);
    setParamValue(validated, juce::Identifier(dsp::kBypassParamId), parsed.instance.bypass ? 1.0 : 0.0);

    apvts.replaceState(validated);

    if (outParams != nullptr)
        *outParams = parsed;
    if (outMeta != nullptr)
        *outMeta = meta;

    return true;
}

juce::String serializeTonePresetXml(const dsp::ToneParameters& tone, const juce::String& name)
{
    juce::ValueTree tree(kTonePresetRootTag);
    tree.setProperty(kSchemaVersionProperty, kTonePresetSchemaVersion, nullptr);
    tree.setProperty("name", name.trim().isEmpty() ? juce::String("User Tone") : name.trim(), nullptr);
    writeToneParametersToValueTree(tree, dsp::sanitizeToneParameters(tone));

    if (const auto xml = tree.createXml())
        return xml->toString();
    return {};
}

bool deserializeTonePresetXml(const juce::String& xmlText,
                              dsp::ToneParameters& outTone,
                              juce::String& outName)
{
    if (xmlText.trim().isEmpty())
        return false;

    const auto xml = juce::XmlDocument::parse(xmlText);
    if (xml == nullptr || !xml->hasTagName(kTonePresetRootTag))
        return false;

    if (!xml->hasAttribute(kSchemaVersionProperty))
        return false;

    int version = 0;
    if (!tryParseStrictInt(xml->getStringAttribute(kSchemaVersionProperty), version))
        return false;

    if (version != kTonePresetSchemaVersion)
        return false;

    const auto incoming = juce::ValueTree::fromXml(*xml);
    if (!incoming.isValid() || !incoming.hasType(kTonePresetRootTag))
        return false;

    // Validate strictly ONLY ToneParameters; any input/output/global/bypass tags are ignored.
    dsp::ToneParameters parsed{};
    if (!readToneParametersStrict(incoming, parsed))
        return false;

    outTone = parsed;
    const juce::String rawName = incoming.getProperty("name", "User Tone").toString().trim();
    outName = rawName.isEmpty() ? juce::String("User Tone") : rawName;
    return true;
}

} // namespace subtria::plugin
