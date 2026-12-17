#pragma once
#include "Job.h"

namespace beatsling {
// Per-user, per-machine settings, deliberately outside DAW project state.
class DownloadLocation {
public:
    explicit DownloadLocation(juce::File settings = preferenceFile(),
                              juce::File fallback = defaultOutputDirectory())
        : settingsFile(std::move(settings)), defaultFolder(std::move(fallback)) {}

    juce::File selection() const {
        if (!settingsFile.existsAsFile() || settingsFile.getSize() > 32768) return {};
        const auto text = settingsFile.loadFileAsString();
        // A saved but disconnected folder is still the selected folder. Do not silently redirect.
        return juce::File::isAbsolutePath(text) ? juce::File(text) : juce::File();
    }

    juce::File folder() const {
        auto selected = selection();
        return selected == juce::File() ? defaultFolder : selected;
    }

    juce::Result choose(const juce::File& folderToUse) const {
        if (folderToUse == juce::File() || !folderToUse.isDirectory() || !folderToUse.hasWriteAccess())
            return juce::Result::fail("Cannot write to that folder. Choose a different folder.");
        if (settingsFile.getParentDirectory().createDirectory().failed())
            return juce::Result::fail("Could not save the download folder preference.");
        const auto value = folderToUse == defaultFolder ? juce::String() : folderToUse.getFullPathName();
        juce::TemporaryFile temporary(settingsFile, juce::TemporaryFile::useHiddenFile);
        {
            juce::FileOutputStream stream(temporary.getFile());
            if (!stream.openedOk() || !stream.write(value.toRawUTF8(), value.getNumBytesAsUTF8()))
                return juce::Result::fail("Could not save the download folder preference.");
            stream.flush();
            if (stream.getStatus().failed())
                return juce::Result::fail("Could not save the download folder preference.");
        }
        if (!temporary.overwriteTargetFileWithTemporary())
            return juce::Result::fail("Could not save the download folder preference.");
        return juce::Result::ok();
    }

private:
    static juce::File preferenceFile() {
        auto root = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        root = root.getChildFile("Application Support");
       #endif
        return root.getChildFile("BeatSling/download-folder.txt");
    }

    juce::File settingsFile, defaultFolder;
};
}
