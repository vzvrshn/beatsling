#include "PluginProcessor.h"
#include "PluginEditor.h"

BeatSlingAudioProcessor::BeatSlingAudioProcessor():AudioProcessor(BusesProperties()
    .withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),bpmFactor(job.bpmFactor){}
BeatSlingAudioProcessor::~BeatSlingAudioProcessor()=default;
void BeatSlingAudioProcessor::prepareToPlay(double rate,int block){juce::ignoreUnused(block);preview.prepare(rate);}
void BeatSlingAudioProcessor::releaseResources(){preview.stop();}
bool BeatSlingAudioProcessor::isBusesLayoutSupported(const BusesLayout& layout)const{
    auto output=layout.getMainOutputChannelSet();
    return (output==juce::AudioChannelSet::mono()||output==juce::AudioChannelSet::stereo())&&layout.getMainInputChannelSet()==output;
}
void BeatSlingAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,juce::MidiBuffer& midi){
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    for(int ch=getTotalNumInputChannels();ch<buffer.getNumChannels();++ch)buffer.clear(ch,0,buffer.getNumSamples());
    preview.mix(buffer);
}
bool BeatSlingAudioProcessor::playPreview(){
    auto file=job.snapshot().mp3;
    return preview.play(file);
}
void BeatSlingAudioProcessor::stopPreview(){preview.stop();}
juce::AudioProcessorEditor* BeatSlingAudioProcessor::createEditor(){return new BeatSlingAudioProcessorEditor(*this);}
void BeatSlingAudioProcessor::getStateInformation(juce::MemoryBlock& block){
    auto state=job.snapshot();juce::ValueTree tree("BeatSling");
    tree.setProperty("url",state.url,nullptr);tree.setProperty("mp3",state.mp3.getFullPathName(),nullptr);
    tree.setProperty("bpm",state.analysis.bpm,nullptr);tree.setProperty("alternateBpm",state.analysis.alternateBpm,nullptr);
    tree.setProperty("key",juce::String(state.analysis.key),nullptr);tree.setProperty("alternateKey",juce::String(state.analysis.alternateKey),nullptr);
    tree.setProperty("tempoStrength",state.analysis.tempoStrength,nullptr);tree.setProperty("keyStrength",state.analysis.keyStrength,nullptr);
    tree.setProperty("bpmFactor",bpmFactor.load(),nullptr);
    if(auto xml=tree.createXml())copyXmlToBinary(*xml,block);
}
void BeatSlingAudioProcessor::setStateInformation(const void* data,int bytes){
    if(bytes<=0||bytes>65536)return;
    auto xml=getXmlFromBinary(data,bytes);if(!xml||!xml->hasTagName("BeatSling"))return;
    auto tree=juce::ValueTree::fromXml(*xml);beatsling::AnalysisResult analysis;
    analysis.bpm=double(tree.getProperty("bpm",0.));analysis.alternateBpm=double(tree.getProperty("alternateBpm",0.));
    if(!std::isfinite(analysis.bpm)||analysis.bpm<0||analysis.bpm>1000)analysis.bpm=0;
    if(!std::isfinite(analysis.alternateBpm)||analysis.alternateBpm<0||analysis.alternateBpm>1000)analysis.alternateBpm=0;
    analysis.key=tree.getProperty("key").toString().substring(0,40).toStdString();
    analysis.alternateKey=tree.getProperty("alternateKey").toString().substring(0,40).toStdString();
    analysis.tempoStrength=juce::jlimit(0.f,1.f,float(tree.getProperty("tempoStrength",0.f)));
    analysis.keyStrength=juce::jlimit(0.f,1.f,float(tree.getProperty("keyStrength",0.f)));
    double factor=double(tree.getProperty("bpmFactor",1.));bpmFactor=std::isfinite(factor)?juce::jlimit(.25,4.,factor):1.;
    auto name=tree.getProperty("mp3").toString();
    if(!name.isEmpty()&&!juce::File::isAbsolutePath(name))return;
    job.restore(name.isEmpty()?juce::File():juce::File(name),analysis,tree.getProperty("url").toString().substring(0,2048));
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new BeatSlingAudioProcessor();}
