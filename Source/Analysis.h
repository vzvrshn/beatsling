#pragma once
#include <atomic>
#include <string>
#include <vector>

namespace beatsling {
struct AnalysisResult {
    double bpm = 0, alternateBpm = 0;
    std::string key, alternateKey;
    float tempoStrength = 0, keyStrength = 0;
    bool cancelled = false;
};
AnalysisResult analyse(const std::vector<float>& mono, double sampleRate,
                       const std::atomic<bool>* cancel = nullptr);
}
