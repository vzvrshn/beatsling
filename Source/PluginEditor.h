#pragma once
#include "PluginProcessor.h"
#include "DownloadLocation.h"

class BeatSlingAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit BeatSlingAudioProcessorEditor(BeatSlingAudioProcessor&,
        std::function<juce::String()> readClipboard = juce::SystemClipboard::getTextFromClipboard);
    ~BeatSlingAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    struct Style : juce::LookAndFeel_V4 {
        void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
        void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
        void drawTextEditorOutline(juce::Graphics&, int, int, juce::TextEditor&) override;
        juce::Font getTextButtonFont(juce::TextButton&, int height) override;
    } style;
    struct DragButton : juce::TextButton {
        std::function<juce::File()> file;
        DragButton() : juce::TextButton("Drag MP3 to track") {}
        void mouseDrag(const juce::MouseEvent& event) override {
            if (isEnabled() && event.getDistanceFromDragStart() > 6 && file) {
                auto f = file();
                if (f.existsAsFile())
                    juce::DragAndDropContainer::performExternalDragDropOfFiles({ f.getFullPathName() }, false, this);
            }
        }
    } drag;
    void timerCallback() override;
    void refreshActions();
    void pasteLink(const juce::String&);
    void chooseDownloadFolder();
    void refreshDownloadFolderHint();
    BeatSlingAudioProcessor& beatProcessor;
    beatsling::JobSnapshot state;
    juce::TextEditor url;
    juce::Label status, detail, title, tempoReadout, keyReadout, destination;
    juce::TextButton paste{"Paste"}, download{"Download MP3"}, cancel{"Cancel"}, play{"Preview"}, stop{"Stop"},
        folder{"Open folder"}, saveTo{juce::String::fromUTF8(u8"Save to…")}, half{juce::String::fromUTF8("÷2")}, twice{juce::String::fromUTF8("×2")};
    double progress = 0;
    juce::ProgressBar progressBar{progress};
    juce::String notice;
    bool editedSinceAttempt = false, invalidClipboard = false;
    juce::File lastResult;
    beatsling::DownloadLocation downloadLocation;
    std::unique_ptr<juce::FileChooser> folderChooser;
    bool chooserOpen = false;
    int folderRefreshTicks = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BeatSlingAudioProcessorEditor)
};
