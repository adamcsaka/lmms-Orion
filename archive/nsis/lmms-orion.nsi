Unicode true
!include "MUI2.nsh"

Name "LMMS Orion v15.6"
OutFile "C:\Users\ahsoka\Downloads\LMMS-Orion-v15.6-setup.exe"
InstallDir "$PROGRAMFILES64\LMMS Orion v15.6"
RequestExecutionLevel admin

!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_LANGUAGE "English"

Section "Install"
	SetOutPath "$INSTDIR"
	File /r "C:\Users\ahsoka\Downloads\LMMS-Orion-v15.6\*.*"
	WriteUninstaller "$INSTDIR\uninstall.exe"
	CreateDirectory "$SMPROGRAMS\LMMS Orion v15.6"
	CreateShortcut "$SMPROGRAMS\LMMS Orion v15.6\LMMS Orion.lnk" "$INSTDIR\lmms.exe"
	CreateShortcut "$DESKTOP\LMMS Orion.lnk" "$INSTDIR\lmms.exe"
SectionEnd

Section "Uninstall"
	Delete "$DESKTOP\LMMS Orion.lnk"
	RMDir /r "$INSTDIR"
	Delete "$SMPROGRAMS\LMMS Orion v15.6\LMMS Orion.lnk"
	RMDir "$SMPROGRAMS\LMMS Orion v15.6"
SectionEnd
