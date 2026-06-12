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

#ifndef PROCESSORPLUGIN_H_DEFINED
#define PROCESSORPLUGIN_H_DEFINED

#include <ProcessorHeaders.h>

#include <atomic>
#include <vector>

class ProcessorPlugin : public GenericProcessor
{
public:
    enum class ReferenceMechanism
    {
        Median = 0,
        Mean
    };

    struct Settings
    {
        String probeFile;
        int nearestNeighborCount = 8;
        float annulusInnerRadius = 0.0f;
        float annulusOuterRadius = 0.0f;
        ReferenceMechanism mechanism = ReferenceMechanism::Median;
        String impedanceXmlFile;
        float impedanceThreshold = 1000000.0f;
    };

    /** The class constructor, used to initialize any members. */
    ProcessorPlugin();

    /** The class destructor, used to deallocate memory */
    ~ProcessorPlugin();

    /** If the processor has a custom editor, this method must be defined to instantiate it. */
    AudioProcessorEditor* createEditor() override;

    /** All plugin parameter objects must be created inside this method */
    void registerParameters() override;

    /** Called every time the settings of an upstream plugin are changed. */
    void updateSettings() override;

    /** Defines the functionality of the processor. */
    void process (AudioBuffer<float>& buffer) override;

    /** Handles events received by the processor. */
    void handleTTLEvent (TTLEventPtr event) override;

    /** Handles spikes received by the processor. */
    void handleSpike (SpikePtr spike) override;

    /** Handles broadcast messages sent during acquisition. */
    void handleBroadcastMessage (const String& message, const int64 messageTimeMilliseconds) override;

    /** Saving custom settings to XML. */
    void saveCustomParametersToXml (XmlElement* parentElement) override;

    /** Load custom settings from XML. */
    void loadCustomParametersFromXml (XmlElement* parentElement) override;

    Settings getSettingsCopy() const;
    void setProbeFile (const String& path);
    void setNearestNeighborCount (int count);
    void setAnnulusRadii (float innerRadius, float outerRadius);
    void setReferenceMechanism (ReferenceMechanism mechanism);
    void setImpedanceXmlFile (const String& path);
    void setImpedanceThreshold (float thresholdOhms);

    String getStatusMessage() const;

private:
    struct ChannelPosition
    {
        float x = 0.0f;
        float y = 0.0f;
    };

    struct ImpedanceEntry
    {
        int channelIndex = -1;
        String channelName;
        float magnitudeOhms = 0.0f;
    };

    mutable CriticalSection settingsLock;
    Settings settings;
    String statusMessage;

    CriticalSection referenceLock;
    std::vector<ChannelPosition> channelPositions;
    std::vector<bool> highImpedanceChannels;
    std::vector<std::vector<int>> referenceChannels;
    int preparedChannelCount = 0;
    Settings preparedSettings;

    std::vector<float> originalSamples;
    std::vector<std::vector<float>> referenceScratch;

    std::atomic<bool> settingsChanged { true };

    void markSettingsChanged (const String& message);
    void prepareReferencesIfNeeded (int numChannels);
    void prepareReferences (int numChannels, const Settings& newSettings);

    std::vector<ChannelPosition> loadProbeGeometry (const String& probeFile, int numChannels, String& errorMessage) const;
    void applyDefaultGeometry (std::vector<ChannelPosition>& positions, int numChannels) const;
    bool readProbePositionsFromVar (const var& probeObject, std::vector<ChannelPosition>& positions, int numChannels, String& errorMessage) const;
    static const var* getPropertyIfPresent (const DynamicObject* object, const Identifier& propertyName);

    std::vector<bool> loadHighImpedanceChannels (const String& impedanceXmlFile,
                                                 float thresholdOhms,
                                                 int numChannels,
                                                 String& errorMessage) const;
    void collectImpedanceEntries (const XmlElement& element, std::vector<ImpedanceEntry>& entries) const;
    ImpedanceEntry parseImpedanceElement (const XmlElement& element) const;
    static float parseImpedanceValue (const String& text);
    static int parseTrailingChannelIndex (const String& text);

    void buildReferenceChannels (const Settings& newSettings);
    float calculateReferenceForSample (int sampleIndex, int channelIndex, int numSamples, std::vector<float>& scratch) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProcessorPlugin);
};

#endif
