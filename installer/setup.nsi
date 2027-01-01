Unicode true
SetCompressor /SOLID lzma
!include MUI2.nsh
!include WinVer.nsh
!include FileFunc.nsh
; Aanroepen via bouw.sh: -DVERSIE=x.y.z -DBOUW=<map met Boekletter.exe en pdfium.dll>
Var Bijwerken
!define SLEUTEL "Software\Microsoft\Windows\CurrentVersion\Uninstall\Boekletter"
Name "Boekletter"
Caption "Boekletter installeren"
BrandingText " "
OutFile "${BOUW}/Boekletter-Setup.exe"
RequestExecutionLevel user   ; alleen voor deze gebruiker: geen beheerderswachtwoord nodig
InstallDir "$LOCALAPPDATA\Programs\Boekletter"
VIProductVersion ${VERSIE}.0
VIAddVersionKey ProductName "Boekletter"
VIAddVersionKey FileDescription "Boekletter installeren"
VIAddVersionKey FileVersion "${VERSIE}.0"
VIAddVersionKey LegalCopyright ""
!define MUI_ICON ../src/boekletter.ico
!define MUI_UNICON ../src/boekletter.ico
!define MUI_WELCOMEFINISHPAGE_BITMAP zijkant.bmp
!define MUI_FINISHPAGE_TITLE "Boekletter is klaar voor gebruik"
!define MUI_FINISHPAGE_TEXT "Op het bureaublad staat nu het pictogram Boekletter.$\r$\n$\r$\nKlik hieronder op Voltooien."
!define MUI_FINISHPAGE_RUN "$INSTDIR\Boekletter.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Boekletter nu openen"
!insertmacro MUI_PAGE_INSTFILES
!define MUI_PAGE_CUSTOMFUNCTION_PRE NaBijwerken
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Dutch"

!macro SluitEerst
  opnieuw:
  FindWindow $0 "BoekletterVenster"
  ${If} $0 <> 0
    MessageBox MB_OKCANCEL|MB_ICONINFORMATION "Sluit eerst Boekletter en klik dan op OK." /SD IDCANCEL IDOK opnieuw
    Abort
  ${EndIf}
!macroend

Function .onInit
  ${IfNot} ${AtLeastWin7}
    MessageBox MB_OK|MB_ICONSTOP "Boekletter werkt op Windows 7 of nieuwer." /SD IDOK
    Abort
  ${EndIf}
  ; /BIJWERKEN: gestart door Boekletter zelf, dat zich nu afsluit.
  StrCpy $Bijwerken 0
  ${GetParameters} $1
  ClearErrors
  ${GetOptions} $1 "/BIJWERKEN" $2
  ${IfNot} ${Errors}
    StrCpy $Bijwerken 1
    StrCpy $3 0
    ${Do}
      FindWindow $0 "BoekletterVenster"
      ${If} $0 = 0
        ${ExitDo}
      ${EndIf}
      Sleep 250
      IntOp $3 $3 + 1
    ${LoopUntil} $3 >= 60
    Sleep 700  ; het programma mag zijn bestanden nog loslaten
  ${EndIf}
  !insertmacro SluitEerst
FunctionEnd
Function NaBijwerken
  ${If} $Bijwerken = 1
    Exec '"$INSTDIR\Boekletter.exe"'
    Abort  ; geen laatste scherm nodig
  ${EndIf}
FunctionEnd
Function un.onInit
  !insertmacro SluitEerst
FunctionEnd

Section
  SetOutPath "$INSTDIR"
  File ${BOUW}/Boekletter.exe
  File ${BOUW}/pdfium.dll
  Delete "$INSTDIR\oudedruk.traineddata"  ; van de vorige versie
  File ../data/gotisch.traineddata
  File ../data/romein.traineddata
  File ../data/woorden.txt
  File ../data/handleiding.txt
  File ../data/licenties.txt
  WriteUninstaller "$INSTDIR\Verwijderen.exe"
  CreateShortcut "$DESKTOP\Boekletter.lnk" "$INSTDIR\Boekletter.exe"
  CreateDirectory "$SMPROGRAMS\Boekletter"
  CreateShortcut "$SMPROGRAMS\Boekletter\Boekletter.lnk" "$INSTDIR\Boekletter.exe"
  CreateShortcut "$SMPROGRAMS\Boekletter\Handleiding.lnk" "$INSTDIR\handleiding.txt"
  WriteRegStr HKCU "${SLEUTEL}" "DisplayName" "Boekletter"
  WriteRegStr HKCU "${SLEUTEL}" "DisplayVersion" "${VERSIE}"
  WriteRegStr HKCU "${SLEUTEL}" "DisplayIcon" "$INSTDIR\Boekletter.exe"
  WriteRegStr HKCU "${SLEUTEL}" "UninstallString" '"$INSTDIR\Verwijderen.exe"'
  WriteRegDWORD HKCU "${SLEUTEL}" "NoModify" 1
  WriteRegDWORD HKCU "${SLEUTEL}" "NoRepair" 1
SectionEnd

Section Uninstall
  ; De gemaakte teksten blijven staan.
  DeleteRegKey HKCU "Software\Boekletter"
  Delete "$INSTDIR\Boekletter.exe"
  Delete "$INSTDIR\pdfium.dll"
  Delete "$INSTDIR\gotisch.traineddata"
  Delete "$INSTDIR\romein.traineddata"
  Delete "$INSTDIR\woorden.txt"
  Delete "$INSTDIR\handleiding.txt"
  Delete "$INSTDIR\licenties.txt"
  Delete "$INSTDIR\Verwijderen.exe"
  RMDir "$INSTDIR"
  RMDir /r "$LOCALAPPDATA\Boekletter-werk"
  Delete "$DESKTOP\Boekletter.lnk"
  Delete "$SMPROGRAMS\Boekletter\Boekletter.lnk"
  Delete "$SMPROGRAMS\Boekletter\Handleiding.lnk"
  RMDir "$SMPROGRAMS\Boekletter"
  DeleteRegKey HKCU "${SLEUTEL}"
SectionEnd
