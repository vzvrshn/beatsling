#pragma once
#include "Analysis.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <mutex>
#include <thread>

namespace beatsling {
struct JobSnapshot {
    bool busy=false,error=false;
    double progress=0;
    juce::String status="Paste a YouTube link to begin",title,url,detail;
    juce::File mp3;
    AnalysisResult analysis;
};
juce::File runtimeToolsDirectory();
juce::File defaultOutputDirectory();
class Job {
public:
    explicit Job(juce::File tools=runtimeToolsDirectory(),juce::File output=defaultOutputDirectory());
    ~Job();
    bool start(const juce::String& url, juce::File selectedFolder = {});
    void cancel();
    JobSnapshot snapshot() const;
    void restore(const juce::File&,const AnalysisResult&,const juce::String& url);
    std::atomic<double> bpmFactor{1};
private:
    void run(juce::String url, juce::File output, bool customFolder);
    void stage(juce::String message,double progress);
    juce::File tools,defaultOutput;
    mutable std::mutex mutex;
    JobSnapshot state;
    std::atomic<bool> stop{false};
    std::thread worker;
};
}
