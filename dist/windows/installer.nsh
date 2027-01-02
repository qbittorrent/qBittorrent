Var uninstallerPath

!include "shutdown.nsh"

Section "-hidden"
    ; Page callbacks are skipped during silent installation.
    Call check_instance
    StrCmp $uninstallerPath "" done

    ;Run the uninstaller of the previous install.
    DetailPrint $(inst_unist)
    ClearErrors
    ExecWait '"$uninstallerPath\uninst.exe" /S _?=$uninstallerPath' $0
    ${If} ${Errors}
    ${OrIf} $0 != 0
        SetErrorLevel 1603 # WinError.h: `ERROR_INSTALL_FAILURE`
        Abort
    ${EndIf}
    Delete "$uninstallerPath\uninst.exe"
    RMDir "$uninstallerPath"

    ; The destination may have become busy while the uninstaller ran.
    StrCpy $uninstallerPath ""
    Call check_instance

    done:
SectionEnd


Section $(inst_qbt_req) ;"qBittorrent (required)"
    SectionIn RO

    ; Set output path to the installation directory.
    SetOutPath $INSTDIR
    ; A late lock must not turn into a silently skipped file.
    AllowSkipFiles off
    File "${QBT_DIST_DIR}\qbittorrent.exe"
    File "qt.conf"
    File /nonfatal /r /x "${QBT_DIST_DIR}\qbittorrent.exe" "${QBT_DIST_DIR}\*.*"
    AllowSkipFiles on

    ; Write the installation path into the registry
    WriteRegStr HKLM "Software\qBittorrent" "InstallLocation" "$INSTDIR"

    ; Register qBittorrent as possible default program for .torrent files and magnet links
    WriteRegStr HKLM "Software\qBittorrent\Capabilities" "ApplicationDescription" "A BitTorrent client in Qt"
    WriteRegStr HKLM "Software\qBittorrent\Capabilities" "ApplicationName" "qBittorrent"
    WriteRegStr HKLM "Software\qBittorrent\Capabilities\FileAssociations" ".torrent" "qBittorrent.File.Torrent"
    WriteRegStr HKLM "Software\qBittorrent\Capabilities\UrlAssociations" "magnet" "qBittorrent.Url.Magnet"
    WriteRegStr HKLM "Software\RegisteredApplications" "qBittorrent" "Software\qBittorrent\Capabilities"
    ; Register qBittorrent ProgIDs
    WriteRegStr HKLM "Software\Classes\qBittorrent.File.Torrent" "" "Torrent File"
    WriteRegStr HKLM "Software\Classes\qBittorrent.File.Torrent\DefaultIcon" "" '"$INSTDIR\qbittorrent.exe",1'
    WriteRegStr HKLM "Software\Classes\qBittorrent.File.Torrent\shell\open\command" "" '"$INSTDIR\qbittorrent.exe" "%1"'
    WriteRegStr HKLM "Software\Classes\qBittorrent.Url.Magnet" "" "Magnet URI"
    WriteRegStr HKLM "Software\Classes\qBittorrent.Url.Magnet\DefaultIcon" "" '"$INSTDIR\qbittorrent.exe",1'
    WriteRegStr HKLM "Software\Classes\qBittorrent.Url.Magnet\shell\open\command" "" '"$INSTDIR\qbittorrent.exe" "%1"'

    WriteRegStr HKLM "Software\Classes\.torrent" "Content Type" "application/x-bittorrent"
    WriteRegStr HKLM "Software\Classes\magnet" "" "URL:Magnet URI"
    WriteRegStr HKLM "Software\Classes\magnet" "Content Type" "application/x-magnet"
    WriteRegStr HKLM "Software\Classes\magnet" "URL Protocol" ""

    System::Call 'shell32::SHChangeNotify(i ${SHCNE_ASSOCCHANGED}, i ${SHCNF_IDLIST}, p 0, p 0)'

    ; Write the uninstall keys for Windows
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\qBittorrent" "DisplayName" "qBittorrent"
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\qBittorrent" "UninstallString" '"$INSTDIR\uninst.exe"'
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\qBittorrent" "DisplayIcon" '"$INSTDIR\qbittorrent.exe",0'
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\qBittorrent" "Publisher" "The qBittorrent project"
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\qBittorrent" "URLInfoAbout" "https://www.qbittorrent.org"
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\qBittorrent" "DisplayVersion" "${QBT_VERSION}"
    WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\qBittorrent" "NoModify" 1
    WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\qBittorrent" "NoRepair" 1
    WriteUninstaller "uninst.exe"
    ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
    IntFmt $0 "0x%08X" $0
    WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\qBittorrent" "EstimatedSize" "$0"
SectionEnd

; Optional section (can be disabled by the user)
Section /o $(inst_desktop) ;"Create Desktop Shortcut"
    CreateShortCut "$DESKTOP\qBittorrent.lnk" "$INSTDIR\qbittorrent.exe"
SectionEnd

Section $(inst_startmenu) ;"Create Start Menu Shortcut"
    CreateDirectory "$SMPROGRAMS\qBittorrent"
    CreateShortCut "$SMPROGRAMS\qBittorrent\qBittorrent.lnk" "$INSTDIR\qbittorrent.exe"
    CreateShortCut "$SMPROGRAMS\qBittorrent\$(inst_uninstall_link_description).lnk" "$INSTDIR\uninst.exe"
SectionEnd

Section /o $(inst_startup) ;"Start qBittorrent on Windows startup"
    !insertmacro UAC_AsUser_Call Function inst_startup_user ${UAC_SYNCREGISTERS}|${UAC_SYNCOUTDIR}|${UAC_SYNCINSTDIR}
SectionEnd

Function inst_startup_user
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "qBittorrent" '"$INSTDIR\qbittorrent.exe"'
FunctionEnd

Section $(inst_firewall)
    DetailPrint $(inst_firewallinfo)
    nsisFirewallW::AddAuthorizedApplication "$INSTDIR\qbittorrent.exe" "qBittorrent"
SectionEnd

Section $(inst_pathlimit) ;"Disable Windows path length limit (260 character MAX_PATH limitation, requires Windows 10 1607 or later)"
    WriteRegDWORD HKLM "SYSTEM\CurrentControlSet\Control\FileSystem" "LongPathsEnabled" 1
SectionEnd

;--------------------------------

Function .onInit
    !insertmacro ElevateUAC "installer"
    !insertmacro MUI_LANGDLL_DISPLAY

    !insertmacro AdjustRegistryView

    ${IfNot} ${AtLeastWaaS} 1809 ; Windows 10 (1809) / Windows Server 2019. Min supported version by Qt6
        MessageBox MB_OK|MB_ICONEXCLAMATION $(inst_requires_win10) /SD IDOK
        SetErrorLevel 1654 # WinError.h: `ERROR_INSTALL_REJECTED`
        Abort
    ${EndIf}

    ${IfNot} ${RunningX64}
        MessageBox MB_OK|MB_ICONEXCLAMATION $(inst_requires_64bit) /SD IDOK
        SetErrorLevel 1654 # WinError.h: `ERROR_INSTALL_REJECTED`
        Abort
    ${EndIf}

    ; check installer and current system architecture
    ${If} "${QBT_CPU_ARCH}" == "arm64"
    ${AndIf} ${IsNativeAMD64}  ; installing arm64 binary on x64
        MessageBox MB_OK|MB_ICONEXCLAMATION $(inst_arch_mismatch_arm64_on_x64) /SD IDOK
        SetErrorLevel 1654 # WinError.h: `ERROR_INSTALL_REJECTED`
        Abort
    ${EndIf}

    ;Search if qBittorrent is already installed.
    FindFirst $0 $1 "$INSTDIR\uninst.exe"
    FindClose $0
    StrCmp $1 "" done

    ;Copy old value to var so we can call the correct uninstaller
    StrCpy $uninstallerPath $INSTDIR

    ;Inform the user
    MessageBox MB_OKCANCEL|MB_ICONINFORMATION $(inst_uninstall_question) /SD IDOK IDOK done
    Quit

    done:
FunctionEnd

Function PageFinishRun
    ; Disable the Finish button before invoking UAC_AsUser_ExecShell.
    ; UAC.dll pumps window messages while waiting for the outer process to
    ; finish ShellExecuteEx; without disabling IDOK, a second click/activation
    ; re-enters PageFinishRun, corrupts UAC.dll's single-slot IPC events, and
    ; leaves a blank unresponsive window.
    Push $0
    GetDlgItem $0 $HWNDPARENT 1 ; IDOK (Finish button)
    EnableWindow $0 0
    Pop $0

    !insertmacro UAC_AsUser_ExecShell "" "$INSTDIR\qbittorrent.exe" "" "" ""
FunctionEnd

Function .onInstSuccess
    SetErrorLevel 0
FunctionEnd
