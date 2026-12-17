; Use the NSIS stock Windows pages. No custom controls, colors, or fonts.
!include "ClassicStrings.nsh"
Icon "${SETUP_ICON}"
UninstallIcon "${SETUP_ICON}"
XPStyle on
ManifestDPIAware true
ShowInstDetails nevershow
ShowUninstDetails nevershow
AutoCloseWindow false
BrandingText " "

PageEx directory
  DirText "$(directoryText)"
  PageCallbacks "" "" CheckDirectory
PageExEnd
PageEx instfiles
  CompletedText "$(scan)"
PageExEnd
UninstPage uninstConfirm
PageEx un.instfiles
  CompletedText "$(removed)"
PageExEnd
