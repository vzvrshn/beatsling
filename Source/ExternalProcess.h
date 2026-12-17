#pragma once
#include <atomic>
#include <string>
#include <vector>
namespace beatsling {
struct ProcessResult {
    int exitCode=-1;
    std::string output;
    bool cancelled=false,timedOut=false;
};
ProcessResult runProcess(const std::vector<std::string>& arguments,int timeoutMs,const std::atomic<bool>& cancel);
}
