#include "PluginEditor.h"
#include "StudioLayout.h"
#include <iostream>
#include <stdexcept>
#include <chrono>
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){
    juce::ScopedJuceInitialiser_GUI initialise;
    try{
        BeatSlingAudioProcessor processor;processor.prepareToPlay(44100,512);
        juce::AudioBuffer<float> audio(2,512);audio.clear();
        for(int ch=0;ch<2;++ch)for(int i=0;i<512;++i)audio.setSample(ch,i,.125f);
        juce::MidiBuffer midi;processor.processBlock(audio,midi);
        check(audio.getMagnitude(0,512)==.125f,"audio passthrough changed");
        auto previewFile=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("BeatSling-preview-"+juce::Uuid().toString()+".wav");
        juce::WavAudioFormat wavFormat;
        auto outputStream=previewFile.createOutputStream();
        std::unique_ptr<juce::AudioFormatWriter> writer(wavFormat.createWriterFor(outputStream.release(),44100,2,16,{},0));
        check(writer && writer->writeFromAudioSampleBuffer(audio,0,512),"cannot create preview fixture");writer.reset();
        processor.job.restore(previewFile,beatsling::AnalysisResult(),juce::String());
        check(processor.playPreview(),"preview did not start");
        auto beforeStop=std::chrono::steady_clock::now();processor.stopPreview();
        check(std::chrono::steady_clock::now()-beforeStop<std::chrono::milliseconds(100),"preview stop blocked waiting for an audio callback");
        check(processor.playPreview(),"preview restart failed");bool heard=false;
        for(int attempt=0;attempt<30&&!heard;++attempt){
            std::this_thread::sleep_for(std::chrono::milliseconds(5));audio.clear();
            auto tick=std::chrono::steady_clock::now();processor.processBlock(audio,midi);
            check(std::chrono::steady_clock::now()-tick<std::chrono::milliseconds(40),"preview callback blocked");
            heard=audio.getMagnitude(0,512)>.001f;
        }
        check(heard,"decoded preview never reached the audio callback");processor.stopPreview();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));

        if(const char* testMp3=std::getenv("BEATSLING_PREVIEW_TEST_FILE")){
            processor.job.restore(juce::File(juce::String::fromUTF8(testMp3)),beatsling::AnalysisResult(),juce::String());
            check(processor.playPreview(),"real MP3 preview did not start");heard=false;
            for(int attempt=0;attempt<200&&!heard;++attempt){std::this_thread::sleep_for(std::chrono::milliseconds(5));audio.clear();processor.processBlock(audio,midi);heard=audio.getMagnitude(0,512)>.00001f;}
            check(heard,"real MP3 decoder did not deliver audio");processor.stopPreview();
            std::cout<<"Real MP3 preview passed\n";
        }
        auto missing=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("BeatSling-never-created-"+juce::Uuid().toString()+".mp3");
        beatsling::AnalysisResult analysis;analysis.bpm=120;analysis.key="C major";
        processor.job.restore(missing,analysis,"https://youtu.be/BL_demo_142");processor.bpmFactor=2;
        juce::MemoryBlock state;processor.getStateInformation(state);
        BeatSlingAudioProcessor restored;restored.setStateInformation(state.getData(),int(state.getSize()));
        auto result=restored.job.snapshot();
        check(!result.busy && result.mp3==missing && result.analysis.bpm==120 && restored.bpmFactor.load()==2,"state restore changed data or launched a task");
        restored.setStateInformation("invalid",7);check(!restored.job.snapshot().busy,"invalid state launched a task");
        processor.job.restore(juce::File(),beatsling::AnalysisResult(),juce::String());processor.bpmFactor=1;
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        auto image=editor->createComponentSnapshot(editor->getLocalBounds());
        check(image.getWidth()==624 && image.getHeight()==346 && image.getPixelAt(0,0)==juce::Colour(0xff191c20),"BeatSling must always render the dark faceplate");
        const auto snapshotFile = [](const juce::Image& snapshot, const char* name) {
            const auto output = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile(name);
            juce::MemoryOutputStream stream;
            juce::PNGImageFormat png;
            check(png.writeImageToStream(snapshot, stream) && output.replaceWithData(stream.getData(), stream.getDataSize()),
                  "cannot save editor preview");
        };
        auto findButton = [](juce::Component& parent, const juce::String& name) -> juce::Button* {
            for (auto* child : parent.getChildren())
                if (auto* button = dynamic_cast<juce::Button*>(child); button && button->getButtonText() == name)
                    return button;
            return nullptr;
        };
        auto hasReadout = [](juce::Component& parent, const juce::String& text) {
            for (auto* child : parent.getChildren())
                if (auto* label = dynamic_cast<juce::Label*>(child); label && label->isVisible() && label->getText() == text)
                    return true;
            return false;
        };
        auto* paste = findButton(*editor, "Paste");
        auto* download = findButton(*editor, "Download MP3");
        auto* drag = findButton(*editor, "Drag MP3 to track");
        auto* saveTo = findButton(*editor, juce::String::fromUTF8(u8"Save to…"));
        auto* openFolder = findButton(*editor, "Open folder");
        check(saveTo && saveTo->isEnabled() && saveTo->onClick && openFolder && !openFolder->isEnabled(),
              "download folder picker is unavailable until the first download");
        check(drag && editor->getLocalBounds().contains(saveTo->getBounds())
              && !saveTo->getBounds().intersects(openFolder->getBounds())
              && !saveTo->getBounds().intersects(drag->getBounds()),
              "download folder picker overlaps audio controls");
        const auto primary = [](juce::Button* b) {
            return b && b->findColour(juce::TextButton::buttonColourId) == juce::Colour(0xff9cbaff);
        };
        auto findInput = [](juce::Component& parent) -> juce::TextEditor* {
            for (auto* child : parent.getChildren())
                if (auto* field = dynamic_cast<juce::TextEditor*>(child)) return field;
            return nullptr;
        };
        auto* input = findInput(*editor);
        namespace grid = beatsling::studio;
        const auto boxMatches = [](juce::Component* control, grid::Box box) {
            return control && control->getBounds() == juce::Rectangle<int>(box.x, box.y, box.w, box.h);
        };
        auto* pathReadout = dynamic_cast<juce::Label*>(editor->findChildWithID("destination"));
        check(boxMatches(input, grid::url) && boxMatches(paste, grid::paste) && boxMatches(download, grid::download),
              "Studio source row is not wired to design geometry");
        check(boxMatches(drag, grid::drag) && boxMatches(openFolder, grid::folder),
              "Studio track actions are not wired to design geometry");
        check(boxMatches(saveTo, grid::saveTo) && boxMatches(pathReadout, grid::destination)
              && pathReadout->getText().isNotEmpty() && pathReadout->getTooltip().isNotEmpty(),
              "Studio footer must show current destination with its full path available");
        for (auto* control : {paste, download, drag, saveTo, openFolder}) {
            auto* button = dynamic_cast<juce::TextButton*>(control);
            const auto font = button->getLookAndFeel().getTextButtonFont(*button, button->getHeight());
            const auto reserve = button->getComponentID() == "download" || button->getComponentID() == "drag"
                              || button->getComponentID() == "save-to" ? 30 : 10;
            check(font.getStringWidth(button->getButtonText()) + reserve <= button->getWidth(),
                  "Studio button label cannot fit on the current host");
        }
        check(paste && paste->isEnabled() && paste->onClick, "one-click paste is unavailable");
        check(download && download->isEnabled() && drag && !drag->isEnabled(), "empty state offers an invalid action");
        check(primary(paste) && !primary(download) && !primary(drag), "paste must be the first highlighted step");
        check(input && input->onReturnKey && input->getExplicitFocusOrder() > 0
            && input->getExplicitFocusOrder() < paste->getExplicitFocusOrder()
            && paste->getExplicitFocusOrder() < download->getExplicitFocusOrder(),
            "URL entry, Paste and Download must remain keyboard accessible, in order");
        snapshotFile(image, "BeatSling-preview.png");
        snapshotFile(editor->createComponentSnapshot(editor->getLocalBounds(), true, 3.f), "BeatSling-idle-3x.png");
        input->setText("https://example.invalid/", false);
        download->onClick();
        check(!processor.job.snapshot().busy && hasReadout(*editor, "Check link")
              && hasReadout(*editor, "Enter a valid HTTPS YouTube video link"),
              "invalid links must be rejected before starting a job");
        snapshotFile(editor->createComponentSnapshot(editor->getLocalBounds()), "BeatSling-invalid.png");
        editor.reset();
        processor.job.restore(juce::File(),beatsling::AnalysisResult(),"https://youtu.be/BL_demo_142");
        editor.reset(processor.createEditor());
        paste = findButton(*editor, "Paste");
        download = findButton(*editor, "Download MP3");
        check(primary(download) && !primary(paste), "valid link must highlight Download");
        snapshotFile(editor->createComponentSnapshot(editor->getLocalBounds(), true, 3.f), "BeatSling-paste-3x.png");
        editor.reset();
        // Inject text instead of touching the user's clipboard. Reading must be strictly on click.
        {
            int reads = 0;
            juce::String clipboard("not a video");
            BeatSlingAudioProcessorEditor panel(processor, [&] { ++reads; return clipboard; });
            auto* field = findInput(panel);
            auto* pasteAction = findButton(panel, "Paste");
            check(field && pasteAction && reads == 0, "clipboard was read before clicking Paste");
            pasteAction->onClick();
            check(reads == 1 && field->getText() == "https://youtu.be/BL_demo_142"
                  && hasReadout(panel, "Check link"), "invalid clipboard overwrote a valid URL");
            clipboard = " https://youtu.be/BL_demo_143 ";
            pasteAction->onClick();
            check(reads == 2 && field->getText() == "https://youtu.be/BL_demo_143"
                  && !processor.job.snapshot().busy && primary(findButton(panel, "Download MP3")),
                  "Paste should fill a validated URL without starting a download");
        }
        analysis.bpm=142;
        analysis.key="F# minor";
        analysis.alternateKey="A major";
        auto sampleFolder = previewFile.getSiblingFile("BeatSling-ui-" + juce::Uuid().toString());
        check(sampleFolder.createDirectory().wasOk(), "cannot create UI fixture folder");
        auto exampleAudio = sampleFolder.getChildFile("Night Shift [" + juce::Uuid().toString() + "].wav");
        check(!exampleAudio.exists() && previewFile.copyFileTo(exampleAudio), "cannot name synthetic example");
        processor.job.restore(exampleAudio, analysis, "https://youtu.be/BL_demo_142");
        editor.reset(processor.createEditor());
        check(hasReadout(*editor, "Night Shift"), "hide internal file ID in the restored track title");
        auto* play = findButton(*editor, "Preview");
        drag = findButton(*editor, "Drag MP3 to track");
        check(play && play->isEnabled() && drag && drag->isEnabled(), "loaded beat does not offer MP3 actions");
        check(primary(drag) && !primary(findButton(*editor, "Download MP3")), "ready result must highlight drag");
        check(hasReadout(*editor, "142.0") && hasReadout(*editor, "F# minor"), "loaded analysis readouts did not render");
        snapshotFile(editor->createComponentSnapshot(editor->getLocalBounds()), "BeatSling-preview-result.png");
        snapshotFile(editor->createComponentSnapshot(editor->getLocalBounds(), true, 3.f), "BeatSling-result-3x.png");
        auto* half = findButton(*editor, juce::String::fromUTF8("÷2"));
        auto* twice = findButton(*editor, juce::String::fromUTF8("×2"));
        check(half && twice && half->isEnabled() && twice->isEnabled(), "tempo controls must remain accessible");
        half->onClick();
        check(hasReadout(*editor, "71.0"), "half tempo failed");
        twice->onClick();
        check(hasReadout(*editor, "142.0"), "double tempo failed");
        drag->onClick();
        check(hasReadout(*editor, "Night Shift"), "drag instructions must not replace the track title");
        editor.reset();
        processor.job.restore(missing, analysis, "https://youtu.be/BL_demo_142");
        editor.reset(processor.createEditor());
        drag = findButton(*editor, "Drag MP3 to track");
        check(drag && !drag->isEnabled() && primary(findButton(*editor, "Download MP3")),
              "missing restored file must offer a new download, never drag");
        snapshotFile(editor->createComponentSnapshot(editor->getLocalBounds()), "BeatSling-missing.png");
        editor.reset();
        exampleAudio.deleteFile();
        sampleFolder.deleteFile();
        previewFile.deleteFile();
        processor.releaseResources();
        std::cout<<"UI render, audio passthrough and state restore passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
