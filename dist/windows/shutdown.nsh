; Check the actual files first. A portable copy running elsewhere is irrelevant.
; $0 = executable path, $R0 = zero only if absent or writable.
Function check_executable
    ; GENERIC_WRITE | DELETE, no sharing, OPEN_EXISTING. Never truncate the file.
    System::Call 'kernel32::CreateFileW(w r0, i 0x40010000, i 0, p 0, i 3, i 0, p 0) p .r1 ?e'
    Pop $R0
    ${If} $1 == "error"
        StrCpy $R0 1
    ${ElseIf} $1 <> -1
        System::Call 'kernel32::CloseHandle(p r1)'
        StrCpy $R0 0
    ${ElseIf} $R0 == 2 ; ERROR_FILE_NOT_FOUND
    ${OrIf} $R0 == 3 ; ERROR_PATH_NOT_FOUND
        StrCpy $R0 0
    ${Else}
        StrCpy $R0 1
    ${EndIf}
FunctionEnd

; Find one process using the exact image path in $0. Keep the handle open
; across the prompt and the shutdown request. $3 = PID, $4 = handle.
Function find_instance
    StrCpy $4 0
    System::Call 'kernel32::CreateToolhelp32Snapshot(i 2, i 0) p .r1 ?e' ; TH32CS_SNAPPROCESS
    Pop $R0
    ${IfThen} $1 = -1 ${|} Return ${|}

    ; PROCESSENTRY32W in the 32-bit NSIS process.
    System::Call '*(i 556, i, i, p, i, i, i, i, i, &w260) p .r2'
    System::Call 'kernel32::Process32FirstW(p r1, p r2) i .r5 ?e'
    Pop $R0
    ${While} $5 != 0
        System::Call '*$2(i, i, i .r3, p, i, i, i, i, i, &w260 .r6)'
        ${If} $6 == "qbittorrent.exe"
            ; SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION
            System::Call 'kernel32::OpenProcess(i 0x101000, i 0, i r3) p .r4 ?e'
            Pop $R0
            StrCmp $4 0 done

            System::Call 'kernel32::QueryFullProcessImageNameW(p r4, i 0, w .r6, *i ${NSIS_MAX_STRLEN}) i .r5 ?e'
            Pop $R0
            ${If} $5 != 0
                System::Call 'kernel32::CompareStringOrdinal(w r6, i -1, w r0, i -1, i 0) i .r5 ?e'
                Pop $R0
            ${EndIf}
            ${If} $5 == 2 ; CSTR_EQUAL
                StrCpy $R0 0
                Goto done
            ${EndIf}
            System::Call 'kernel32::CloseHandle(p r4)'
            StrCpy $4 0
            StrCmp $5 0 done
        ${EndIf}

        System::Call 'kernel32::Process32NextW(p r1, p r2) i .r5 ?e'
        Pop $R0
    ${EndWhile}
    ${IfThen} $R0 == 18 ${|} StrCpy $R0 0 ${|} ; ERROR_NO_MORE_FILES

    done:
    System::Free $2
    System::Call 'kernel32::CloseHandle(p r1)'
FunctionEnd

; Run as the user who launched setup. $3 and $5 identify the process
; even if it exits while the prompt is open. Return the RM status in $6.
Function request_shutdown_user
    System::Call 'kernel32::OpenProcess(i 0x1000, i 0, i r3) p .r1'
    StrCmp $1 0 done
    System::Call 'advapi32::OpenProcessToken(p r1, i 8, *p .r2) i .r7' ; TOKEN_QUERY
    System::Call 'kernel32::CloseHandle(p r1)'
    StrCmp $7 0 done

    ; Compare TokenSessionId and TokenUser with GetCurrentProcessToken() (-4).
    StrCpy $R1 0
    System::Call 'advapi32::GetTokenInformation(p -4, i 12, *i .r8, i 4, *i) i .r7'
    StrCmp $7 0 closeToken
    System::Call 'advapi32::GetTokenInformation(p r2, i 12, *i .r9, i 4, *i) i .r7'
    StrCmp $7 0 closeToken
    StrCmp $8 $9 0 closeToken

    ; TOKEN_USER followed by a SID (SECURITY_MAX_SID_SIZE = 68).
    System::Alloc 76
    Pop $8
    System::Alloc 76
    Pop $9
    System::Call 'advapi32::GetTokenInformation(p -4, i 1, p r8, i 76, *i) i .r7'
    StrCmp $7 0 freeUsers
    System::Call 'advapi32::GetTokenInformation(p r2, i 1, p r9, i 76, *i) i .r7'
    StrCmp $7 0 freeUsers
    System::Call '*$8(p .r0)'
    System::Call '*$9(p .r1)'
    System::Call 'advapi32::EqualSid(p r0, p r1) i .R1'

    freeUsers:
    System::Free $8
    System::Free $9
    closeToken:
    System::Call 'kernel32::CloseHandle(p r2)'
    StrCmp $R1 1 0 done

    System::Call '"$SYSDIR\rstrtmgr.dll"::RmStartSession(*i .r1, i 0, w .r2) i .r6'
    StrCmp $6 0 0 done
    ; Register only this RM_UNIQUE_PROCESS, never every user of the file.
    System::Call '*(i r3, l r5) p .r2'
    System::Call '"$SYSDIR\rstrtmgr.dll"::RmRegisterResources(i r1, i 0, p 0, i 1, p r2, i 0, p 0) i .r6'
    System::Free $2
    ${If} $6 == 0
        ; Let Qt handle the session-end request. Never set RmForceShutdown.
        System::Call '"$SYSDIR\rstrtmgr.dll"::RmShutdown(i r1, i 0, p 0) i .r6'
    ${EndIf}
    System::Call '"$SYSDIR\rstrtmgr.dll"::RmEndSession(i r1)'
    done:
FunctionEnd

Function check_instance
    check:
    ${If} $uninstallerPath != ""
    ${AndIf} $uninstallerPath S!= $INSTDIR
        StrCpy $0 "$uninstallerPath\qbittorrent.exe"
        Call check_executable
        StrCmp $R0 0 0 busy
    ${EndIf}
    StrCpy $0 "$INSTDIR\qbittorrent.exe"
    Call check_executable
    StrCmp $R0 0 done

    busy:
    ; InstallDirRegKey may have supplied a trailing backslash.
    GetFullPathName $6 "$0"
    StrCmp $6 "" fileError
    StrCpy $0 $6
    Call find_instance
    StrCmp $R0 0 0 otherError
    StrCmp $4 0 fileError
    IfSilent manual
    MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 $(inst_request_shutdown) /SD IDNO IDNO manual

    DetailPrint $(inst_wait_for_exit)
    System::Call 'kernel32::GetProcessTimes(p r4, *l .r5, *l, *l, *l) i .r6'
    StrCmp $6 0 manual
    ; Never use a handle returned by the unelevated process.
    Push $4
    StrCpy $6 -1
    !insertmacro UAC_AsUser_Call Function request_shutdown_user ${UAC_SYNCREGISTERS}
    Pop $4

    ; Allow another minute for large sessions, even if Restart Manager
    ; stopped waiting first (ERROR_FAIL_SHUTDOWN).
    StrCpy $7 0
    ${If} $6 == 0
    ${OrIf} $6 == 351
        StrCpy $7 60000
    ${EndIf}
    System::Call 'kernel32::WaitForSingleObject(p r4, i r7) i .r6 ?e'
    Pop $R0
    System::Call 'kernel32::CloseHandle(p r4)'
    StrCmp $6 0 check
    StrCmp $6 258 stillRunning otherError ; WAIT_TIMEOUT

    manual:
    System::Call 'kernel32::CloseHandle(p r4)'
    stillRunning:
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION $(inst_warning) /SD IDCANCEL IDRETRY check
    SetErrorLevel 15618 # WinError.h: `ERROR_PACKAGES_IN_USE`
    Abort

    fileError:
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION $(^FileError_NoIgnore) /SD IDCANCEL IDRETRY check
    Goto failed

    otherError:
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "$(inst_findproc_other_error) $R0" /SD IDCANCEL IDRETRY check
    failed:
    SetErrorLevel 1603 # WinError.h: `ERROR_INSTALL_FAILURE`
    Abort

    done:
FunctionEnd
