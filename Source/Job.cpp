#include "Job.h"
#include "ExternalProcess.h"
#include "YouTubeUrl.h"
#include <stdexcept>

namespace beatsling {
namespace {
std::string path(const juce::File& file){return file.getFullPathName().toStdString();}
juce::String text(const std::string& value){return juce::String::fromUTF8(value.data(),int(value.size()));}
struct TaskFolder {
    juce::File folder;
    TaskFolder():folder(juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("BeatSling-"+juce::Uuid().toString())){
        if(folder.createDirectory().failed())throw std::runtime_error("Cannot create a temporary folder");
    }
    ~TaskFolder(){
        const auto parent=juce::File::getSpecialLocation(juce::File::tempDirectory);
        if(folder.getParentDirectory()==parent && folder.getFileName().startsWith("BeatSling-") && !folder.isSymbolicLink())folder.deleteRecursively();
    }
};
std::vector<float> readAnalysis(const juce::File& wav,const std::atomic<bool>& cancel){
    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatReader> reader(format.createReaderFor(new juce::FileInputStream(wav),true));
    if(!reader || std::abs(reader->sampleRate-22050)>1 || reader->lengthInSamples<=0 || reader->lengthInSamples>juce::int64(22050)*1200)
        throw std::runtime_error("Audio is empty, unsupported or longer than 20 minutes");
    constexpr int segment=22050*30;
    int windows=reader->lengthInSamples>22050*180?6:1;
    auto amount=windows==1?reader->lengthInSamples:juce::int64(segment);
    std::vector<float> samples; samples.reserve(size_t(amount*windows));
    juce::AudioBuffer<float> block(1,32768);
    for(int window=0;window<windows;++window){
        auto start=windows==1?juce::int64(0):(reader->lengthInSamples-segment)*window/(windows-1);
        for(juce::int64 n=0;n<amount;n+=block.getNumSamples()){
            if(cancel.load())throw std::runtime_error("Cancelled");
            int count=int(std::min(juce::int64(block.getNumSamples()),amount-n));
            if(!reader->read(&block,0,count,start+n,true,false))throw std::runtime_error("Cannot read decoded audio");
            samples.insert(samples.end(),block.getReadPointer(0),block.getReadPointer(0)+count);
        }
    }
    return samples;
}
}
juce::File runtimeToolsDirectory(){
    auto root=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
   #if JUCE_WINDOWS
    // JUCE's Windows VST3 DllMain sets the module handle used here; hostApplicationPath
    // would instead point to the DAW. The tools can therefore travel with the bundle.
    const auto module=juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    const auto architecture=module.getParentDirectory();
    const auto contents=architecture.getParentDirectory();
    if(module.getFileExtension().equalsIgnoreCase(".vst3")
       && architecture.getFileName().equalsIgnoreCase("x86_64-win")
       && contents.getFileName().equalsIgnoreCase("Contents")){
        const auto bundled=contents.getChildFile("Resources/tools");
        if(bundled.getChildFile("yt-dlp.exe").existsAsFile()
           && bundled.getChildFile("ffmpeg.exe").existsAsFile()
           && bundled.getChildFile("qjs.exe").existsAsFile())
            return bundled;
    }
    return root.getChildFile("BeatSling/tools"); // Legacy ZIP installations.
   #elif JUCE_MAC
    return root.getChildFile("Application Support/BeatSling/tools");
   #else
    return root.getChildFile("BeatSling/tools");
   #endif
}
juce::File defaultOutputDirectory(){return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("BeatSling/Beats");}
Job::Job(juce::File t,juce::File out):tools(std::move(t)),defaultOutput(std::move(out)){}
Job::~Job(){cancel();if(worker.joinable())worker.join();}
JobSnapshot Job::snapshot()const{std::lock_guard<std::mutex> lock(mutex);return state;}
void Job::cancel(){stop=true;}
void Job::restore(const juce::File& mp3,const AnalysisResult& analysis,const juce::String& url){
    std::lock_guard<std::mutex> lock(mutex);
    if(state.busy)return;
    state.mp3=mp3;state.analysis=analysis;state.url=url;state.title=mp3.getFileNameWithoutExtension();state.error=false;
    state.status=mp3==juce::File()?"Paste a YouTube link to begin":mp3.existsAsFile()?"Last result restored":"Last file is missing. Download again to create a new copy.";
}
void Job::stage(juce::String message,double progress){std::lock_guard<std::mutex> lock(mutex);state.status=message;state.progress=progress;}
bool Job::start(const juce::String& raw, juce::File selectedFolder){
    auto url=raw.trim();
    {
        std::lock_guard<std::mutex> lock(mutex);
        if(state.busy)return false;
        if(!isYouTubeUrl(url.toStdString())){state.error=true;state.status="Enter a valid HTTPS YouTube video link";state.detail.clear();return false;}
    }
    if(worker.joinable())worker.join();
    stop=false;
    {std::lock_guard<std::mutex> lock(mutex);state.busy=true;state.error=false;state.url=url;state.detail.clear();state.progress=.03;state.status="Preparing download";}
    const bool customFolder = selectedFolder != juce::File();
    if (!customFolder) selectedFolder = defaultOutput;
    try {worker=std::thread([this,url,folder=std::move(selectedFolder),customFolder]{run(url,folder,customFolder);});}
    catch(const std::exception&){std::lock_guard<std::mutex> lock(mutex);state.busy=false;state.error=true;state.status="Cannot start background task";return false;}
    return true;
}
void Job::run(juce::String url, juce::File output, bool customFolder){
    juce::File partial;
    try{
        auto cancelled=[&]{if(stop.load())throw std::runtime_error("Cancelled");};
        auto checkCustomFolder=[&]{
            if (customFolder && (!output.isDirectory() || !output.hasWriteAccess()))
                throw std::runtime_error("Download folder is unavailable. Choose a different folder using Save to.");
        };
        checkCustomFolder();
       #if JUCE_WINDOWS
        const juce::String ext=".exe";
       #else
        const juce::String ext;
       #endif
        for(const auto& name:juce::StringArray{"yt-dlp","ffmpeg","qjs"})
            if(!tools.getChildFile(name+ext).existsAsFile())throw std::runtime_error("Bundled tools are missing. Reinstall BeatSling using its complete setup package.");
        TaskFolder temp;
        auto execute=[&](std::vector<std::string> arguments,int timeout){
            cancelled();auto result=runProcess(arguments,timeout,stop);
            if(result.cancelled)throw std::runtime_error("Cancelled");
            if(result.timedOut)throw std::runtime_error("Operation timed out. Check the connection and try again.");
            if(result.exitCode!=0){
                auto detail=text(result.output).trim().substring(0,2000);
                throw std::runtime_error(("Tool failed. "+detail).toStdString());
            }
        };
        stage("Downloading audio from YouTube",.15);
        execute({path(tools.getChildFile("yt-dlp"+ext)),"--ignore-config","--no-playlist","--no-cache-dir","--no-progress",
            "--no-warnings","--encoding","utf-8","--restrict-filenames","--no-simulate","--fixup","never",
            "--socket-timeout","20","--retries","2","--fragment-retries","2","--extractor-retries","2",
            "--max-filesize","150M","--match-filter","duration <= 1200 & !is_live","--format","bestaudio/best",
            "--js-runtimes","quickjs:"+path(tools.getChildFile("qjs"+ext)),"--ffmpeg-location",path(tools),
            "--write-info-json","--output",path(temp.folder.getChildFile("source.%(ext)s")),"--",url.toStdString()},300000);
        cancelled();
        juce::File source;
        for(const auto& file:temp.folder.findChildFiles(juce::File::findFiles,false,"source.*")){
            if(!file.hasFileExtension("json;part;ytdl;temp") && file.getSize()>0 && file.getSize()<=juce::int64(150)*1024*1024){source=file;break;}
        }
        if(!source.existsAsFile())throw std::runtime_error("No audio downloaded. The video may be unavailable, live or longer than 20 minutes.");
        auto title=juce::String("YouTube beat");
        auto info=temp.folder.getChildFile("source.info.json");
        if(info.existsAsFile() && info.getSize()<5*1024*1024){
            auto metadata=juce::JSON::parse(info.loadFileAsString());
            if(metadata.hasProperty("title"))title=metadata["title"].toString().substring(0,200);
        }
        auto mp3=temp.folder.getChildFile("audio.mp3");
        stage("Converting to MP3",.55);
        auto ff=path(tools.getChildFile("ffmpeg"+ext));
        execute({ff,"-hide_banner","-loglevel","error","-nostdin","-y","-protocol_whitelist","file,pipe","-i",path(source),
            "-vn","-map_metadata","-1","-c:a","libmp3lame","-q:a","0",path(mp3)},180000);
        if(mp3.getSize()<=0)throw std::runtime_error("MP3 conversion produced an empty file");
        auto wav=temp.folder.getChildFile("analysis.wav");
        stage("Decoding audio for analysis",.7);
        execute({ff,"-hide_banner","-loglevel","error","-nostdin","-y","-protocol_whitelist","file,pipe","-i",path(mp3),
            "-vn","-ac","1","-ar","22050","-c:a","pcm_f32le",path(wav)},180000);
        stage("Estimating BPM and musical key",.82);
        auto samples=readAnalysis(wav,stop);
        auto analysis=analyse(samples,22050,&stop);cancelled();
        checkCustomFolder();
        if(!customFolder && output.createDirectory().failed())throw std::runtime_error("Cannot create the output folder");
        auto stem=juce::File::createLegalFileName(title).substring(0,90).trim();
        if(stem.isEmpty())stem="YouTube beat";
        auto token=juce::Uuid().toString();
        auto final=output.getChildFile(stem+" ["+token+"].mp3");
        partial=output.getChildFile(".BeatSling-"+token+".partial");
        if(final.exists()||partial.exists())throw std::runtime_error("Output name collision. Try again.");
        if(!mp3.copyFileTo(partial))throw std::runtime_error("Cannot save MP3. Check folder permissions and free disk space.");
        cancelled();
        if(final.exists() || !partial.moveFileTo(final))throw std::runtime_error("Cannot publish MP3");
        partial=juce::File();
        std::lock_guard<std::mutex> lock(mutex);
        bpmFactor=1;
        state.mp3=final;state.analysis=analysis;state.title=title;state.progress=1;state.status="Ready. Drag the MP3 into your project.";state.busy=false;state.error=false;
    }catch(const std::exception& e){
        if(partial.getParentDirectory()==output && partial.getFileName().startsWith(".BeatSling-"))partial.deleteFile();
        std::lock_guard<std::mutex> lock(mutex);
        state.busy=false;state.error=!stop.load();state.progress=0;
        state.status=stop.load()?"Cancelled. Previous result was kept.":"Download or analysis failed";
        state.detail=stop.load()?juce::String():juce::String::fromUTF8(e.what()).substring(0,2200);
    }
}
}
