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

#ifndef PROCESSORPLUGINEDITOR_H_DEFINED
#define PROCESSORPLUGINEDITOR_H_DEFINED

#include <EditorHeaders.h>

#include "ProcessorPlugin.h"

class ProcessorPluginEditor : public GenericEditor,
                              public Button::Listener,
                              public TextEditor::Listener,
                              public ComboBox::Listener,
                              public Timer
{
public:
    /** Constructor */
    ProcessorPluginEditor (GenericProcessor* parentNode);

    /** Destructor */
    ~ProcessorPluginEditor() override;

    void resized() override;
    void buttonClicked (Button* button) override;
    void textEditorReturnKeyPressed (TextEditor& editor) override;
    void textEditorFocusLost (TextEditor& editor) override;
    void comboBoxChanged (ComboBox* comboBoxThatHasChanged) override;
    void timerCallback() override;

private:
    ProcessorPlugin* processor = nullptr;

    Label titleLabel;
    Label statusLabel;
    Label probeLabel;
    Label neighborLabel;
    Label innerRadiusLabel;
    Label outerRadiusLabel;
    Label mechanismLabel;
    Label impedanceLabel;
    Label thresholdLabel;

    TextEditor probeFileEditor;
    TextButton probeBrowseButton { "..." };
    TextEditor neighborEditor;
    TextEditor innerRadiusEditor;
    TextEditor outerRadiusEditor;
    ComboBox mechanismComboBox;
    TextEditor impedanceFileEditor;
    TextButton impedanceBrowseButton { "..." };
    TextEditor thresholdEditor;
    TextButton applyButton { "Apply" };

    void configureLabel (Label& label, const String& text);
    void configureTextEditor (TextEditor& editor, const String& text);
    void syncFromProcessor();
    void applyEditorSettings();
    void applyEditorSettings (TextEditor* changedEditor);
    void browseForFile (TextEditor& targetEditor, const String& chooserTitle, const String& wildcard);

    /** Generates an assertion if this class leaks */
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProcessorPluginEditor);
};

#endif // PROCESSORPLUGINEDITOR_H_DEFINED
