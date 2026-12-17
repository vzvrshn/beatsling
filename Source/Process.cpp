#include "ExternalProcess.h"
#include <algorithm>
#include <chrono>
#include <thread>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h> // A plug-in is a bundle, not the process's main executable.
#else
extern char** environ;
#endif
#endif

namespace beatsling {
namespace {
void append(ProcessResult& r,const char* data,size_t n){
    r.output.append(data,n);
    if(r.output.size()>65536) r.output.erase(0,r.output.size()-65536);
}
#ifdef _WIN32
struct Handle {
    HANDLE value=nullptr;
    ~Handle(){if(value && value!=INVALID_HANDLE_VALUE) CloseHandle(value);}
    Handle()=default;
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
};
std::wstring wide(const std::string& value){
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),int(value.size()),nullptr,0);
    if(n<=0) return {};
    std::wstring out(size_t(n),L'\0');
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),int(value.size()),out.data(),n);
    return out;
}
std::wstring quote(const std::string& value){
    std::wstring out=L"\"";
    size_t slashes=0;
    for(wchar_t c:wide(value)) {
        if(c==L'\\') {++slashes;continue;}
        if(c==L'"') out.append(slashes*2+1,L'\\'); else out.append(slashes,L'\\');
        slashes=0;out+=c;
    }
    out.append(slashes*2,L'\\');out+=L'"';return out;
}
#endif
}
ProcessResult runProcess(const std::vector<std::string>& args,int timeoutMs,const std::atomic<bool>& cancel){
    ProcessResult r;
    if(args.empty() || timeoutMs<=0) {r.output="Invalid process request";return r;}
    if(cancel.load()){r.cancelled=true;return r;}
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(timeoutMs);
#ifdef _WIN32
    Handle readPipe,writePipe,input,job,process,thread;
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
    if(!CreatePipe(&readPipe.value,&writePipe.value,&security,0)) return r;
    SetHandleInformation(readPipe.value,HANDLE_FLAG_INHERIT,0);
    input.value=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,OPEN_EXISTING,0,nullptr);
    job.value=CreateJobObjectW(nullptr,nullptr);
    if(!job.value || input.value==INVALID_HANDLE_VALUE) return r;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if(!SetInformationJobObject(job.value,JobObjectExtendedLimitInformation,&limits,sizeof(limits))) return r;
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb=sizeof(startup);
    startup.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdOutput=writePipe.value;startup.StartupInfo.hStdError=writePipe.value;startup.StartupInfo.hStdInput=input.value;
    SIZE_T bytes=0;
    InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
    std::vector<unsigned char> attributes(bytes);
    startup.lpAttributeList=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
    if(!InitializeProcThreadAttributeList(startup.lpAttributeList,1,0,&bytes)) return r;
    HANDLE inherited[]={writePipe.value,input.value};
    if(!UpdateProcThreadAttribute(startup.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,inherited,sizeof(inherited),nullptr,nullptr)) {
        DeleteProcThreadAttributeList(startup.lpAttributeList);return r;
    }
    std::wstring command;
    for(const auto& a:args){if(!command.empty())command+=L' ';command+=quote(a);}
    PROCESS_INFORMATION info{};
    auto executable=wide(args[0]);
    BOOL created=CreateProcessW(executable.c_str(),command.data(),nullptr,nullptr,TRUE,
        CREATE_NO_WINDOW|CREATE_SUSPENDED|EXTENDED_STARTUPINFO_PRESENT,nullptr,nullptr,&startup.StartupInfo,&info);
    DeleteProcThreadAttributeList(startup.lpAttributeList);
    if(!created){r.output="Cannot start tool (Windows error "+std::to_string(GetLastError())+")";return r;}
    process.value=info.hProcess;thread.value=info.hThread;
    if(!AssignProcessToJobObject(job.value,process.value)){
        TerminateProcess(process.value,1);WaitForSingleObject(process.value,3000);r.output="Cannot isolate tool process";return r;
    }
    CloseHandle(writePipe.value);writePipe.value=nullptr;
    ResumeThread(thread.value);
    auto drain=[&]{
        DWORD available=0;
        while(PeekNamedPipe(readPipe.value,nullptr,0,nullptr,&available,nullptr) && available>0){
            char buffer[4096];DWORD used=0;
            if(!ReadFile(readPipe.value,buffer,std::min(available,DWORD(sizeof(buffer))),&used,nullptr)||used==0)break;
            append(r,buffer,used);
        }
    };
    for(;;){
        drain();
        if(WaitForSingleObject(process.value,0)==WAIT_OBJECT_0)break;
        r.cancelled=cancel.load();r.timedOut=std::chrono::steady_clock::now()>deadline;
        if(r.cancelled||r.timedOut){TerminateJobObject(job.value,1);WaitForSingleObject(process.value,3000);break;}
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    drain();DWORD code=1;GetExitCodeProcess(process.value,&code);r.exitCode=int(code);
#else
    int pipes[2];
    if(pipe(pipes)!=0){r.output="Cannot create process pipe";return r;}
    auto pipeFailure=[&]{
        close(pipes[0]);close(pipes[1]);
        r.output="Cannot isolate process pipe";return r;
    };
    // A DAW launched by Finder need not have stdin/out/err open. Keep both
    // endpoints out of their way before configuring spawn close actions.
    for(auto& fd:pipes){
        if(fd<=STDERR_FILENO){
            const int replacement=fcntl(fd,F_DUPFD_CLOEXEC,STDERR_FILENO+1);
            if(replacement<0)return pipeFailure();
            close(fd);fd=replacement;
        }else if(fcntl(fd,F_SETFD,FD_CLOEXEC)<0)return pipeFailure();
    }
    if(fcntl(pipes[0],F_SETFL,O_NONBLOCK)<0)return pipeFailure();
    std::vector<char*> argv;
    for(const auto& a:args)argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    posix_spawn_file_actions_t actions;
    if(posix_spawn_file_actions_init(&actions)!=0)return pipeFailure();
    posix_spawnattr_t attr;
    if(posix_spawnattr_init(&attr)!=0){
        posix_spawn_file_actions_destroy(&actions);return pipeFailure();
    }
    short flags=POSIX_SPAWN_SETPGROUP;
   #ifdef __APPLE__
    flags|=POSIX_SPAWN_CLOEXEC_DEFAULT; // Do not leak the host's open files to the helper.
    auto environment=*_NSGetEnviron();
   #else
    auto environment=environ;
   #endif
    int error=posix_spawn_file_actions_adddup2(&actions,pipes[1],STDOUT_FILENO);
    if(!error)error=posix_spawn_file_actions_adddup2(&actions,pipes[1],STDERR_FILENO);
    if(!error)error=posix_spawn_file_actions_addopen(&actions,STDIN_FILENO,"/dev/null",O_RDONLY,0);
    if(!error)error=posix_spawn_file_actions_addclose(&actions,pipes[0]);
    if(!error)error=posix_spawn_file_actions_addclose(&actions,pipes[1]);
    if(!error)error=posix_spawnattr_setflags(&attr,flags);
    if(!error)error=posix_spawnattr_setpgroup(&attr,0);
    pid_t pid=0;
    if(!error)error=posix_spawn(&pid,args[0].c_str(),&actions,&attr,argv.data(),environment);
    posix_spawn_file_actions_destroy(&actions);posix_spawnattr_destroy(&attr);close(pipes[1]);
    if(error){close(pipes[0]);r.output="Cannot start tool (POSIX error "+std::to_string(error)+")";return r;}
    auto drain=[&]{
        // A noisy helper must not starve cancellation or the timeout check.
        char buffer[4096];
        for(int i=0;i<64;++i){
            const auto n=read(pipes[0],buffer,sizeof(buffer));
            if(n<=0)break;
            append(r,buffer,size_t(n));
        }
    };
    int status=0;
    for(;;){
        drain();
        auto state=waitpid(pid,&status,WNOHANG);
        if(state==pid)break;
        if(state<0 && errno!=EINTR){status=-1;break;}
        r.cancelled=cancel.load();r.timedOut=std::chrono::steady_clock::now()>deadline;
        if(r.cancelled||r.timedOut){kill(-pid,SIGKILL);while(waitpid(pid,&status,0)<0 && errno==EINTR){}break;}
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    kill(-pid,SIGKILL);drain();close(pipes[0]);
    if(status>=0 && WIFEXITED(status))r.exitCode=WEXITSTATUS(status);
#endif
    if(r.cancelled||r.timedOut) r.exitCode=-1;
    return r;
}
}
