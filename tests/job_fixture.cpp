#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif
static void u16(std::ostream& out,unsigned n){out.put(char(n&255));out.put(char((n>>8)&255));}
static void u32(std::ostream& out,unsigned n){u16(out,n&65535);u16(out,n>>16);}
static void wav(const std::filesystem::path& path){
    std::ofstream out(path,std::ios::binary);
    constexpr unsigned rate=22050,count=rate*16;
    out.write("RIFF",4);u32(out,36+count*2);out.write("WAVEfmt ",8);u32(out,16);u16(out,1);u16(out,1);u32(out,rate);u32(out,rate*2);u16(out,2);u16(out,16);out.write("data",4);u32(out,count*2);
    int chords[4][3]={{60,64,67},{65,69,72},{67,71,74},{60,64,67}};
    unsigned seed=42;
    for(unsigned i=0;i<count;++i){
        double t=double(i)/rate, sample=0;
        double env=std::min(1.,std::fmod(t,2.)*20.)*std::min(1.,(2.-std::fmod(t,2.))*20.);
        for(int note:chords[int(t/2)%4])sample+=.16*env*std::sin(6.28318530718*440*std::pow(2.,(note-69)/12.)*t);
        int pulse=int(std::fmod(t,.5)*rate);
        if(pulse<600){seed=1664525u*seed+1013904223u;sample+=(double(seed)/4294967295.*2-1)*.5*std::exp(-pulse/90.);}
        sample=std::max(-.99,std::min(.99,sample));u16(out,unsigned(short(sample*32767)));
    }
}
int main(int argc,char** argv){
    std::vector<std::string> args;
#ifdef _WIN32
    int n=0;auto wide=CommandLineToArgvW(GetCommandLineW(),&n);
    for(int i=0;i<n;++i){int len=WideCharToMultiByte(CP_UTF8,0,wide[i],-1,nullptr,0,nullptr,nullptr);std::string value(size_t(len),'\0');WideCharToMultiByte(CP_UTF8,0,wide[i],-1,value.data(),len,nullptr,nullptr);value.pop_back();args.push_back(value);}
    LocalFree(wide);(void)argc;(void)argv;
#else
    for(int i=0;i<argc;++i)args.emplace_back(argv[i]);
#endif
    auto own=std::filesystem::u8path(args[0]);
    if(std::filesystem::exists(own.parent_path()/"fail"))return 9;
    if(std::filesystem::exists(own.parent_path()/"delay"))std::this_thread::sleep_for(std::chrono::milliseconds(200));
    if(std::filesystem::exists(own.parent_path()/"sleep"))std::this_thread::sleep_for(std::chrono::seconds(20));
    if(own.filename().string().find("yt-dlp")!=std::string::npos){
        for(size_t i=1;i+1<args.size();++i)if(args[i]=="--output"){
            auto folder=std::filesystem::u8path(args[i+1]).parent_path();
            wav(folder/"source.wav");std::ofstream(folder/"source.info.json")<<"{\"title\":\"Test beat\"}";return 0;
        }
        return 2;
    }
    for(size_t i=1;i+1<args.size();++i)if(args[i]=="-i"){
        std::error_code error;std::filesystem::copy_file(std::filesystem::u8path(args[i+1]),std::filesystem::u8path(args.back()),std::filesystem::copy_options::overwrite_existing,error);return error?3:0;
    }
    return 0;
}
