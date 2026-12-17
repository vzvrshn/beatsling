Unicode true
!include "LogicLib.nsh"
!include "x64.nsh"

!ifndef OUTPUT_EXE
  !error "Build with packaging/windows/build_setup.py"
!endif

; Visible product name and version are supplied by the builder. Keep the
; BeatSling identity is separate from other plug-ins on disk and in the registry.
!ifdef TEST_MODE
  !define REG_HIVE HKCU
  !define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\BeatSling.VST3.Test"
  RequestExecutionLevel user
!else
  !define REG_HIVE HKLM
  !define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\BeatSling.VST3.x64"
  RequestExecutionLevel admin
!endif

Name "${PRODUCT}"
Caption "${PRODUCT}"
OutFile "${OUTPUT_EXE}"
InstallDir "$COMMONFILES64\VST3"
SetCompressor /SOLID lzma
CRCCheck on
VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=1033 "ProductName" "${PRODUCT}"
VIAddVersionKey /LANG=1033 "FileDescription" "${PRODUCT} VST3 for Windows x64"
VIAddVersionKey /LANG=1033 "CompanyName" "BeatSling"
VIAddVersionKey /LANG=1033 "LegalCopyright" "BeatSling contributors"
VIAddVersionKey /LANG=1033 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=1033 "ProductVersion" "${VERSION}"
!include "ClassicUI.nsh"
!ifdef ONLINE_FETCHER
  !include "OnlineHelper.nsh"
!endif

; Don't relocate an existing installation silently (duplicate VST3 IDs in hosts).
Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "$(platform)" /SD IDOK
    SetErrorLevel 1
    Abort
  ${EndIf}
  SetRegView 64
  ReadRegStr $0 ${REG_HIVE} "${UNINSTALL_KEY}" "InstallLocation"
  ${If} $0 != ""
    ${If} $INSTDIR == "$COMMONFILES64\VST3"
      StrCpy $INSTDIR $0
    ${EndIf}
  ${EndIf}
FunctionEnd

Function CheckLocation
  ReadRegStr $0 ${REG_HIVE} "${UNINSTALL_KEY}" "InstallLocation"
  ${If} $0 != ""
  ${AndIf} $0 != $INSTDIR
    MessageBox MB_ICONEXCLAMATION "$(duplicate)" /SD IDOK
    SetErrorLevel 1
    Abort
  ${EndIf}
FunctionEnd

Function CheckDirectory
  Call CheckLocation
  ${If} $INSTDIR != "$COMMONFILES64\VST3"
  ${AndIf} $INSTDIR != "$PROGRAMFILES64\VST3"
    MessageBox MB_ICONINFORMATION|MB_OKCANCEL "$(warning)" /SD IDOK IDOK use_selected
    Abort
    use_selected:
  ${EndIf}
  SetErrorLevel 0
FunctionEnd

Section "BeatSling VST3"
  ; Guard destination in silent installs too.
  Call CheckLocation
  !ifdef ONLINE_FETCHER
    Call DownloadUpstreamHelper
  !endif
  SetOverwrite on
  ClearErrors
  !include "${INSTALL_FILES}"
  IfErrors failed
  !ifdef ONLINE_FETCHER
    Call CommitUpstreamHelper
    IfErrors failed
  !endif
  WriteUninstaller "$INSTDIR\BeatSling.vst3\Contents\Resources\Uninstall BeatSling.exe"
  IfErrors failed
  WriteRegStr ${REG_HIVE} "${UNINSTALL_KEY}" "DisplayName" "${PRODUCT} VST3 (x64)"
  WriteRegStr ${REG_HIVE} "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr ${REG_HIVE} "${UNINSTALL_KEY}" "Publisher" "BeatSling"
  WriteRegStr ${REG_HIVE} "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr ${REG_HIVE} "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\BeatSling.vst3\Contents\Resources\Uninstall BeatSling.exe"'
  WriteRegStr ${REG_HIVE} "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\BeatSling.vst3\Contents\Resources\Uninstall BeatSling.exe" /S'
  WriteRegDWORD ${REG_HIVE} "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD ${REG_HIVE} "${UNINSTALL_KEY}" "NoRepair" 1
  WriteRegDWORD ${REG_HIVE} "${UNINSTALL_KEY}" "EstimatedSize" ${PAYLOAD_KIB}
  IfErrors failed
  Goto done
  failed:
    MessageBox MB_ICONSTOP "$(writeError)" /SD IDOK
    SetErrorLevel 1
    Abort
  done:
SectionEnd

Function un.onInit
  SetRegView 64
  ReadRegStr $0 ${REG_HIVE} "${UNINSTALL_KEY}" "InstallLocation"
  ${If} $0 == ""
    SetErrorLevel 1
    Abort
  ${EndIf}
  StrCpy $INSTDIR $0
FunctionEnd

Section "Uninstall"
  SetOutPath "$TEMP"
  ClearErrors
  !include "${UNINSTALL_FILES}"
  ; Directory cleanup may intentionally leave folders that contain extra data.
  ClearErrors
  Delete "$INSTDIR\BeatSling.vst3\Contents\Resources\Uninstall BeatSling.exe"
  IfErrors failed
  RMDir "$INSTDIR\BeatSling.vst3\Contents\Resources"
  RMDir "$INSTDIR\BeatSling.vst3\Contents"
  RMDir "$INSTDIR\BeatSling.vst3"
  DeleteRegKey ${REG_HIVE} "${UNINSTALL_KEY}"
  Goto done
  failed:
    MessageBox MB_ICONSTOP "$(deleteError)" /SD IDOK
    SetErrorLevel 1
    Abort
  done:
SectionEnd
