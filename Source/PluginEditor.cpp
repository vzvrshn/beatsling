#include "PluginEditor.h"
#include "YouTubeUrl.h"
#include "StudioLayout.h"

namespace {
constexpr auto displayName = "BeatSling"; // Display only; the host and saved sessions keep their original identity.

// Fixed dark palette; do not query or follow a desktop/host theme.
const juce::Colour face{0xff191c20}, paper{0xff24272c}, rule{0xff383d44}, ink{0xfff3f5f7},
    inset{0xff131518}, footerFace{0xff17191c},
    muted{0xffacb5bf}, soft{0xff939eab}, cobalt{0xff9cbaff}, blueWash{0xff2b3a56},
    onCobalt{0xff121b2c}, error{0xfffa9d91};
const auto dash = juce::String::fromUTF8("—");

juce::Font uiFont(float height, bool bold = false) {
   #if JUCE_WINDOWS
    const auto family = juce::String("Segoe UI");
   #else
    const auto family = juce::Font::getDefaultSansSerifFontName();
   #endif
    return { family, height, bold ? juce::Font::bold : juce::Font::plain };
}

void labelText(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> r,
               float size, juce::Colour colour, bool bold = false,
               juce::Justification alignment = juce::Justification::centredLeft) {
    g.setColour(colour);
    g.setFont(uiFont(size, bold));
    g.drawText(text, r, alignment);
}

void configureLabel(juce::Label& l, float size, juce::Colour colour, bool bold = false) {
    l.setFont(uiFont(size, bold));
    l.setColour(juce::Label::textColourId, colour);
    l.setMinimumHorizontalScale(1.f);
    l.setBorderSize(juce::BorderSize<int>(0));
    l.setJustificationType(juce::Justification::centredLeft);
}
juce::String displayTitle(const beatsling::JobSnapshot& track) {
    if (track.title.isEmpty()) return "No beat yet";
    // Job::run appends " [<32 hex digits>]" to prevent file collisions. It isn't part of the song title.
    const auto& text = track.title;
    constexpr int suffixSize = 35;
    if (text.length() > suffixSize && text.endsWithChar(']')
        && text.getLastCharacters(suffixSize).startsWith(" [")
        && text.dropLastCharacters(1).getLastCharacters(32).containsOnly("0123456789abcdefABCDEF")
        && text == track.mp3.getFileNameWithoutExtension())
        return text.dropLastCharacters(suffixSize);
    return text;
}

void setAccent(juce::TextButton& button, bool primary) {
    const auto fill = primary ? cobalt : paper;
    if (button.findColour(juce::TextButton::buttonColourId) != fill) {
        button.setColour(juce::TextButton::buttonColourId, fill);
        button.setColour(juce::TextButton::textColourOffId, primary ? onCobalt : ink);
    }
}
}

juce::Font BeatSlingAudioProcessorEditor::Style::getTextButtonFont(juce::TextButton&, int height) {
    return uiFont(height <= 26 ? 12.f : 14.f, true);
}

void BeatSlingAudioProcessorEditor::Style::drawButtonBackground(juce::Graphics& g, juce::Button& b,
        const juce::Colour& colour, bool over, bool down) {
    const auto enabled = b.isEnabled();
    const auto primary = colour == cobalt;
    auto bounds = b.getLocalBounds().toFloat().reduced(.6f);
    auto fill = colour;
    if (!enabled) fill = face;
    else if (down) fill = primary ? cobalt.darker(.14f) : rule;
    else if (over) fill = primary ? cobalt.brighter(.12f) : blueWash;
    g.setColour(fill);
    g.fillRoundedRectangle(bounds, 5.f);
    if (!primary || !enabled) {
        g.setColour(rule);
        g.drawRoundedRectangle(bounds, 5.f, 1.f);
    }
    if (b.hasKeyboardFocus(false)) {
        g.setColour(primary ? juce::Colours::white : cobalt);
        g.drawRoundedRectangle(bounds.reduced(.35f), 5.f, 1.5f);
    }
}

void BeatSlingAudioProcessorEditor::Style::drawButtonText(juce::Graphics& g, juce::TextButton& button,
        bool, bool) {
    const auto& id = button.getComponentID();
    const auto font = getTextButtonFont(button, button.getHeight());
    g.setFont(font);
    g.setColour(button.isEnabled() ? button.findColour(juce::TextButton::textColourOffId) : soft);
    auto textArea = button.getLocalBounds().reduced(5, 0);
    if (id == "download" || id == "drag" || id == "save-to" || id == "preview") {
        const auto textWidth = juce::jmin(font.getStringWidth(button.getButtonText()), textArea.getWidth() - 20);
        textArea = textArea.withSizeKeepingCentre(textWidth + 20, textArea.getHeight());
        const auto glyph = textArea.removeFromLeft(20).toFloat();
        const auto x = glyph.getX() + 8.f, y = glyph.getCentreY();
        if (id == "download") {
            g.drawLine(x, y - 7.f, x, y + 2.f, 1.65f);
            g.drawLine(x - 4.5f, y - 2.f, x, y + 2.5f, 1.65f);
            g.drawLine(x + 4.5f, y - 2.f, x, y + 2.5f, 1.65f);
            g.drawLine(x - 6.f, y + 6.f, x + 6.f, y + 6.f, 1.65f);
        } else if (id == "save-to") {
            juce::Path mark;
            mark.startNewSubPath(x - 6.f, y + 4.f); mark.lineTo(x - 6.f, y - 5.f);
            mark.lineTo(x - 1.f, y - 5.f); mark.lineTo(x + 1.f, y - 3.f);
            mark.lineTo(x + 6.f, y - 3.f); mark.lineTo(x + 6.f, y + 4.f); mark.closeSubPath();
            g.strokePath(mark, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved));
        } else if (id == "preview") {
            juce::Path mark;
            mark.addTriangle(x - 4.f, y - 5.f, x + 5.f, y, x - 4.f, y + 5.f);
            g.strokePath(mark, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved));
        } else {
            for (float dx : { -2.5f, 2.5f })
                for (float dy : { -5.f, 0.f, 5.f })
                    g.fillEllipse(x + dx - 1.4f, y + dy - 1.4f, 2.8f, 2.8f);
        }
    }
    g.drawText(button.getButtonText(), textArea, juce::Justification::centred);
}

void BeatSlingAudioProcessorEditor::Style::drawTextEditorOutline(juce::Graphics& g,
        int width, int height, juce::TextEditor& editor) {
    const auto focused = editor.hasKeyboardFocus(true) && editor.isEnabled();
    g.setColour(focused ? cobalt : rule);
    g.drawRoundedRectangle(juce::Rectangle<float>(0.f, 0.f, float(width), float(height)).reduced(.6f),
                           5.f, focused ? 1.5f : 1.f);
}

BeatSlingAudioProcessorEditor::BeatSlingAudioProcessorEditor(BeatSlingAudioProcessor& p,
        std::function<juce::String()> readClipboard)
        : AudioProcessorEditor(p), beatProcessor(p) {
    setLookAndFeel(&style);
    state = beatProcessor.job.snapshot();
    lastResult = state.mp3;
    style.setColour(juce::TextButton::buttonColourId, paper);
    style.setColour(juce::TextButton::textColourOffId, ink);
    style.setColour(juce::TextButton::textColourOnId, ink);
    style.setColour(juce::PopupMenu::backgroundColourId, paper);
    style.setColour(juce::PopupMenu::textColourId, ink);
    style.setColour(juce::PopupMenu::highlightedBackgroundColourId, blueWash);
    style.setColour(juce::PopupMenu::highlightedTextColourId, ink);
    for (auto* c : std::initializer_list<juce::Component*>{ &url, &paste, &download, &cancel, &play, &stop, &folder, &saveTo,
                 &drag, &half, &twice, &status, &title, &detail, &progressBar, &tempoReadout, &keyReadout, &destination })
        addAndMakeVisible(c);
    int focusOrder = 1;
    url.setExplicitFocusOrder(focusOrder++);
    for (auto* b : std::initializer_list<juce::TextButton*>{ &paste, &download, &cancel, &drag, &play, &stop, &folder,
                                                            &half, &twice, &saveTo }) {
        b->setExplicitFocusOrder(focusOrder++);
        b->setWantsKeyboardFocus(true);
        b->setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }
    play.setComponentID("preview");
    paste.setTitle("Paste a YouTube link from the clipboard");
    paste.setComponentID("paste");
    cancel.setComponentID("cancel");
    folder.setComponentID("open-folder");
    download.setComponentID("download");
    download.setTitle("Download MP3 and analyse tempo and key");
    drag.setComponentID("drag");
    drag.setDescription("Drag the MP3 onto a track, or choose Open folder to find the file");
    drag.setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    saveTo.setComponentID("save-to");
    saveTo.setTitle("Choose download folder");
    refreshDownloadFolderHint();
    half.setTitle("Halve the tempo estimate");
    twice.setTitle("Double the tempo estimate");

    url.setFont(uiFont(15));
    url.setColour(juce::TextEditor::backgroundColourId, inset);
    url.setColour(juce::TextEditor::textColourId, ink);
    url.setColour(juce::CaretComponent::caretColourId, cobalt);
    url.setColour(juce::TextEditor::highlightColourId, blueWash);
    url.setColour(juce::TextEditor::highlightedTextColourId, ink);
    url.setIndents(12, 10);
    url.setMultiLine(false);
    url.setSelectAllWhenFocused(true);
    url.setInputRestrictions(2048);
    url.setTextToShowWhenEmpty("YouTube video link", soft);
    url.setText(state.url, false);
    url.setTitle("YouTube video URL");
    url.setDescription("Paste an HTTPS YouTube or youtu.be video link");

    // Clipboard access is strictly user-initiated. Never start a download on paste.
    paste.onClick = [this, readClipboard] { pasteLink(readClipboard()); };
    url.onTextChange = [this] {
        invalidClipboard = false;
        editedSinceAttempt = true;
        notice.clear();
        refreshActions();
    };
    download.onClick = [this] {
        invalidClipboard = editedSinceAttempt = false;
        notice.clear();
        beatProcessor.stopPreview();
        beatProcessor.job.start(url.getText(), downloadLocation.selection());
        refreshDownloadFolderHint();
        timerCallback();
    };
    url.onReturnKey = [this] { if (!beatProcessor.job.snapshot().busy) download.triggerClick(); };
    cancel.onClick = [this] { beatProcessor.job.cancel(); };
    play.onClick = [this] {
        notice = beatProcessor.playPreview() ? "" : "Cannot preview this file. Try downloading it again.";
        timerCallback();
    };
    stop.onClick = [this] { beatProcessor.stopPreview(); };
    folder.onClick = [this] { auto file = beatProcessor.job.snapshot().mp3; if (file.existsAsFile()) file.revealToUser(); };
    saveTo.onClick = [this] { chooseDownloadFolder(); };
    half.onClick = [this] { beatProcessor.bpmFactor = juce::jmax(.25, beatProcessor.bpmFactor.load() / 2); timerCallback(); };
    twice.onClick = [this] { beatProcessor.bpmFactor = juce::jmin(4., beatProcessor.bpmFactor.load() * 2); timerCallback(); };
    drag.file = [this] { return beatProcessor.job.snapshot().mp3; };
    drag.onClick = [this] {
        if (state.mp3.existsAsFile()) { notice = "Hold the grip and drag the MP3 onto a track."; timerCallback(); }
    };

    configureLabel(status, 14.f, muted);
    status.setJustificationType(juce::Justification::centredRight);
    configureLabel(title, 26.f, ink, true);
    configureLabel(detail, 14.f, muted);
    configureLabel(destination, 13.f, muted);
    destination.setJustificationType(juce::Justification::centredRight);
    destination.setComponentID("destination");
    destination.setTitle("Folder for new beats");
    configureLabel(tempoReadout, 16.f, ink, true);
    tempoReadout.setTitle("Estimated tempo in BPM");
    configureLabel(keyReadout, 16.f, ink, true);
    keyReadout.setTitle("Estimated musical key");

    progressBar.setPercentageDisplay(false);
    progressBar.setColour(juce::ProgressBar::backgroundColourId, rule);
    progressBar.setColour(juce::ProgressBar::foregroundColourId, cobalt);
    setSize(624, 346);
    timerCallback();
    startTimerHz(10);
}

BeatSlingAudioProcessorEditor::~BeatSlingAudioProcessorEditor() {
    stopTimer();
    folderChooser.reset();
    setLookAndFeel(nullptr);
}

void BeatSlingAudioProcessorEditor::refreshDownloadFolderHint() {
    const auto selected = downloadLocation.folder();
    const auto message = "Save new beats to: " + selected.getFullPathName();
    if (destination.getDescription() == message) return;
    const auto shortName = selected == beatsling::defaultOutputDirectory() ? juce::String("Documents / BeatSling / Beats")
                          : selected.getFileName();
    destination.setText(shortName.isEmpty() ? selected.getFullPathName() : shortName, juce::dontSendNotification);
    destination.setTooltip(message);
    destination.setDescription(message);
    saveTo.setTooltip(message);
    saveTo.setDescription(message);
}

void BeatSlingAudioProcessorEditor::chooseDownloadFolder() {
    if (chooserOpen) return;
    auto initial = downloadLocation.folder();
    if (!initial.isDirectory()) initial = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    // Keep the chooser alive until it is closed; the callback can outlive the DAW editor.
    folderChooser = std::make_unique<juce::FileChooser>("Choose where to save new beats", initial,
                                                       juce::String(), true, false, this);
    chooserOpen = true;
    saveTo.setEnabled(false);
    folderChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [safe = juce::Component::SafePointer<BeatSlingAudioProcessorEditor>(this)] (const juce::FileChooser& chooser) {
            if (safe == nullptr) return;
            safe->chooserOpen = false;
            safe->saveTo.setEnabled(true);
            const auto folder = chooser.getResult();
            if (folder == juce::File()) return;
            const auto result = safe->downloadLocation.choose(folder);
            safe->notice = result.wasOk() ? "New beats will be saved to: " + folder.getFileName()
                                          : result.getErrorMessage();
            safe->refreshDownloadFolderHint();
            safe->timerCallback();
        });
}

void BeatSlingAudioProcessorEditor::pasteLink(const juce::String& text) {
    if (state.busy) return;
    const auto link = text.trim();
    invalidClipboard = link.length() > 2048 || !beatsling::isYouTubeUrl(link.toStdString());
    editedSinceAttempt = true;
    notice.clear();
    if (!invalidClipboard) {
        url.setText(link, false);
        if (url.isShowing()) url.grabKeyboardFocus();
        url.selectAll();
    }
    refreshActions();
}

void BeatSlingAudioProcessorEditor::timerCallback() {
    if (++folderRefreshTicks == 5) {
        folderRefreshTicks = 0;
        refreshDownloadFolderHint();
    }
    state = beatProcessor.job.snapshot();
    progress = state.busy ? state.progress : 0;
    if (state.mp3 != lastResult) { lastResult = state.mp3; notice.clear(); }
    download.setVisible(!state.busy);
    download.setEnabled(!state.busy);
    paste.setEnabled(!state.busy);
    cancel.setVisible(state.busy);
    cancel.setEnabled(state.busy);
    url.setEnabled(!state.busy);
    progressBar.setVisible(state.busy);
    const auto ready = !state.busy && state.mp3.existsAsFile();
    for (auto* b : { &play, &folder }) b->setEnabled(ready);
    stop.setEnabled(beatProcessor.isPreviewPlaying());
    drag.setEnabled(ready);
    half.setEnabled(state.analysis.bpm > 0 && !state.busy);
    twice.setEnabled(state.analysis.bpm > 0 && !state.busy);
    title.setText(displayTitle(state), juce::dontSendNotification);
    title.setTooltip(ready ? state.mp3.getFullPathName() : state.title);
    const auto bpm = state.analysis.bpm * beatProcessor.bpmFactor.load();
    tempoReadout.setText(bpm > 0 ? juce::String(bpm, 1) : dash, juce::dontSendNotification);
    keyReadout.setText(state.analysis.key.empty() ? dash : juce::String(state.analysis.key), juce::dontSendNotification);
    const auto relative = state.analysis.alternateKey.empty() ? juce::String()
                         : "Alternate key: " + juce::String(state.analysis.alternateKey);
    keyReadout.setTooltip(relative);
    keyReadout.setDescription(relative);
    refreshActions();
}

void BeatSlingAudioProcessorEditor::refreshActions() {
    const auto link = url.getText().trim();
    const auto valid = beatsling::isYouTubeUrl(link.toStdString());
    const auto failed = !editedSinceAttempt && state.error;
    const auto cancelled = !editedSinceAttempt && state.status.startsWith("Cancelled");
    const auto ready = drag.isEnabled();
    const auto sameResult = ready && !state.error && !state.status.startsWith("Cancelled") && link == state.url;
    const auto missing = !state.busy && !ready && state.mp3 != juce::File();
    const auto playing = beatProcessor.isPreviewPlaying();

    // Keep only the next step blue. Previous results stay accessible while the next link is edited.
    setAccent(paste, !state.busy && (invalidClipboard || (!sameResult && !valid)));
    setAccent(download, !state.busy && !invalidClipboard && !sameResult && valid);
    setAccent(drag, !invalidClipboard && sameResult);

    juce::String badge, message;
    if (state.busy) {
        badge = "Working";
        message = state.status;
    } else if (invalidClipboard) {
        badge = "Check link";
        message = "Copy a YouTube video link, then choose Paste.";
    } else if (failed || cancelled) {
        badge = failed ? (valid ? "Download failed" : "Check link") : "Cancelled";
        message = state.status;
        if (state.detail.isNotEmpty()) message += ": " + state.detail;
    } else if (missing) {
        badge = "File missing";
        message = "The saved file is missing. Download the MP3 again.";
    } else if (ready) {
        badge = playing ? "Playing" : "MP3 ready";
        message = sameResult ? "Drag the MP3 onto a track in your project."
                             : "Previous beat. Download a new link to replace it.";
    } else if (valid) {
        badge = "Link ready";
        message = "Press Enter or choose Download MP3.";
    } else {
        message = "Paste a YouTube link to start.";
    }
    if (!state.busy && notice.isNotEmpty()) message = notice;
    else if (!state.busy && !failed && !invalidClipboard) {
        const auto previewMessage = beatProcessor.previewError();
        if (previewMessage.isNotEmpty()) message = previewMessage;
    }
    status.setText(badge, juce::dontSendNotification);
    status.setColour(juce::Label::textColourId, failed || invalidClipboard ? error : muted);
    detail.setText(message, juce::dontSendNotification);
    detail.setTooltip(message);
}

void BeatSlingAudioProcessorEditor::paint(juce::Graphics& g) {
    g.fillAll(face);
    // Four leaning strokes: a waveform in motion, shared with the installer.
    juce::Path mark;
    mark.startNewSubPath(2.f, 16.f); mark.lineTo(4.f, 8.f);
    mark.startNewSubPath(7.f, 22.f); mark.lineTo(12.f, 2.f);
    mark.startNewSubPath(14.f, 19.f); mark.lineTo(17.5f, 5.f);
    mark.startNewSubPath(21.f, 15.f); mark.lineTo(22.5f, 9.f);
    g.setColour(cobalt);
    g.strokePath(mark, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                 juce::AffineTransform::translation(24.f, 19.f));
    labelText(g, displayName, { 56, 15, 187, 36 }, 25.f, ink, true);

    namespace grid = beatsling::studio;
    g.setColour(footerFace);
    g.fillRect(0, grid::footerTop, grid::frame.w, grid::frame.h - grid::footerTop);
    g.setColour(rule);
    g.drawHorizontalLine(grid::progress.y + 1, 24.f, 600.f);
    g.drawHorizontalLine(grid::footerTop, 0.f, float(grid::frame.w));
    g.drawVerticalLine(172, 307.f, 328.f);
    const auto label = [&](const juce::String& word, grid::Box box, float size) {
        labelText(g, word, {box.x, box.y, box.w, box.h}, size, muted);
    };
    label("YouTube link", grid::sourceLabel, 14.f);
    label("BPM", grid::bpmLabel, 12.f);
    label("Key", grid::keyLabel, 12.f);
}

void BeatSlingAudioProcessorEditor::resized() {
    namespace grid = beatsling::studio;
    const auto place = [](juce::Component& component, grid::Box box) {
        component.setBounds(box.x, box.y, box.w, box.h);
    };
    place(status, grid::status);
    place(url, grid::url);
    place(paste, grid::paste);
    place(download, grid::download);
    place(cancel, grid::download);
    place(progressBar, grid::progress);
    place(title, grid::title);
    place(detail, grid::detail);
    place(drag, grid::drag);
    place(play, grid::preview);
    place(stop, grid::stop);
    place(folder, grid::folder);
    place(tempoReadout, grid::bpm);
    place(half, grid::half);
    place(twice, grid::twice);
    place(keyReadout, grid::key);
    place(destination, grid::destination);
    place(saveTo, grid::saveTo);
}
