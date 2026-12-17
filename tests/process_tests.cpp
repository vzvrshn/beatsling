#include "ExternalProcess.h"
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <unistd.h>
#endif
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(int argc,char** argv){
#ifdef _WIN32
    int wideCount=0;
    auto wideArgs=CommandLineToArgvW(GetCommandLineW(),&wideCount);
    std::vector<std::string> utf8;
    for(int i=0;i<wideCount;++i){
        int n=WideCharToMultiByte(CP_UTF8,0,wideArgs[i],-1,nullptr,0,nullptr,nullptr);
        std::string s(size_t(n),'\0');
        WideCharToMultiByte(CP_UTF8,0,wideArgs[i],-1,s.data(),n,nullptr,nullptr);
        s.pop_back();utf8.push_back(s);
    }
    LocalFree(wideArgs);
    std::vector<char*> pointers;
    for(auto& a:utf8)pointers.push_back(a.data());
    argc=wideCount;argv=pointers.data();
#endif
    if(argc>1){
        std::string mode=argv[1];
        if(mode=="--echo"){for(int i=2;i<argc;++i)std::cout<<argv[i]<<'|';return 0;}
        if(mode=="--fail"){std::cerr<<"expected failure";return 7;}
        if(mode=="--sleep"){std::this_thread::sleep_for(std::chrono::seconds(20));return 0;}
        if(mode=="--spam"){std::string block(4096,'x');for(;;)std::cout<<block<<std::flush;}
    }
    try{
        std::atomic<bool> stop{false};
        auto echo=beatsling::runProcess({argv[0],"--echo","a b","x\"y","&calc","русский"},3000,stop);
        std::cout << "echo exit=" << echo.exitCode << " output=" << echo.output << '\n';
        check(echo.exitCode==0 && echo.output=="a b|x\"y|&calc|русский|","arguments corrupted or shell used");
#ifndef _WIN32
        // GUI hosts may close the standard streams. Never let a pipe shadow them.
        for(int fd : {STDIN_FILENO, STDOUT_FILENO, STDERR_FILENO}){
            const int saved=dup(fd);
            check(saved>=0, "cannot save host stream");
            close(fd);
            auto redirected=beatsling::runProcess({argv[0],"--echo","host"},3000,stop);
            dup2(saved,fd);
            close(saved);
            check(redirected.exitCode==0 && redirected.output=="host|","closed host stream broke tool capture");
        }
#endif
        auto fail=beatsling::runProcess({argv[0],"--fail"},3000,stop);
        check(fail.exitCode==7 && fail.output.find("expected failure")!=std::string::npos,"failure lost");
        auto timeout=beatsling::runProcess({argv[0],"--sleep"},100,stop);
        check(timeout.timedOut && timeout.exitCode!=0,"timeout ignored");
        auto spam=beatsling::runProcess({argv[0],"--spam"},150,stop);
        check(spam.timedOut && spam.output.size()<=65536,"chatty process bypassed timeout or output limit");
        std::thread cancel([&]{std::this_thread::sleep_for(std::chrono::milliseconds(100));stop=true;});
        auto cancelled=beatsling::runProcess({argv[0],"--sleep"},3000,stop);
        cancel.join();
        check(cancelled.cancelled,"cancellation ignored");
        stop=false;
        check(beatsling::runProcess({"/nonexistent/beatsling-tool"},500,stop).exitCode!=0,"missing process succeeded");
        std::cout<<"All process checks passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
