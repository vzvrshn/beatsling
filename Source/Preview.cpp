#include "Preview.h"
#include <chrono>

namespace beatsling {
static_assert(std::atomic<uint64_t>::is_always_lock_free,"64-bit lock-free counters required");
Preview::Preview():storage(std::make_unique<Storage>()){worker=std::thread([this]{run();});}
Preview::~Preview(){shutdown();}
void Preview::shutdown(){quit=true;playing=0;if(worker.joinable())worker.join();}
void Preview::prepare(double rate){
    shutdown();outputRate=std::isfinite(rate)&&rate>=8000?rate:44100;
    read=0;written=0;eofGeneration=0;eofPosition=0;++generation;quit=false;
    worker=std::thread([this]{run();});
}
bool Preview::play(const juce::File& file){
    if(!file.existsAsFile())return false;
    {std::lock_guard<std::mutex> lock(control);requested=file;lastError.clear();playing=++generation;}
    return true;
}
void Preview::stop(){playing=0;++generation;}
juce::String Preview::error()const{std::lock_guard<std::mutex> lock(control);return lastError;}
void Preview::mix(juce::AudioBuffer<float>& output)noexcept{
    auto current=generation.load(std::memory_order_acquire);
    auto position=read.load(std::memory_order_relaxed);
    const auto available=written.load(std::memory_order_acquire);
    while(position<available && storage->tags[size_t(position&mask)]!=current)++position;
    auto count=std::min(uint64_t(output.getNumSamples()),available-position);
    const bool audible=playing.load(std::memory_order_acquire)==current;
    for(uint64_t i=0;i<count;++i){
        auto slot=size_t((position+i)&mask);
        if(audible && storage->tags[slot]==current)
            for(int ch=0;ch<output.getNumChannels();++ch)output.addSample(ch,int(i),storage->pcm[size_t(std::min(ch,1))][slot]*.5f);
    }
    position+=count;read.store(position,std::memory_order_release);
    if(eofGeneration.load(std::memory_order_acquire)==current && position>=eofPosition.load(std::memory_order_relaxed)){
        auto expected=current;playing.compare_exchange_strong(expected,0);
    }
}
void Preview::run(){
    juce::AudioFormatManager formats;formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReaderSource> source;
    std::unique_ptr<juce::ResamplingAudioSource> resampler;
    juce::AudioBuffer<float> block(2,1024);
    uint64_t active=0,remaining=0;
    auto reset=[&]{if(resampler)resampler->releaseResources();resampler.reset();source.reset();remaining=0;};
    while(!quit.load()){
        auto current=generation.load(std::memory_order_acquire);
        if(!playing.load()){reset();active=0;std::this_thread::sleep_for(std::chrono::milliseconds(4));continue;}
        if(current!=active){
            reset();juce::File file;
            {std::lock_guard<std::mutex> lock(control);file=requested;current=generation.load();}
            std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
            if(!reader || reader->sampleRate<=0 || reader->lengthInSamples<=0 || reader->lengthInSamples>reader->sampleRate*1200){
                std::lock_guard<std::mutex> lock(control);
                if(generation.load()==current){lastError="Cannot decode preview audio";playing=0;}continue;
            }
            auto inputRate=reader->sampleRate;
            remaining=uint64_t(std::ceil(double(reader->lengthInSamples)*outputRate/inputRate));
            source=std::make_unique<juce::AudioFormatReaderSource>(reader.release(),true);
            resampler=std::make_unique<juce::ResamplingAudioSource>(source.get(),false,2);
            resampler->setResamplingRatio(inputRate/outputRate);resampler->prepareToPlay(1024,outputRate);active=current;
        }
        if(current!=generation.load()||playing.load()!=current)continue;
        if(remaining==0){std::this_thread::sleep_for(std::chrono::milliseconds(4));continue;}
        auto writePosition=written.load(std::memory_order_relaxed);
        auto free=capacity-(writePosition-read.load(std::memory_order_acquire));
        auto count=std::min(uint64_t(1024),std::min(free,remaining));
        if(count==0){std::this_thread::sleep_for(std::chrono::milliseconds(2));continue;}
        block.clear();juce::AudioSourceChannelInfo info(&block,0,int(count));resampler->getNextAudioBlock(info);
        if(current!=generation.load()||quit.load())continue;
        for(uint64_t i=0;i<count;++i){
            auto slot=size_t((writePosition+i)&mask);storage->tags[slot]=current;
            storage->pcm[0][slot]=block.getSample(0,int(i));storage->pcm[1][slot]=block.getSample(1,int(i));
        }
        writePosition+=count;written.store(writePosition,std::memory_order_release);remaining-=count;
        if(remaining==0){eofPosition.store(writePosition,std::memory_order_relaxed);eofGeneration.store(current,std::memory_order_release);}
    }
    reset();
}
}
