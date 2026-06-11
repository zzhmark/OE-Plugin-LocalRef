/*
------------------------------------------------------------------

This file is part of the Open Ephys GUI
Copyright (C) 2022 Open Ephys

------------------------------------------------------------------

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "ProcessorPlugin.h"

#include "ProcessorPluginEditor.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace
{
constexpr const char* localReferenceXmlTag = "LOCAL_REFERENCE";

bool isFinitePositive (float value)
{
    return std::isfinite (value) && value > 0.0f;
}

String mechanismToString (ProcessorPlugin::ReferenceMechanism mechanism)
{
    return mechanism == ProcessorPlugin::ReferenceMechanism::Mean ? "mean" : "median";
}

ProcessorPlugin::ReferenceMechanism mechanismFromString (const String& value)
{
    return value.equalsIgnoreCase ("mean") ? ProcessorPlugin::ReferenceMechanism::Mean
                                           : ProcessorPlugin::ReferenceMechanism::Median;
}
} // namespace

ProcessorPlugin::ProcessorPlugin()
    : GenericProcessor ("Local Reference")
{
    statusMessage = "Using channel-index geometry until a probe file is selected.";
}

ProcessorPlugin::~ProcessorPlugin() = default;

AudioProcessorEditor* ProcessorPlugin::createEditor()
{
    editor = std::make_unique<ProcessorPluginEditor> (this);
    return editor.get();
}

void ProcessorPlugin::registerParameters()
{
    // The file paths and geometry controls are managed by the editor and saved as custom XML.
}

void ProcessorPlugin::updateSettings()
{
    settingsChanged = true;
}

void ProcessorPlugin::process (AudioBuffer<float>& buffer)
{
    checkForEvents (true);

    const int numChannels = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();

    if (numChannels <= 0 || numSamples <= 0)
        return;

    prepareReferencesIfNeeded (numChannels);

    const ScopedLock referenceScopedLock (referenceLock);
    if (referenceChannels.size() != static_cast<size_t> (numChannels))
        return;

    originalSamples.resize (static_cast<size_t> (numChannels) * static_cast<size_t> (numSamples));
    referenceScratch.resize (static_cast<size_t> (numChannels));

    for (int channel = 0; channel < numChannels; ++channel)
    {
        const float* source = buffer.getReadPointer (channel);
        std::copy (source, source + numSamples, originalSamples.begin() + static_cast<size_t> (channel) * static_cast<size_t> (numSamples));
    }

    for (int channel = 0; channel < numChannels; ++channel)
    {
        if (highImpedanceChannels[channel] || referenceChannels[channel].empty())
            continue;

        float* destination = buffer.getWritePointer (channel);

        for (int sample = 0; sample < numSamples; ++sample)
            destination[sample] -= calculateReferenceForSample (sample, channel, numSamples, referenceScratch[static_cast<size_t> (channel)]);
    }
}

void ProcessorPlugin::handleTTLEvent (TTLEventPtr event)
{
    ignoreUnused (event);
}

void ProcessorPlugin::handleSpike (SpikePtr spike)
{
    ignoreUnused (spike);
}

void ProcessorPlugin::handleBroadcastMessage (const String& msg, const int64 messageTimeMilliseconds)
{
    ignoreUnused (messageTimeMilliseconds);

    if (msg.containsIgnoreCase ("impedance") && msg.containsIgnoreCase (".xml"))
    {
        StringArray tokens;
        tokens.addTokens (msg, true);
        for (const auto& token : tokens)
        {
            const String candidate = token.unquoted().trimCharactersAtEnd (",;)");
            if (candidate.endsWithIgnoreCase (".xml") && File (candidate).existsAsFile())
            {
                setImpedanceXmlFile (candidate);
                break;
            }
        }
    }
}

void ProcessorPlugin::saveCustomParametersToXml (XmlElement* parentElement)
{
    if (parentElement == nullptr)
        return;

    Settings copy = getSettingsCopy();
    auto* element = parentElement->createNewChildElement (localReferenceXmlTag);
    element->setAttribute ("probeFile", copy.probeFile);
    element->setAttribute ("nearestNeighborCount", copy.nearestNeighborCount);
    element->setAttribute ("annulusInnerRadius", copy.annulusInnerRadius);
    element->setAttribute ("annulusOuterRadius", copy.annulusOuterRadius);
    element->setAttribute ("referenceMechanism", mechanismToString (copy.mechanism));
    element->setAttribute ("impedanceXmlFile", copy.impedanceXmlFile);
    element->setAttribute ("impedanceThreshold", copy.impedanceThreshold);
}

void ProcessorPlugin::loadCustomParametersFromXml (XmlElement* parentElement)
{
    if (parentElement == nullptr)
        return;

    if (auto* element = parentElement->getChildByName (localReferenceXmlTag))
    {
        const ScopedLock scopedLock (settingsLock);
        settings.probeFile = element->getStringAttribute ("probeFile", settings.probeFile);
        settings.nearestNeighborCount = jmax (0, element->getIntAttribute ("nearestNeighborCount", settings.nearestNeighborCount));
        settings.annulusInnerRadius = jmax (0.0, element->getDoubleAttribute ("annulusInnerRadius", settings.annulusInnerRadius));
        settings.annulusOuterRadius = jmax (0.0, element->getDoubleAttribute ("annulusOuterRadius", settings.annulusOuterRadius));
        settings.mechanism = mechanismFromString (element->getStringAttribute ("referenceMechanism", mechanismToString (settings.mechanism)));
        settings.impedanceXmlFile = element->getStringAttribute ("impedanceXmlFile", settings.impedanceXmlFile);
        settings.impedanceThreshold = jmax (0.0, element->getDoubleAttribute ("impedanceThreshold", settings.impedanceThreshold));
        settingsChanged = true;
    }
}

ProcessorPlugin::Settings ProcessorPlugin::getSettingsCopy() const
{
    const ScopedLock scopedLock (settingsLock);
    return settings;
}

void ProcessorPlugin::setProbeFile (const String& path)
{
    {
        const ScopedLock scopedLock (settingsLock);
        settings.probeFile = path.trim();
    }
    markSettingsChanged ("Probe geometry changed.");
}

void ProcessorPlugin::setNearestNeighborCount (int count)
{
    {
        const ScopedLock scopedLock (settingsLock);
        settings.nearestNeighborCount = jmax (0, count);
    }
    markSettingsChanged ("Nearest-neighbor count changed.");
}

void ProcessorPlugin::setAnnulusRadii (float innerRadius, float outerRadius)
{
    {
        const ScopedLock scopedLock (settingsLock);
        settings.annulusInnerRadius = jmax (0.0f, innerRadius);
        settings.annulusOuterRadius = jmax (0.0f, outerRadius);
    }
    markSettingsChanged ("Annulus radii changed.");
}

void ProcessorPlugin::setReferenceMechanism (ReferenceMechanism mechanism)
{
    {
        const ScopedLock scopedLock (settingsLock);
        settings.mechanism = mechanism;
    }
    markSettingsChanged ("Reference mechanism changed.");
}

void ProcessorPlugin::setImpedanceXmlFile (const String& path)
{
    {
        const ScopedLock scopedLock (settingsLock);
        settings.impedanceXmlFile = path.trim();
    }
    markSettingsChanged ("Impedance file changed.");
}

void ProcessorPlugin::setImpedanceThreshold (float thresholdOhms)
{
    {
        const ScopedLock scopedLock (settingsLock);
        settings.impedanceThreshold = jmax (0.0f, thresholdOhms);
    }
    markSettingsChanged ("Impedance threshold changed.");
}

String ProcessorPlugin::getStatusMessage() const
{
    const ScopedLock scopedLock (settingsLock);
    return statusMessage;
}

void ProcessorPlugin::markSettingsChanged (const String& message)
{
    {
        const ScopedLock scopedLock (settingsLock);
        statusMessage = message;
    }
    settingsChanged = true;
}

void ProcessorPlugin::prepareReferencesIfNeeded (int numChannels)
{
    const Settings settingsSnapshot = getSettingsCopy();

    if (! settingsChanged && preparedChannelCount == numChannels
        && settingsSnapshot.probeFile == preparedSettings.probeFile
        && settingsSnapshot.nearestNeighborCount == preparedSettings.nearestNeighborCount
        && settingsSnapshot.annulusInnerRadius == preparedSettings.annulusInnerRadius
        && settingsSnapshot.annulusOuterRadius == preparedSettings.annulusOuterRadius
        && settingsSnapshot.mechanism == preparedSettings.mechanism
        && settingsSnapshot.impedanceXmlFile == preparedSettings.impedanceXmlFile
        && settingsSnapshot.impedanceThreshold == preparedSettings.impedanceThreshold)
    {
        return;
    }

    prepareReferences (numChannels, settingsSnapshot);
}

void ProcessorPlugin::prepareReferences (int numChannels, const Settings& newSettings)
{
    String geometryMessage;
    String impedanceMessage;

    auto newPositions = loadProbeGeometry (newSettings.probeFile, numChannels, geometryMessage);
    auto newHighImpedanceChannels = loadHighImpedanceChannels (newSettings.impedanceXmlFile,
                                                               newSettings.impedanceThreshold,
                                                               numChannels,
                                                               impedanceMessage);

    const ScopedLock referenceScopedLock (referenceLock);
    channelPositions = std::move (newPositions);
    highImpedanceChannels = std::move (newHighImpedanceChannels);
    preparedSettings = newSettings;
    preparedChannelCount = numChannels;
    buildReferenceChannels (newSettings);
    settingsChanged = false;

    int skippedChannels = 0;
    for (bool skipped : highImpedanceChannels)
        skippedChannels += skipped ? 1 : 0;

    const ScopedLock settingsScopedLock (settingsLock);
    statusMessage = "Prepared " + String (numChannels) + " channels; skipped " + String (skippedChannels)
                    + " high-impedance channels. " + geometryMessage + " " + impedanceMessage;
}

std::vector<ProcessorPlugin::ChannelPosition> ProcessorPlugin::loadProbeGeometry (const String& probeFile,
                                                                                  int numChannels,
                                                                                  String& errorMessage) const
{
    std::vector<ChannelPosition> positions (static_cast<size_t> (numChannels));
    applyDefaultGeometry (positions, numChannels);

    if (probeFile.trim().isEmpty())
    {
        errorMessage = "No probe file: using channel-index positions.";
        return positions;
    }

    const File file (probeFile);
    if (! file.existsAsFile())
    {
        errorMessage = "Probe file not found: using channel-index positions.";
        return positions;
    }

    const String json = file.loadFileAsString();
    const var parsed = JSON::parse (json);
    if (parsed.isVoid())
    {
        errorMessage = "Could not parse probe file: using channel-index positions.";
        return positions;
    }

    if (readProbePositionsFromVar (parsed, positions, errorMessage))
    {
        if (positions.size() < static_cast<size_t> (numChannels))
        {
            const size_t oldSize = positions.size();
            positions.resize (static_cast<size_t> (numChannels));
            for (int channel = static_cast<int> (oldSize); channel < numChannels; ++channel)
                positions[static_cast<size_t> (channel)] = { static_cast<float> (channel), 0.0f };
        }
        errorMessage = "Loaded probe geometry from " + file.getFileName() + ".";
        return positions;
    }

    applyDefaultGeometry (positions, numChannels);
    if (errorMessage.isEmpty())
        errorMessage = "Probe file did not contain contact_positions: using channel-index positions.";
    return positions;
}

void ProcessorPlugin::applyDefaultGeometry (std::vector<ChannelPosition>& positions, int numChannels) const
{
    positions.resize (static_cast<size_t> (numChannels));
    for (int channel = 0; channel < numChannels; ++channel)
        positions[static_cast<size_t> (channel)] = { static_cast<float> (channel), 0.0f };
}

bool ProcessorPlugin::readProbePositionsFromVar (const var& probeObject,
                                                 std::vector<ChannelPosition>& positions,
                                                 String& errorMessage) const
{
    if (auto* object = probeObject.getDynamicObject())
    {
        if (const var* probes = getPropertyIfPresent (object, Identifier ("probes")))
        {
            if (auto* probeArray = probes->getArray(); probeArray != nullptr && ! probeArray->isEmpty())
                return readProbePositionsFromVar (probeArray->getReference (0), positions, errorMessage);
        }

        const var* contactPositions = getPropertyIfPresent (object, Identifier ("contact_positions"));
        if (contactPositions == nullptr)
            contactPositions = getPropertyIfPresent (object, Identifier ("contactPositions"));

        if (contactPositions == nullptr)
            return false;

        auto* contactArray = contactPositions->getArray();
        if (contactArray == nullptr)
        {
            errorMessage = "Probe contact_positions must be an array.";
            return false;
        }

        std::vector<int> deviceChannelIndices;
        if (const var* channelIndices = getPropertyIfPresent (object, Identifier ("device_channel_indices")))
        {
            if (auto* channelArray = channelIndices->getArray())
            {
                for (const auto& channelValue : *channelArray)
                    deviceChannelIndices.push_back (static_cast<int> (channelValue));
            }
        }

        if (deviceChannelIndices.empty())
        {
            deviceChannelIndices.resize (static_cast<size_t> (contactArray->size()));
            std::iota (deviceChannelIndices.begin(), deviceChannelIndices.end(), 0);
        }

        for (int contact = 0; contact < contactArray->size(); ++contact)
        {
            auto* xy = contactArray->getReference (contact).getArray();
            if (xy == nullptr || xy->size() < 2)
                continue;

            const int channel = contact < static_cast<int> (deviceChannelIndices.size()) ? deviceChannelIndices[static_cast<size_t> (contact)] : contact;
            if (channel < 0)
                continue;

            if (channel >= static_cast<int> (positions.size()))
                positions.resize (static_cast<size_t> (channel + 1));

            positions[static_cast<size_t> (channel)] = { static_cast<float> (xy->getReference (0)),
                                                         static_cast<float> (xy->getReference (1)) };
        }

        return true;
    }

    return false;
}

const var* ProcessorPlugin::getPropertyIfPresent (const DynamicObject* object, const Identifier& propertyName)
{
    return object == nullptr ? nullptr : object->getProperties().getVarPointer (propertyName);
}

std::vector<bool> ProcessorPlugin::loadHighImpedanceChannels (const String& impedanceXmlFile,
                                                              float thresholdOhms,
                                                              int numChannels,
                                                              String& errorMessage) const
{
    std::vector<bool> highImpedance (static_cast<size_t> (numChannels), false);

    if (impedanceXmlFile.trim().isEmpty() || ! isFinitePositive (thresholdOhms))
    {
        errorMessage = "No impedance exclusion applied.";
        return highImpedance;
    }

    const File file (impedanceXmlFile);
    if (! file.existsAsFile())
    {
        errorMessage = "Impedance XML not found: no impedance exclusion applied.";
        return highImpedance;
    }

    std::unique_ptr<XmlElement> root (XmlDocument::parse (file));
    if (root == nullptr)
    {
        errorMessage = "Could not parse impedance XML: no impedance exclusion applied.";
        return highImpedance;
    }

    std::vector<ImpedanceEntry> entries;
    collectImpedanceEntries (*root, entries);

    int excluded = 0;
    for (const auto& entry : entries)
    {
        int channelIndex = entry.channelIndex;
        if (channelIndex < 0)
            channelIndex = parseTrailingChannelIndex (entry.channelName);

        if (channelIndex >= 0 && channelIndex < numChannels && entry.magnitudeOhms > thresholdOhms)
        {
            highImpedance[static_cast<size_t> (channelIndex)] = true;
            ++excluded;
        }
    }

    errorMessage = "Impedance XML excluded " + String (excluded) + " channels above " + String (thresholdOhms, 0) + " ohms.";
    return highImpedance;
}

void ProcessorPlugin::collectImpedanceEntries (const XmlElement& element, std::vector<ImpedanceEntry>& entries) const
{
    const auto entry = parseImpedanceElement (element);
    if (entry.magnitudeOhms > 0.0f && (entry.channelIndex >= 0 || entry.channelName.isNotEmpty()))
        entries.push_back (entry);

    forEachXmlChildElement (element, child)
        collectImpedanceEntries (*child, entries);
}

ProcessorPlugin::ImpedanceEntry ProcessorPlugin::parseImpedanceElement (const XmlElement& element) const
{
    ImpedanceEntry entry;

    for (int attribute = 0; attribute < element.getNumAttributes(); ++attribute)
    {
        const String name = element.getAttributeName (attribute).toLowerCase();
        const String value = element.getAttributeValue (attribute);

        if (name.contains ("channel") && name.contains ("index"))
            entry.channelIndex = value.getIntValue();
        else if (name == "number")
            entry.channelIndex = jmax (0, value.getIntValue() - 1);
        else if (name == "channel" || name == "name" || name.contains ("channelname"))
            entry.channelName = value;
        else if (name.contains ("impedance") || name.contains ("magnitude") || name == "mag" || name == "z")
            entry.magnitudeOhms = parseImpedanceValue (value);
    }

    const String tagName = element.getTagName().toLowerCase();
    if (tagName.contains ("channel"))
    {
        if (entry.channelName.isEmpty())
            entry.channelName = element.getStringAttribute ("name", {});

        forEachXmlChildElement (element, child)
        {
            const String childTag = child->getTagName().toLowerCase();
            const String childText = child->getAllSubText().trim();

            if (childTag == "number" && entry.channelIndex < 0)
                entry.channelIndex = jmax (0, childText.getIntValue() - 1);
            else if ((childTag.contains ("index") || childTag.contains ("channel_index")) && entry.channelIndex < 0)
                entry.channelIndex = childText.getIntValue();
            else if ((childTag == "name" || childTag.contains ("channel")) && entry.channelName.isEmpty())
                entry.channelName = childText;
            else if (childTag.contains ("impedance") || childTag.contains ("magnitude") || childTag == "mag" || childTag == "z")
                entry.magnitudeOhms = parseImpedanceValue (childText);
        }
    }

    if (entry.channelName.isEmpty() && tagName.contains ("channel"))
        entry.channelName = element.getStringAttribute ("name", {});

    if (entry.magnitudeOhms <= 0.0f && (tagName.contains ("impedance") || tagName == "z" || tagName == "magnitude"))
        entry.magnitudeOhms = parseImpedanceValue (element.getAllSubText());

    return entry;
}

float ProcessorPlugin::parseImpedanceValue (const String& text)
{
    String cleaned = text.trim().toLowerCase();
    const bool kiloOhms = cleaned.contains ("kohm") || cleaned.contains ("kω") || cleaned.contains ("kilo");
    const bool megaOhms = cleaned.contains ("mohm") || cleaned.contains ("mω") || cleaned.contains ("mega");

    cleaned = cleaned.retainCharacters ("0123456789.+-eE");
    float value = cleaned.getFloatValue();
    if (megaOhms)
        value *= 1000000.0f;
    else if (kiloOhms)
        value *= 1000.0f;

    return value;
}

int ProcessorPlugin::parseTrailingChannelIndex (const String& text)
{
    const String trimmed = text.trim();
    int end = trimmed.length() - 1;
    while (end >= 0 && ! CharacterFunctions::isDigit (trimmed[end]))
        --end;
    if (end < 0)
        return -1;

    int start = end;
    while (start >= 0 && CharacterFunctions::isDigit (trimmed[start]))
        --start;

    return trimmed.substring (start + 1, end + 1).getIntValue();
}

void ProcessorPlugin::buildReferenceChannels (const Settings& newSettings)
{
    const int numChannels = static_cast<int> (channelPositions.size());
    referenceChannels.assign (static_cast<size_t> (numChannels), {});

    const bool useAnnulus = newSettings.annulusOuterRadius > 0.0f
                            && newSettings.annulusOuterRadius >= newSettings.annulusInnerRadius;

    for (int channel = 0; channel < numChannels; ++channel)
    {
        if (highImpedanceChannels[static_cast<size_t> (channel)])
            continue;

        std::vector<std::pair<float, int>> candidates;
        candidates.reserve (static_cast<size_t> (numChannels));

        const auto& position = channelPositions[static_cast<size_t> (channel)];
        for (int other = 0; other < numChannels; ++other)
        {
            if (other == channel || highImpedanceChannels[static_cast<size_t> (other)])
                continue;

            const auto& otherPosition = channelPositions[static_cast<size_t> (other)];
            const float dx = position.x - otherPosition.x;
            const float dy = position.y - otherPosition.y;
            const float distance = std::sqrt (dx * dx + dy * dy);

            if (useAnnulus && (distance < newSettings.annulusInnerRadius || distance > newSettings.annulusOuterRadius))
                continue;

            candidates.emplace_back (distance, other);
        }

        std::sort (candidates.begin(), candidates.end(), [] (const auto& left, const auto& right)
                   {
            if (left.first == right.first)
                return left.second < right.second;
            return left.first < right.first; });

        const int channelsToKeep = newSettings.nearestNeighborCount > 0
                                       ? jmin (newSettings.nearestNeighborCount, static_cast<int> (candidates.size()))
                                       : static_cast<int> (candidates.size());

        auto& references = referenceChannels[static_cast<size_t> (channel)];
        references.reserve (static_cast<size_t> (channelsToKeep));
        for (int index = 0; index < channelsToKeep; ++index)
            references.push_back (candidates[static_cast<size_t> (index)].second);
    }
}

float ProcessorPlugin::calculateReferenceForSample (int sampleIndex, int channelIndex, int numSamples, std::vector<float>& scratch) const
{
    const auto& references = referenceChannels[static_cast<size_t> (channelIndex)];

    if (preparedSettings.mechanism == ReferenceMechanism::Mean)
    {
        float sum = 0.0f;
        for (int referenceChannel : references)
            sum += originalSamples[static_cast<size_t> (referenceChannel) * static_cast<size_t> (numSamples) + static_cast<size_t> (sampleIndex)];

        return sum / static_cast<float> (references.size());
    }

    scratch.resize (references.size());
    for (size_t index = 0; index < references.size(); ++index)
    {
        scratch[index] = originalSamples[static_cast<size_t> (references[index]) * static_cast<size_t> (numSamples)
                                         + static_cast<size_t> (sampleIndex)];
    }

    const size_t middle = scratch.size() / 2;
    std::nth_element (scratch.begin(), scratch.begin() + static_cast<std::ptrdiff_t> (middle), scratch.end());
    float median = scratch[middle];

    if ((scratch.size() % 2) == 0)
    {
        const auto lower = std::max_element (scratch.begin(), scratch.begin() + static_cast<std::ptrdiff_t> (middle));
        median = (*lower + median) * 0.5f;
    }

    return median;
}
