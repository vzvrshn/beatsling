#pragma once
#include "Job.h"
#include "Preview.h"
#include <juce_audio_utils/juce_audio_utils.h>

class BeatSlingAudioProcessor final:public juce::AudioProcessor {
public:
    BeatSlingAudioProcessor();
    ~BeatSlingAudioProcessor() override;
    void prepareToPlay(double,int) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&)const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor()const override{return true;}
    const juce::String getName()const override{return "BeatSling";}
    bool acceptsMidi()const override{return false;}
    bool producesMidi()const override{return false;}
    double getTailLengthSeconds()const override{return 0;}
    int getNumPrograms() override{return 1;}
    int getCurrentProgram() override{return 0;}
    void setCurrentProgram(int) override{}
    const juce::String getProgramName(int) override{return {};}
    void changeProgramName(int,const juce::String&) override{}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
    bool playPreview();
    void stopPreview();
    bool isPreviewPlaying()const{return preview.isPlaying();}
    juce::String previewError()const{return preview.error();}
    beatsling::Job job;
    std::atomic<double>& bpmFactor;
private:
    beatsling::Preview preview;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BeatSlingAudioProcessor)
};
