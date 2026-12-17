#include "Analysis.h"
#include "YouTubeUrl.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

static void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
static constexpr double pi = 3.14159265358979323846;
static constexpr double sr = 22050;
static std::vector<float> clicks(double bpm) {
    std::vector<float> x(static_cast<size_t>(sr * 18));
    unsigned seed = 42;
    for (double t = .25; t < 18; t += 60. / bpm) {
        for (int j = 0; j < 600; ++j) {
            seed = 1664525u * seed + 1013904223u;
            auto n = static_cast<size_t>(t * sr) + static_cast<size_t>(j);
            if (n < x.size()) x[n] += static_cast<float>((double(seed) / 4294967295. * 2 - 1) * std::exp(-j / 90.));
        }
    }
    return x;
}
static std::vector<float> harmony(bool minor, int transpose = 0) {
    const int major[4][3] = {{60,64,67},{65,69,72},{67,71,74},{60,64,67}};
    const int aminor[4][3] = {{57,60,64},{62,65,69},{64,67,71},{57,60,64}};
    std::vector<float> x(static_cast<size_t>(sr * 16));
    for (size_t i = 0; i < x.size(); ++i) {
        double t = i / sr;
        int chord = int(t / 2) % 4;
        double env = std::min(1., std::fmod(t, 2.) * 20.) * std::min(1., (2. - std::fmod(t, 2.)) * 20.);
        for (int n = 0; n < 3; ++n) {
            int midi = (minor ? aminor[chord][n] : major[chord][n]) + transpose;
            double f = 440. * std::pow(2., (midi - 69) / 12.);
            x[i] += static_cast<float>(env * (.20 * std::sin(2*pi*f*t) + .05 * std::sin(4*pi*f*t)));
        }
    }
    return x;
}
int main() {
    try {
        for (const auto* url : {"https://www.youtube.com/watch?v=dQw4w9WgXcQ", "https://youtu.be/dQw4w9WgXcQ?t=1", "https://youtube.com/shorts/dQw4w9WgXcQ", "https://music.youtube.com/watch?v=dQw4w9WgXcQ&list=123"})
            if (!beatsling::isYouTubeUrl(url)) throw std::runtime_error(std::string("valid URL rejected: ")+url);
        for (const auto* url : {"http://youtube.com/watch?v=dQw4w9WgXcQ", "https://youtube.com.evil.test/watch?v=dQw4w9WgXcQ", "https://youtube.com@evil.test/watch?v=dQw4w9WgXcQ", "https://youtube.com/playlist?list=x", "--exec=calc", "https://youtu.be/x", "https://youtube.com/watch?v=dQw4w9WgXcQ\n--exec=calc", "https://youtube.com/watch?v=dQw4w9WgXcQ&v=aaaaaaaaaaa"})
            check(!beatsling::isYouTubeUrl(url), "unsafe URL accepted");
        auto silence = beatsling::analyse(std::vector<float>(static_cast<size_t>(sr*8),0),sr);
        check(silence.bpm == 0 && silence.key.empty(), "silence has invented result");
        check(beatsling::analyse(std::vector<float>(100,1),sr).bpm == 0, "short signal has tempo");
        for (double bpm : {90.,120.,150.}) {
            auto r = beatsling::analyse(clicks(bpm),sr);
            std::cout << "click " << bpm << " => " << r.bpm << " key=" << r.key << '\n';
            check(std::abs(r.bpm-bpm)<2, "incorrect click tempo");
            check(r.key.empty(), "noise percussion has invented key");
        }
        auto c = beatsling::analyse(harmony(false),sr);
        auto a = beatsling::analyse(harmony(true),sr);
        auto fs = beatsling::analyse(harmony(true,9),sr);
        std::cout << "harmony => " << c.key << ", " << a.key << ", " << fs.key << '\n';
        check(c.key == "C major", "C major misdetected");
        check(a.key == "A minor", "A minor misdetected");
        check(fs.key == "F# minor", "F# minor misdetected");
        std::vector<float> tone(static_cast<size_t>(sr*8));
        for(size_t i=0;i<tone.size();++i) tone[i]=float(.5*std::sin(2*pi*440*i/sr));
        check(beatsling::analyse(tone,sr).key.empty(), "single tone has unjustified key");
        std::atomic<bool> stop{true};
        check(beatsling::analyse(clicks(120),sr,&stop).cancelled, "cancellation ignored");
        std::cout << "All core checks passed\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
