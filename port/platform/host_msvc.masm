; Stage 5's MSVC x64 build only (stage2.py --msvc, docs/port.md), MASM: what mingw's libgcc gave the objects that clang
; compiles for the mingw triple (the game C and the platform files with the game's headers), and MSVC's runtime
; doesn't have.

.code

; ___chkstk_ms: a function whose frame is larger than a page probes it first, a page at a time from the top, so the
; stack's guard page grows it in order (rax: the frame's size; every register kept), as libgcc's
___chkstk_ms PROC
    push rcx
    push rax
    cmp rax, 1000h
    lea rcx, [rsp+24]
    jb probe_last
probe_page:
    sub rcx, 1000h
    or qword ptr [rcx], 0
    sub rax, 1000h
    cmp rax, 1000h
    ja probe_page
probe_last:
    sub rcx, rax
    or qword ptr [rcx], 0
    pop rax
    pop rcx
    ret
___chkstk_ms ENDP

END
