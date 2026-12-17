# Two source-compatible JUCE 7 fixes for current Clang/libc++ toolchains.
# Applied to the pinned dependency, never to the user's global JUCE installation.
function(beatsling_juce_replace relative before after)
  set(path "${juce_SOURCE_DIR}/${relative}")
  file(READ "${path}" original)
  string(REPLACE "${before}" "${after}" patched "${original}")
  if(NOT patched STREQUAL original)
    file(WRITE "${path}" "${patched}")
  endif()
endfunction()
beatsling_juce_replace("modules/juce_audio_basics/buffers/juce_AudioSampleBuffer.h"
  "std::alignment_of_v<Type>" "alignof(Type)")
beatsling_juce_replace("modules/juce_audio_processors/processors/juce_AudioPluginInstance.h"
  "AudioPluginInstance (const short channelLayoutList[numLayouts][2])"
  "AudioPluginInstance (const short (&channelLayoutList)[numLayouts][2])")
