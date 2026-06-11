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

#include "ProcessorPluginEditor.h"

ProcessorPluginEditor::ProcessorPluginEditor (GenericProcessor* parentNode)
    : GenericEditor (parentNode), processor (dynamic_cast<ProcessorPlugin*> (parentNode))
{
    desiredWidth = 420;

    configureLabel (titleLabel, "Local Reference");
    titleLabel.setFont (Font (16.0f, Font::bold));

    configureLabel (probeLabel, "Probe");
    configureLabel (neighborLabel, "Neighbors");
    configureLabel (innerRadiusLabel, "Inner radius");
    configureLabel (outerRadiusLabel, "Outer radius");
    configureLabel (mechanismLabel, "Mechanism");
    configureLabel (impedanceLabel, "Impedance XML");
    configureLabel (thresholdLabel, "Threshold (ohm)");
    configureLabel (statusLabel, {});
    statusLabel.setJustificationType (Justification::centredLeft);

    configureTextEditor (probeFileEditor, {});
    configureTextEditor (neighborEditor, "8");
    configureTextEditor (innerRadiusEditor, "0");
    configureTextEditor (outerRadiusEditor, "0");
    configureTextEditor (impedanceFileEditor, {});
    configureTextEditor (thresholdEditor, "1000000");

    mechanismComboBox.addItem ("Median", 1);
    mechanismComboBox.addItem ("Mean", 2);
    mechanismComboBox.setSelectedId (1, dontSendNotification);
    mechanismComboBox.addListener (this);
    addAndMakeVisible (mechanismComboBox);

    probeBrowseButton.addListener (this);
    impedanceBrowseButton.addListener (this);
    applyButton.addListener (this);
    addAndMakeVisible (probeBrowseButton);
    addAndMakeVisible (impedanceBrowseButton);
    addAndMakeVisible (applyButton);

    syncFromProcessor();
    startTimer (1000);
}

ProcessorPluginEditor::~ProcessorPluginEditor()
{
    stopTimer();
    probeBrowseButton.removeListener (this);
    impedanceBrowseButton.removeListener (this);
    applyButton.removeListener (this);
    mechanismComboBox.removeListener (this);
}

void ProcessorPluginEditor::resized()
{
    auto bounds = getLocalBounds().reduced (8);
    titleLabel.setBounds (bounds.removeFromTop (22));
    bounds.removeFromTop (4);

    const int rowHeight = 22;
    const int labelWidth = 92;
    const int browseWidth = 28;

    auto placeTextRow = [&] (Label& label, TextEditor& editor, TextButton* browseButton = nullptr)
    {
        auto row = bounds.removeFromTop (rowHeight);
        label.setBounds (row.removeFromLeft (labelWidth));
        if (browseButton != nullptr)
        {
            browseButton->setBounds (row.removeFromRight (browseWidth).reduced (2, 0));
            row.removeFromRight (3);
        }
        editor.setBounds (row);
        bounds.removeFromTop (4);
    };

    placeTextRow (probeLabel, probeFileEditor, &probeBrowseButton);
    placeTextRow (neighborLabel, neighborEditor);
    placeTextRow (innerRadiusLabel, innerRadiusEditor);
    placeTextRow (outerRadiusLabel, outerRadiusEditor);

    auto mechanismRow = bounds.removeFromTop (rowHeight);
    mechanismLabel.setBounds (mechanismRow.removeFromLeft (labelWidth));
    mechanismComboBox.setBounds (mechanismRow);
    bounds.removeFromTop (4);

    placeTextRow (impedanceLabel, impedanceFileEditor, &impedanceBrowseButton);
    placeTextRow (thresholdLabel, thresholdEditor);

    auto applyRow = bounds.removeFromTop (24);
    applyButton.setBounds (applyRow.removeFromRight (72));
    statusLabel.setBounds (bounds.removeFromTop (44));
}

void ProcessorPluginEditor::buttonClicked (Button* button)
{
    if (button == &probeBrowseButton)
        browseForFile (probeFileEditor, "Select probeinterface probe JSON", "*.json");
    else if (button == &impedanceBrowseButton)
        browseForFile (impedanceFileEditor, "Select Open Ephys impedance XML", "*.xml");
    else if (button == &applyButton)
        applyEditorSettings();
}

void ProcessorPluginEditor::textEditorReturnKeyPressed (TextEditor& editor)
{
    applyEditorSettings (&editor);
}

void ProcessorPluginEditor::textEditorFocusLost (TextEditor& editor)
{
    applyEditorSettings (&editor);
}

void ProcessorPluginEditor::comboBoxChanged (ComboBox* comboBoxThatHasChanged)
{
    if (comboBoxThatHasChanged == &mechanismComboBox)
        applyEditorSettings();
}

void ProcessorPluginEditor::timerCallback()
{
    if (processor != nullptr)
        statusLabel.setText (processor->getStatusMessage(), dontSendNotification);
}

void ProcessorPluginEditor::configureLabel (Label& label, const String& text)
{
    label.setText (text, dontSendNotification);
    label.setColour (Label::textColourId, Colours::white);
    addAndMakeVisible (label);
}

void ProcessorPluginEditor::configureTextEditor (TextEditor& editor, const String& text)
{
    editor.setText (text, dontSendNotification);
    editor.addListener (this);
    addAndMakeVisible (editor);
}

void ProcessorPluginEditor::syncFromProcessor()
{
    if (processor == nullptr)
        return;

    const auto settings = processor->getSettingsCopy();
    probeFileEditor.setText (settings.probeFile, dontSendNotification);
    neighborEditor.setText (String (settings.nearestNeighborCount), dontSendNotification);
    innerRadiusEditor.setText (String (settings.annulusInnerRadius), dontSendNotification);
    outerRadiusEditor.setText (String (settings.annulusOuterRadius), dontSendNotification);
    mechanismComboBox.setSelectedId (settings.mechanism == ProcessorPlugin::ReferenceMechanism::Mean ? 2 : 1, dontSendNotification);
    impedanceFileEditor.setText (settings.impedanceXmlFile, dontSendNotification);
    thresholdEditor.setText (String (settings.impedanceThreshold, 0), dontSendNotification);
    statusLabel.setText (processor->getStatusMessage(), dontSendNotification);
}

void ProcessorPluginEditor::applyEditorSettings()
{
    applyEditorSettings (nullptr);
}

void ProcessorPluginEditor::applyEditorSettings (TextEditor* changedEditor)
{
    if (processor == nullptr)
        return;

    if (changedEditor == nullptr || changedEditor == &probeFileEditor)
        processor->setProbeFile (probeFileEditor.getText());

    if (changedEditor == nullptr || changedEditor == &neighborEditor)
        processor->setNearestNeighborCount (neighborEditor.getText().getIntValue());

    if (changedEditor == nullptr || changedEditor == &innerRadiusEditor || changedEditor == &outerRadiusEditor)
        processor->setAnnulusRadii (innerRadiusEditor.getText().getFloatValue(), outerRadiusEditor.getText().getFloatValue());

    if (changedEditor == nullptr)
    {
        processor->setReferenceMechanism (mechanismComboBox.getSelectedId() == 2 ? ProcessorPlugin::ReferenceMechanism::Mean
                                                                                 : ProcessorPlugin::ReferenceMechanism::Median);
    }

    if (changedEditor == nullptr || changedEditor == &impedanceFileEditor)
        processor->setImpedanceXmlFile (impedanceFileEditor.getText());

    if (changedEditor == nullptr || changedEditor == &thresholdEditor)
        processor->setImpedanceThreshold (thresholdEditor.getText().getFloatValue());
}

void ProcessorPluginEditor::browseForFile (TextEditor& targetEditor, const String& chooserTitle, const String& wildcard)
{
    FileChooser chooser (chooserTitle, File(), wildcard);
    if (chooser.browseForFileToOpen())
    {
        targetEditor.setText (chooser.getResult().getFullPathName(), dontSendNotification);
        applyEditorSettings();
    }
}
