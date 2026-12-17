#include "Analysis.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numeric>

namespace beatsling {
namespace {
constexpr double pi = 3.14159265358979323846;
constexpr size_t fftSize = 4096, hop = 256;
void fft(std::vector<std::complex<double>>& x) {
    for (size_t i=1,j=0;i<x.size();++i) {
        size_t bit=x.size()>>1;
        for (; j&bit; bit>>=1) j^=bit;
        j^=bit;
        if(i<j) std::swap(x[i],x[j]);
    }
    for(size_t len=2;len<=x.size();len<<=1) {
        auto step=std::polar(1.,-2*pi/double(len));
        for(size_t i=0;i<x.size();i+=len) {
            std::complex<double> w(1,0);
            for(size_t j=0;j<len/2;++j) {
                auto a=x[i+j], b=x[i+j+len/2]*w;
                x[i+j]=a+b; x[i+j+len/2]=a-b; w*=step;
            }
        }
    }
}
double correlation(const std::array<double,12>& chroma, const std::array<double,12>& profile, int root) {
    double mc=std::accumulate(chroma.begin(),chroma.end(),0.)/12;
    double mp=std::accumulate(profile.begin(),profile.end(),0.)/12;
    double ab=0,aa=0,bb=0;
    for(int i=0;i<12;++i) {
        double a=chroma[size_t((i+root)%12)]-mc,b=profile[size_t(i)]-mp;
        ab+=a*b; aa+=a*a; bb+=b*b;
    }
    return ab/std::sqrt(std::max(1e-20,aa*bb));
}
}

AnalysisResult analyse(const std::vector<float>& mono, double sr, const std::atomic<bool>* cancel) {
    AnalysisResult result;
    auto stopped=[&]{return cancel && cancel->load();};
    if(stopped()) {result.cancelled=true;return result;}
    if(!std::isfinite(sr) || sr<8000 || sr>192000 || mono.size()<size_t(sr*4)) return result;
    std::array<double,fftSize> window{};
    for(size_t i=0;i<fftSize;++i) window[i]=.5-.5*std::cos(2*pi*i/double(fftSize-1));
    std::vector<std::complex<double>> bins(fftSize);
    std::vector<double> previous(fftSize/2), magnitude(fftSize/2), flux;
    std::array<double,12> chroma{};
    double energy=0, flatnessSum=0;
    size_t tonalFrames=0;
    // shortcut: at most 180 seconds per call; Job samples windows across longer audio.
    const size_t count=std::min(mono.size(),size_t(sr*180));
    for(size_t pos=0;pos+fftSize<=count;pos+=hop) {
        if(stopped()){result.cancelled=true;return result;}
        double frameEnergy=0;
        for(size_t i=0;i<fftSize;++i) {
            double v=std::isfinite(mono[pos+i])?mono[pos+i]:0;
            bins[i]={v*window[i],0}; frameEnergy+=v*v;
        }
        energy+=frameEnergy;
        fft(bins);
        double novelty=0, sum=0, logs=0;
        size_t spectralCount=0;
        for(size_t k=1;k<fftSize/2;++k) {
            magnitude[k]=std::abs(bins[k]);
            double compressed=std::log1p(magnitude[k]);
            if(k*sr/fftSize>=40 && k*sr/fftSize<=9000)
                novelty+=std::max(0.,compressed-previous[k]);
            previous[k]=compressed;
            if(k*sr/fftSize>=120 && k*sr/fftSize<=4000) {
                sum+=magnitude[k]; logs+=std::log(magnitude[k]+1e-12); ++spectralCount;
            }
        }
        flux.push_back(novelty);
        if(frameEnergy<1e-6 || spectralCount==0 || sum<1e-8) continue;
        double flatness=std::exp(logs/double(spectralCount))/(sum/double(spectralCount));
        flatnessSum+=flatness; ++tonalFrames;
        if(flatness>.4) continue;
        double largest=*std::max_element(magnitude.begin()+1,magnitude.end());
        for(size_t k=2;k+1<magnitude.size();++k) {
            if(k*sr/fftSize<100 || k*sr/fftSize>4000 || magnitude[k]<largest*.03
                || magnitude[k]<=magnitude[k-1] || magnitude[k]<magnitude[k+1]) continue;
            double a=std::log(magnitude[k-1]+1e-12), b=std::log(magnitude[k]+1e-12), c=std::log(magnitude[k+1]+1e-12);
            double delta=std::clamp(.5*(a-c)/(a-2*b+c+1e-15),-.5,.5);
            double midi=69+12*std::log2((k+delta)*sr/fftSize/440.);
            int note=int(std::round(midi));
            double tuning=midi-note;
            chroma[size_t((note%12+12)%12)]+=std::pow(magnitude[k],.7)*std::exp(-tuning*tuning/ .08);
        }
    }
    if(energy<1e-6 || flux.size()<10) return result;
    flux[0]=0;
    std::vector<double> envelope(flux.size());
    size_t radius=std::max(size_t(1),size_t(sr/hop*.2));
    std::vector<double> prefix(flux.size()+1);
    std::partial_sum(flux.begin(),flux.end(),prefix.begin()+1);
    for(size_t i=0;i<flux.size();++i) {
        size_t start=i>radius?i-radius:0,end=std::min(flux.size(),i+radius+1);
        envelope[i]=std::max(0.,flux[i]-(prefix[end]-prefix[start])/double(end-start));
    }
    double maxEnv=*std::max_element(envelope.begin(),envelope.end());
    size_t peaks=0,lastPeak=0,minGap=size_t(sr/hop*.15);
    for(size_t i=1;i+1<envelope.size();++i)
        if(envelope[i]>.15*maxEnv && envelope[i]>envelope[i-1] && envelope[i]>=envelope[i+1] && i>lastPeak+minGap) {++peaks;lastPeak=i;}
    const double fps=sr/hop;
    int lo=int(fps*60/195),hi=std::min(int(fps*60/60),int(envelope.size()/3)-1);
    std::vector<double> corr(size_t(std::max(hi*3+2,1)));
    if(peaks>=5 && maxEnv>1e-5 && lo+2<hi) {
        for(size_t lag=1;lag<corr.size() && lag<envelope.size();++lag) {
            if(stopped()){result.cancelled=true;return result;}
            double ab=0,aa=0,bb=0;
            for(size_t i=lag;i<envelope.size();++i) {double a=envelope[i],b=envelope[i-lag];ab+=a*b;aa+=a*a;bb+=b*b;}
            corr[lag]=ab/std::sqrt(std::max(1e-20,aa*bb));
        }
        auto score=[&](int lag) {
            double v=corr[size_t(lag)]+.25*corr[size_t(lag*2)]+.1*corr[size_t(lag*3)];
            // A strong pulse halfway through a period is evidence for its double tempo.
            double half=.5*lag;
            size_t index=size_t(half);
            v-=.35*(corr[index]+(corr[index+1]-corr[index])*(half-index));
            double oct=std::log2((fps*60/lag)/120);
            return v*std::exp(-.04*oct*oct);
        };
        int best=lo;
        for(int lag=lo+1;lag<=hi;++lag) if(score(lag)>score(best)) best=lag;
        if(corr[size_t(best)]>.18 && best>lo && best<hi) {
            double a=score(best-1),b=score(best),c=score(best+1);
            double delta=std::clamp(.5*(a-c)/(a-2*b+c+1e-15),-.5,.5);
            result.bpm=std::round(fps*60/(best+delta)*10)/10;
            result.alternateBpm=result.bpm>=110?result.bpm/2:result.bpm*2;
            result.tempoStrength=float(std::clamp(corr[size_t(best)],0.,1.));
        }
    }
    double maxChroma=*std::max_element(chroma.begin(),chroma.end());
    int active=int(std::count_if(chroma.begin(),chroma.end(),[&](double v){return v>maxChroma*.16;}));
    if(tonalFrames>0 && flatnessSum/double(tonalFrames)<.35 && active>=4 && maxChroma>1e-6) {
        constexpr std::array<double,12> major{{6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88}};
        constexpr std::array<double,12> minor{{6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17}};
        std::vector<std::pair<double,int>> scores;
        for(int root=0;root<12;++root) {scores.emplace_back(correlation(chroma,major,root),root);scores.emplace_back(correlation(chroma,minor,root),root+12);}
        std::sort(scores.rbegin(),scores.rend());
        const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        auto label=[&](int key){return std::string(names[key%12])+(key<12?" major":" minor");};
        if(scores[0].first>.5) {
            result.key=label(scores[0].second);result.alternateKey=label(scores[1].second);
            result.keyStrength=float(std::clamp((scores[0].first-scores[1].first)*4,0.,1.));
        }
    }
    return result;
}
}
