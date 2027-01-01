Unicode true
Name "${APP_NAME}"
OutFile "..\..\build\dist\whatsrey-windows-x86_64-setup.exe"
InstallDir "$LOCALAPPDATA\Programs\${APP_NAME}"
RequestExecutionLevel user

Page instfiles
UninstPage instfiles

Function .onInit
    ; Keep installation and recursive cleanup confined to the per-user app dir.
    StrCpy $INSTDIR "$LOCALAPPDATA\Programs\${APP_NAME}"
FunctionEnd

Section "Install"
    SetOutPath "$INSTDIR"
    File /r "..\..\build\dist\windows\*"
    SetOutPath "$INSTDIR\bin"
    ExecWait '"$INSTDIR\bin\gdk-pixbuf-query-loaders.exe" --update-cache' $0
    IfErrors cache_error
    StrCmp $0 0 cache_ready
cache_error:
    SetErrorLevel 1
    Abort "Gagal menyiapkan loader gambar."
cache_ready:
    ExecWait '"$INSTDIR\bin\seed_emoji.exe" "$INSTDIR\bin\assets\emojis.tsv"'
    WriteUninstaller "$INSTDIR\uninstall.exe"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}.lnk" "$INSTDIR\bin\whatsrey.exe"
SectionEnd

Section "Uninstall"
    Delete "$SMPROGRAMS\${APP_NAME}.lnk"
    Delete "$INSTDIR\README.md"
    Delete "$INSTDIR\uninstall.exe"
    RMDir /r "$INSTDIR\bin"
    RMDir /r "$INSTDIR\lib"
    RMDir /r "$INSTDIR\share"
    RMDir /r "$INSTDIR\licenses"
    RMDir "$INSTDIR"
SectionEnd
