; Monkey Island 1 Special Edition - Hebrew translation installer
; Installs the Hebrew version resource folders (art, fonts), the modified data
; files (localization\uiText.info, audio\speech.info, hints\monkey1.hints.csv)
; and the Hebrew loader dll (avrt.dll on Windows < 11, version.dll on Windows 11)
; into a vanilla GOG installation.
; A matching uninstaller removes the added folders/files and restores the
; original uiText.info (from the MI1 vanilla install) and speech.info (from the
; MI2 vanilla install).
;
; Hebrew game (source of the translated content):  C:\GOG Games\Monkey Island 1 SE_Heb
; Original game (uninstall reference):            C:\GOG Games\Monkey Island 2 SE

!include "MUI2.nsh"
!include "LogicLib.nsh"

!define SRC_HEB "C:\GOG Games\Monkey Island 1 SE_Heb"
!define DLL_PATH "c:\WS\LucasArtsSpecialEditionsTranslation\HebrewMI1Hook\bin\Win32\Release"
!define DLL_PATH_WIN11 "c:\WS\LucasArtsSpecialEditionsTranslation\HebrewMI1HookWin11\bin\Win32\Release"
!define SRC_EN  "C:\GOG Games\Monkey Island 1 SE"
; Uninstall restores speech.info from the MI2 vanilla install (the reference
; original), and removes the localization folder entirely.
!define SRC_EN_MI2 "C:\GOG Games\Monkey Island 2 SE"

Name "Monkey Island 1 SE - Hebrew Translation"
OutFile "..\output\MI1_Hebrew_Translation_Setup.exe"
InstallDirRegKey HKLM "Software\LucasArts\Monkey Island 1 SE" "InstallDir"
RequestExecutionLevel user
ShowInstDetails show
Unicode true

!define UNINSTALLER_NAME "Uninstall MI1 Hebrew Translation.exe"
!define SETTINGS_REL "LucasArts\The Secret of Monkey Island Special Edition\Settings.ini"

!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "Monkey Island 1 SE Hebrew Translation"
!define MUI_WELCOMEPAGE_TEXT "This installer installs the Hebrew translation for a vanilla GOG Monkey Island 1 Special Edition installation.$\r$\n$\r$\nIt copies the Hebrew resource folders (fonts, art), the translated uiText.info and speech.info, and the Hebrew loader dll (avrt.dll, or version.dll on Windows 11) into your game folder. An uninstaller is also written so you can restore the original English files later."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  InitPluginsDir
FunctionEnd

Function un.onInit
  InitPluginsDir
FunctionEnd

; NSIS calls this automatically whenever the user changes the install directory
; (typing or browsing). Aborting here keeps the "Install" button disabled until
; a folder containing MISE.exe is chosen.
Function .onVerifyInstDir
  IfFileExists "$INSTDIR\MISE.exe" 0 +2
    Return ; valid folder -> button enabled
    Abort ; invalid folder -> button disabled
FunctionEnd

Function VerifyGameFiles
  IfFileExists "$INSTDIR\MISE.exe" +3
    MessageBox MB_ICONSTOP "MISE.exe was not found in:$\n$INSTDIR$\n$\nSelect the Monkey Island 1 Special Edition installation folder."
    Abort
FunctionEnd

Function un.VerifyGameFiles
  IfFileExists "$INSTDIR\MISE.exe" +3
    MessageBox MB_ICONSTOP "MISE.exe was not found in:$\n$INSTDIR"
    Abort
FunctionEnd

; Detects Windows 11 by reading the OS build number from the registry.
; Windows 11 starts at build 22000 (Windows 10 tops out at 19045).
; Uses IntCmp for a real NUMERIC compare because LogicLib's ">=" is a
; lexicographical string compare (e.g. "9999" would wrongly be > "22000").
; Pushes "1" (Windows 11) or "0" (older); $2 is scratch and left clobbered.
Function GetIsWindows11
  Push $0
  Push $1

  StrCpy $1 0 ; $1 = result, default "not Windows 11"
  ReadRegStr $0 HKLM "SOFTWARE\Microsoft\Windows NT\CurrentVersion" "CurrentBuildNumber"
  ${If} $0 != ""
    IntCmp $0 22000 0 isWin11 isWin11 ; signed compare: if $0 >= 22000 -> isWin11
    Goto done
    isWin11:
      StrCpy $1 1
    done:
  ${EndIf}

  StrCpy $2 $1 ; stash result in scratch $2
  Pop $1       ; restore original $1
  Pop $0       ; restore original $0
  Push $2      ; push result for the caller
FunctionEnd

; Sets (creating as needed) %APPDATA%\LucasArts\The Secret of Monkey Island
; Special Edition\Settings.ini so the game runs in Hebrew.
Function SetLanguageHebrew
  ReadEnvStr $0 "APPDATA"
  StrCpy $1 "$0\${SETTINGS_REL}"
  CreateDirectory "$0\LucasArts\The Secret of Monkey Island Special Edition"
  WriteIniStr "$1" "localization" "language" "3"
  DetailPrint "Settings.ini updated: [localization] language=3"
FunctionEnd

; Resets the language back to English (1) in Settings.ini during uninstall.
Function un.SetLanguageEnglish
  ReadEnvStr $0 "APPDATA"
  StrCpy $1 "$0\${SETTINGS_REL}"
  CreateDirectory "$0\LucasArts\The Secret of Monkey Island Special Edition"
  WriteIniStr "$1" "localization" "language" "0"
  DetailPrint "Settings.ini updated: [localization] language=0"
FunctionEnd

Section "Hebrew translation" SecTranslation
  Call VerifyGameFiles

  ; Never abort the whole install because of a single locked/in-use file.
  SetOverwrite try

  DetailPrint "Installing Hebrew art folder..."
  SetOutPath "$INSTDIR\art"
  File /r "${SRC_HEB}\art\*.*"

  DetailPrint "Installing Hebrew fonts folder..."
  SetOutPath "$INSTDIR\fonts"
  File /r "${SRC_HEB}\fonts\*.*"

  DetailPrint "Installing Hebrew ui text..."
  SetOutPath "$INSTDIR\localization"
  File /oname=uiText.info "${SRC_HEB}\localization\uiText.info"

  DetailPrint "Installing Hebrew speech data..."
  SetOutPath "$INSTDIR\audio"
  File /oname=speech.info "${SRC_HEB}\audio\speech.info"

  DetailPrint "Installing Hebrew hints data..."
  SetOutPath "$INSTDIR\hints"
  File /oname=monkey1.hints.csv "${SRC_HEB}\hints\monkey1.hints.csv"

  SetOutPath "$INSTDIR"

  DetailPrint "Detecting Windows version..."
  Call GetIsWindows11
  Pop $0
  ${If} $0 == 1
    DetailPrint "Windows 11 detected - installing Hebrew loader dll (version.dll)..."
    File "${DLL_PATH_WIN11}\version.dll"
  ${Else}
    DetailPrint "Windows 11 not detected - installing Hebrew loader dll (avrt.dll)..."
    File "${DLL_PATH}\avrt.dll"
  ${EndIf}

  DetailPrint "Setting game language to Hebrew..."
  Call SetLanguageHebrew

  DetailPrint "Creating uninstaller..."
  WriteUninstaller "$INSTDIR\${UNINSTALLER_NAME}"

  MessageBox MB_ICONINFORMATION "Hebrew translation installed successfully.$\n$\nAn uninstaller was saved as:$\n$INSTDIR\${UNINSTALLER_NAME}"
SectionEnd

Section "Uninstall"
  Call un.VerifyGameFiles

  DetailPrint "Removing Hebrew art and fonts folders..."
  RMDir /r "$INSTDIR\fonts"
  RMDir /r "$INSTDIR\art"

  DetailPrint "Removing Hebrew loader dlls..."
  Delete "$INSTDIR\avrt.dll"
  Delete "$INSTDIR\version.dll"

    DetailPrint "Removing Hebrew hints data..."
  Delete "$INSTDIR\hints\monkey1.hints.csv"
  RMDir "$INSTDIR\hints" ; only removes it if empty

  DetailPrint "Restoring original uiText.info..."
  SetOutPath "$INSTDIR\localization"
  File /oname=uiText.info "${SRC_EN}\localization\uiText.info"

  DetailPrint "Restoring original speech.info (from MI2 vanilla)..."
  SetOverwrite try
  SetOutPath "$INSTDIR\audio"
  File /oname=speech.info "${SRC_EN_MI2}\audio\speech.info"

  DetailPrint "Resetting game language to English..."
  Call un.SetLanguageEnglish

  Delete "$INSTDIR\${UNINSTALLER_NAME}"
SectionEnd

Function .onInstSuccess
  DetailPrint "Installation complete."
FunctionEnd

; Never let the installer exit silently on failure.
Function .onInstFailed
  MessageBox MB_ICONEXCLAMATION "The installation was not completed.$\n$\nPlease try again."
FunctionEnd
