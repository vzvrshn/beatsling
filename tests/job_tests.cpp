#include "Job.h"
#include "DownloadLocation.h"
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
static beatsling::JobSnapshot wait(beatsling::Job& job){
    for(int i=0;i<1000;++i){auto s=job.snapshot();if(!s.busy)return s;std::this_thread::sleep_for(std::chrono::milliseconds(20));}
    throw std::runtime_error("job did not terminate");
}
int main(int argc,char** argv){
    if(argc==5 && std::string(argv[1])=="--live"){
        beatsling::Job live(juce::File(juce::String::fromUTF8(argv[2])),juce::File(juce::String::fromUTF8(argv[3])));
        if(!live.start(juce::String::fromUTF8(argv[4])))return 2;
        juce::String phase;
        for(int i=0;i<36000;++i){
            auto s=live.snapshot();if(phase!=s.status){phase=s.status;std::cout<<phase<<std::endl;}
            if(!s.busy){std::cout<<s.detail<<'\n'<<s.mp3.getFullPathName()<<'\n'<<s.analysis.bpm<<" BPM; "<<s.analysis.key<<'\n';return s.error?1:0;}
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        live.cancel();return 3;
    }
    auto root=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("BeatSling-test-"+juce::Uuid().toString());
    root.createDirectory();
    try{
        beatsling::Job job(root.getChildFile("missing"),root.getChildFile("output"));
        check(!job.start("--exec=calc"),"invalid URL accepted");
        check(!job.snapshot().busy,"invalid URL launched a task");
        auto prior=root.getChildFile("prior.mp3");prior.replaceWithText("previous result");
        beatsling::AnalysisResult analysis;analysis.bpm=120;analysis.key="C major";
        job.restore(prior,analysis,"https://youtu.be/dQw4w9WgXcQ");
        check(job.start("https://youtu.be/dQw4w9WgXcQ"),"valid URL rejected");
        auto failed=wait(job);
        check(failed.error && failed.mp3==prior && prior.loadFileAsString()=="previous result","failure destroyed prior result");
        check(!root.getChildFile("output").exists(),"missing tools created output");
        auto missing=root.getChildFile("absent.mp3");job.restore(missing,analysis,"https://youtu.be/dQw4w9WgXcQ");
        check(!job.snapshot().busy && !job.snapshot().mp3.existsAsFile(),"restore started download");
        auto fixture=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile(
           #if JUCE_WINDOWS
            "job_fixture.exe"
           #else
            "job_fixture"
           #endif
        );
        check(fixture.existsAsFile(),"pipeline fixture is missing");
        auto tools=root.getChildFile("tools");tools.createDirectory();
        for(auto name:juce::StringArray{"yt-dlp","ffmpeg","qjs"}){
           #if JUCE_WINDOWS
            name+=".exe";
           #endif
            auto tool=tools.getChildFile(name);check(fixture.copyFileTo(tool),"cannot create fixture tool");tool.setExecutePermission(true);
        }
        const auto defaultFolder=root.getChildFile("default");
        const auto settings=root.getChildFile("prefs/download-folder.txt");
        beatsling::DownloadLocation location(settings,defaultFolder);
        check(location.folder()==defaultFolder && location.selection()==juce::File(),"fresh install lost default");
        const auto unicodeFolder=root.getChildFile(juce::String::fromUTF8(u8"Beats тест"));
        const auto nextFolder=root.getChildFile("Next destination");
        check(unicodeFolder.createDirectory().wasOk() && nextFolder.createDirectory().wasOk(),"cannot create test folders");
        check(location.choose(unicodeFolder).wasOk(),"folder could not be saved");
        beatsling::DownloadLocation reopened(settings,defaultFolder);
        check(reopened.folder()==unicodeFolder,"custom folder did not persist");
        check(reopened.choose(juce::File()).failed() && reopened.choose(prior).failed() && reopened.folder()==unicodeFolder,
              "cancelled or invalid selection replaced the preference");

        beatsling::Job destinations(tools,defaultFolder);
        tools.getChildFile("delay").replaceWithText("defer worker");
        check(destinations.start("https://youtu.be/dQw4w9WgXcQ",reopened.selection()),"custom download did not start");
        check(reopened.choose(nextFolder).wasOk(),"next folder could not be saved while download was running");
        const auto firstDestination=wait(destinations);
        check(!firstDestination.error && firstDestination.mp3.existsAsFile()
              && firstDestination.mp3.getParentDirectory()==unicodeFolder,"active job was diverted or did not save");
        check(destinations.start("https://youtu.be/dQw4w9WgXcQ",reopened.selection()),"second custom download did not start");
        const auto secondDestination=wait(destinations);
        check(!secondDestination.error && secondDestination.mp3.getParentDirectory()==nextFolder
              && firstDestination.mp3.existsAsFile(),"next download used the wrong folder or moved the first beat");
        tools.getChildFile("delay").deleteFile();
        const auto missingFolder=root.getChildFile("Disconnected drive");
        check(destinations.start("https://youtu.be/dQw4w9WgXcQ",missingFolder),"missing-folder job did not start");
        const auto missingDestination=wait(destinations);
        check(missingDestination.error && missingDestination.detail.contains("Choose a different folder")
              && missingDestination.mp3==secondDestination.mp3 && !missingFolder.exists() && !defaultFolder.exists(),
              "unavailable destination was silently created or fell back, or replaced the last beat");
        check(reopened.choose(defaultFolder).failed() && reopened.folder()==nextFolder,"missing default replaced the preference");
        check(defaultFolder.createDirectory().wasOk() && reopened.choose(defaultFolder).wasOk()
              && reopened.selection()==juce::File(),"selecting the existing default did not reset the override");

        beatsling::Job pipeline(tools,root.getChildFile("success"));
        pipeline.bpmFactor=2;
        check(pipeline.start("https://youtu.be/dQw4w9WgXcQ"),"pipeline did not start");
        auto success=wait(pipeline);
        if(success.error)std::cerr<<success.detail<<'\n';
        check(!success.error && success.mp3.existsAsFile(),"pipeline did not publish output");
        check(pipeline.bpmFactor.load()==1,"new result inherited prior BPM correction");
        check(std::abs(success.analysis.bpm-120)<2 && success.analysis.key=="C major","pipeline analysis incorrect");
        auto bytes=success.mp3.getSize();
        tools.getChildFile("fail").replaceWithText("fail next task");
        pipeline.start("https://youtu.be/dQw4w9WgXcQ");auto rejected=wait(pipeline);
        check(rejected.error && rejected.mp3==success.mp3 && success.mp3.getSize()==bytes,"process failure replaced previous audio");
        tools.getChildFile("fail").deleteFile();tools.getChildFile("sleep").replaceWithText("wait for cancel");
        pipeline.start("https://youtu.be/dQw4w9WgXcQ");std::this_thread::sleep_for(std::chrono::milliseconds(150));pipeline.cancel();
        auto cancelled=wait(pipeline);
        check(!cancelled.error && cancelled.mp3==success.mp3 && success.mp3.getSize()==bytes,"cancellation damaged output");
        check(root.getChildFile("success").findChildFiles(juce::File::findFiles,false).size()==1,"partial output was left behind");
        std::cout<<"All job checks passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    if(root.getParentDirectory()==juce::File::getSpecialLocation(juce::File::tempDirectory) && root.getFileName().startsWith("BeatSling-test-"))root.deleteRecursively();
    return 0;
}
