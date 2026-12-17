!include "FileFunc.nsh"

Function DownloadUpstreamHelper
  IfSilent silent consent
  consent:
    MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "$(helperConsent)" /SD IDNO IDYES allowed
    Goto denied
  silent:
    ${GetParameters} $R9
    ${GetOptionsS} $R9 "/DOWNLOADYTDLP=" $R8
    IfErrors denied
    StrCmpS $R8 "YES" allowed denied
  denied:
    SetErrorLevel 2
    Abort
  allowed:
    InitPluginsDir
    SetOutPath "$PLUGINSDIR"
    ClearErrors
    File /oname=fetch-upstream.exe "${ONLINE_FETCHER}"
    IfErrors failed
    DetailPrint "$(helperDownloading)"
    nsExec::ExecToStack /TIMEOUT=200000 '"$PLUGINSDIR\fetch-upstream.exe"'
    Pop $R8
    Pop $R9
    StrCmp $R8 "0" verified failed
  verified:
    IfFileExists "$PLUGINSDIR\yt-dlp.ready" done failed
  failed:
    MessageBox MB_ICONSTOP "$(helperFailed)" /SD IDOK
    SetErrorLevel 3
    Abort
  done:
FunctionEnd

Function CommitUpstreamHelper
  ; Use the target filesystem for the temporary copy so the final rename is
  ; atomic, including when a custom VST3 folder is on a different drive.
  System::Call 'kernel32::GetCurrentProcessId() i .r4'
  StrCpy $5 "$INSTDIR\BeatSling.vst3\Contents\Resources\tools\yt-dlp-$4.tmp"
  StrCpy $6 "$INSTDIR\BeatSling.vst3\Contents\Resources\tools\yt-dlp.exe"
  System::Call 'kernel32::CopyFileW(w "$PLUGINSDIR\yt-dlp.ready", w r5, i 1) i .r7'
  IntCmp $7 0 failed
  System::Call 'kernel32::MoveFileExW(w r5, w r6, i 9) i .r7'
  IntCmp $7 0 cleanup
  ClearErrors
  Return
  cleanup:
    Delete "$5"
  failed:
    SetErrors
FunctionEnd
