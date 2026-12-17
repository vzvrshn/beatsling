#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <mutex>
#include <thread>

namespace beatsling {
// The producer owns all file readers/decoders. The audio callback only consumes PCM.
class Preview {
public:
    Preview();
    ~Preview();
    void prepare(double sampleRate);
    bool play(const juce::File&);
    void stop();
    bool isPlaying()const{return playing.load()!=0;}
    void mix(juce::AudioBuffer<float>&)noexcept;
    juce::String error()const;
private:
    void run();
    void shutdown();
    static constexpr uint64_t capacity=131072,mask=capacity-1;
    struct Storage {
        std::array<std::array<float,capacity>,2> pcm{};
        std::array<uint64_t,capacity> tags{};
    };
    std::unique_ptr<Storage> storage;
    std::atomic<uint64_t> read{0},written{0},generation{1},eofGeneration{0},eofPosition{0};
    std::atomic<uint64_t> playing{0};
    std::atomic<bool> quit{false};
    double outputRate=44100;
    mutable std::mutex control;
    juce::File requested;
    juce::String lastError;
    std::thread worker;
};
}
