/*
 * hebrew_mi1_hook.c
 * ----------------------------------------------------------------------------
 * 32-bit x86 Proxy DLL (version.dll) for Monkey Island 1: SE (MISE.exe).
 *
 * THE THREE PATCHES REPLICATED HERE (were translate_mi1.cmd python steps):
 *   1. apply_mi1_verbline_rtl.py
 *      Reverse the 4 component strings of the sentence line (verb / obj1 /
 *      prep / obj2) so Hebrew RTL reads left-to-right from the right.
 *      Hook site : 0x0047C3DB  (builder tail-jump `jmp 0x497CE0`)
 *      Component inserter : 0x00497CE0
 *   2. apply_mi1_merge_to_object.py
 *      Glue the proclitic preposition (lamed "to" / bet "in") onto its
 *      object by deleting the space before it.
 *      Hook site : 0x0048590B  (inside FUN_0x00485900)
 *      Return    : 0x00485910
 *   3. apply_mi1_dynamic_text_translate.py
 *      Translate dynamic-numbered phrases ("N pieces of eight") and the actor
 *      tooltip "Guybrush" at draw time.
 *      Hook site : 0x00485900  (start of FUN_0x00485900, 8 stolen bytes)
 *      Return    : 0x00485908
 *
 * BUILDS AS 32-BIT "version.dll".  Each version.dll export is a naked thunk
 * that tail-JMPs into the real system version.dll (dynamic proxying).  The
 * Hebrew hooks run on a worker thread started from DllMain so DLL load never
 * blocks the game.
 */

/* Disable MSVC's "unsafe function" errors for strcpy/strlen etc. */
#define _CRT_SECURE_NO_WARNINGS

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

/* ------------------------------------------------------------------------- */
/* Config: addresses you must confirm in YOUR unpacked MISE.exe              */
/* ========================================================================= */
#define REVERSAL_HOOK      0x0047C3DB   /* builder tail-jump site (5 bytes)  */
#define COMPONENT_INSERTER 0x00497CE0   /* word/verb inserter (tail target)  */
#define MERGE_HOOK         0x0048590B   /* merge hook site (5 bytes)         */
#define MERGE_RETURN       0x00485910   /* resume after merge hook           */
#define DYNTEXT_HOOK       0x00485900   /* dynamic-translate hook (8 bytes)  */
#define DYNTEXT_RETURN     0x00485908   /* resume after dyntext hook         */

/* Screen buffer VAs (fixed game globals).  slot2 = prep, slot3 = obj2. */
#define SCN_VERB 0x0056FB30
#define SCN_OBJ1 0x0056FB70
#define SCN_PREP 0x0056FBF0
#define SCN_OBJ2 0x0056FBB0

/* Proclitic preposition font code bytes to glue onto the object. */
#define LAMED_CODE 0xEA
#define BET_CODE   0xE5
void* CALL_PATCH1_OFFSET = (void*)0x497CE0;

/* ========================================================================= */
/* SECTION 1 - DYNAMIC PROXY LAYER (stand-in for the system version.dll)     */
/* ========================================================================= */

static BOOL PathAppendW(wchar_t* out, const wchar_t* dir,
                        DWORD cap, const wchar_t* file) {
    size_t d = wcslen(dir);
    size_t f = wcslen(file);
    if (d + 1 + f + 1 > cap) return FALSE;
    memcpy(out, dir, d * sizeof(wchar_t));
    out[d] = L'\\';
    memcpy(out + d + 1, file, (f + 1) * sizeof(wchar_t));
    return TRUE;
}

static BOOL GetSystemDllPath(wchar_t* out, DWORD cap) {
    if (!out || cap < 1) return FALSE;

    wchar_t sysDir[MAX_PATH];
    DWORD   len = 0;

    HMODULE hKernel = GetModuleHandleW(L"kernel32.dll");
    typedef UINT(WINAPI *fnGetSysWow64)(LPWSTR, UINT);
    fnGetSysWow64 pGetSysWow64 = NULL;
    if (hKernel) {
        pGetSysWow64 = (fnGetSysWow64)GetProcAddress(
            hKernel, "GetSystemWow64DirectoryW");
    }
    if (pGetSysWow64) {
        len = pGetSysWow64(sysDir, MAX_PATH);
    }
    if (len == 0 || len >= MAX_PATH) {
        len = GetSystemDirectoryW(sysDir, MAX_PATH);
    }
    if (len == 0 || len >= MAX_PATH) return FALSE;

    return PathAppendW(out, sysDir, cap, L"avrt.dll");
}

static HMODULE g_hRealAvrt = NULL;

#define EXPORT_STR2(x) #x
#define EXPORT_STR(x)  EXPORT_STR2(x)

#define DEFINE_AVRT_PROXY(exportname)                                        \
    static FARPROC pfn_##exportname = NULL;                                     \
    __declspec(naked) void exportname##_fwd(void) {                             \
        __asm { jmp dword ptr [pfn_##exportname] }                              \
    }                                                                           \
    __pragma(comment(linker, "/export:" EXPORT_STR(exportname)                  \
                             "=_" EXPORT_STR(exportname) "_fwd"))

DEFINE_AVRT_PROXY(AvCreateTaskIndex)
DEFINE_AVRT_PROXY(AvQuerySystemResponsiveness)
DEFINE_AVRT_PROXY(AvQueryTaskIndexValue)
DEFINE_AVRT_PROXY(AvRevertMmThreadCharacteristics)
DEFINE_AVRT_PROXY(AvRtCreateThreadOrderingGroup)
DEFINE_AVRT_PROXY(AvRtCreateThreadOrderingGroupExA)
DEFINE_AVRT_PROXY(AvRtCreateThreadOrderingGroupExW)
DEFINE_AVRT_PROXY(AvRtDeleteThreadOrderingGroup)
DEFINE_AVRT_PROXY(AvRtJoinThreadOrderingGroup)
DEFINE_AVRT_PROXY(AvRtLeaveThreadOrderingGroup)
DEFINE_AVRT_PROXY(AvRtWaitOnThreadOrderingGroup)
DEFINE_AVRT_PROXY(AvSetMmMaxThreadCharacteristicsA)
DEFINE_AVRT_PROXY(AvSetMmMaxThreadCharacteristicsW)
DEFINE_AVRT_PROXY(AvSetMmThreadCharacteristicsA)
DEFINE_AVRT_PROXY(AvSetMmThreadCharacteristicsW)
DEFINE_AVRT_PROXY(AvSetMmThreadPriority)
DEFINE_AVRT_PROXY(AvSetMultimediaMode)
DEFINE_AVRT_PROXY(AvTaskIndexYield)
DEFINE_AVRT_PROXY(AvTaskIndexYieldCancel)
DEFINE_AVRT_PROXY(AvThreadOpenTaskIndex)



static BOOL InitAvrtProxy(void) {
    wchar_t realPath[MAX_PATH];
    if (!GetSystemDllPath(realPath, MAX_PATH)) {
        return FALSE;
    }
    g_hRealAvrt = LoadLibraryW(realPath);
    if (!g_hRealAvrt) {
        return FALSE;
    }
#define BIND_AVRT_PROXY(exportname) do {                                    \
        pfn_##exportname = GetProcAddress(g_hRealAvrt, #exportname);        \
    } while (0)
    BIND_AVRT_PROXY(AvCreateTaskIndex);
    BIND_AVRT_PROXY(AvQuerySystemResponsiveness);
    BIND_AVRT_PROXY(AvQueryTaskIndexValue);
    BIND_AVRT_PROXY(AvRevertMmThreadCharacteristics);
    BIND_AVRT_PROXY(AvRtCreateThreadOrderingGroup);
    BIND_AVRT_PROXY(AvRtCreateThreadOrderingGroupExA);
    BIND_AVRT_PROXY(AvRtCreateThreadOrderingGroupExW);
    BIND_AVRT_PROXY(AvRtDeleteThreadOrderingGroup);
    BIND_AVRT_PROXY(AvRtJoinThreadOrderingGroup);
    BIND_AVRT_PROXY(AvRtLeaveThreadOrderingGroup);
    BIND_AVRT_PROXY(AvRtWaitOnThreadOrderingGroup);
    BIND_AVRT_PROXY(AvSetMmMaxThreadCharacteristicsA);
    BIND_AVRT_PROXY(AvSetMmMaxThreadCharacteristicsW);
    BIND_AVRT_PROXY(AvSetMmThreadCharacteristicsA);
    BIND_AVRT_PROXY(AvSetMmThreadCharacteristicsW);
    BIND_AVRT_PROXY(AvSetMmThreadPriority);
    BIND_AVRT_PROXY(AvSetMultimediaMode);
    BIND_AVRT_PROXY(AvTaskIndexYield);
    BIND_AVRT_PROXY(AvTaskIndexYieldCancel);
    BIND_AVRT_PROXY(AvThreadOpenTaskIndex);
#undef BIND_AVRT_PROXY
    return TRUE;
}

/* ========================================================================= */
/* SECTION 2 - Common hooking helpers                                        */
/* ========================================================================= */

/* Patch a 5-byte relative JMP at `site` (0xE9 rel32) to `targetVA`. */
static void PatchJmp5(DWORD site, DWORD_PTR targetVA) {
    BYTE* p = (BYTE*)(DWORD_PTR)site;
    DWORD oldProtect;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &oldProtect)) return;
    p[0] = 0xE9;
    *(long*)(p + 1) = (long)((DWORD_PTR)targetVA - (site + 5));
    VirtualProtect(p, 5, oldProtect, &oldProtect);
}

/* Patch an 8-byte window (JMP rel32 + 3 NOPs). */
static void PatchJmp8(DWORD site, DWORD_PTR targetVA) {
    BYTE* p = (BYTE*)(DWORD_PTR)site;
    DWORD oldProtect;
    if (!VirtualProtect(p, 8, PAGE_EXECUTE_READWRITE, &oldProtect)) return;
    p[0] = 0xE9;
    *(long*)(p + 1) = (long)((DWORD_PTR)targetVA - (site + 5));
    p[5] = 0x90; p[6] = 0x90; p[7] = 0x90;
    VirtualProtect(p, 8, oldProtect, &oldProtect);
}

/* ========================================================================= */
/* SECTION 3 - PATCH 1: Sentence-line component-order reversal (RTL)         */
/* ========================================================================= */

/* The 4 component buffer VAs in screen order.  Referenced by symbol in the
   naked ReversalCave below (MSVC resolves the relocation). */
static const DWORD screenBufs[4] = { SCN_VERB, SCN_OBJ1, SCN_PREP, SCN_OBJ2 };

__declspec(naked) void ReversalCave(void) {
    __asm {
        /* 1) finish building the 4th component (calls inserter, returns).
           EAX is caller-saved scratch here; an indirect call keeps the
           register/stack state the builder set up for the inserter. */
        call dword ptr[CALL_PATCH1_OFFSET]

        pushad
        pushfd

        /* ebx = M = leading non-empty component count (screen order). */
        xor ebx, ebx
        mov eax, dword ptr [screenBufs + 0]
        cmp byte ptr [eax], 0
        je  mdone
        inc ebx
        mov eax, dword ptr [screenBufs + 4]
        cmp byte ptr [eax], 0
        je  mdone
        inc ebx
        mov eax, dword ptr [screenBufs + 8]
        cmp byte ptr [eax], 0
        je  mdone
        inc ebx
        mov eax, dword ptr [screenBufs + 12]
        cmp byte ptr [eax], 0
        je  mdone
        inc ebx
    mdone:

        /* reverse first M 64-byte blocks: i=ecx=0, j=edx=M-1 */
        xor ecx, ecx               /* i = 0 */
        lea edx, [ebx - 1]         /* j = M-1 */
    sloop:
        cmp ecx, edx
        jge sdone
        mov esi, dword ptr [screenBufs + ecx*4]
        mov edi, dword ptr [screenBufs + edx*4]
        push ecx
        push edx
        mov ecx, 16                /* 64 bytes = 16 dwords */
    b64:
        mov eax, dword ptr [esi]
        mov ebp, dword ptr [edi]
        mov dword ptr [edi], eax
        mov dword ptr [esi], ebp
        add esi, 4
        add edi, 4
        dec ecx
        jnz b64
        pop edx
        pop ecx
        inc ecx
        dec edx
        jmp sloop
    sdone:
        popfd
        popad
        ret                        /* returns to the builder's caller */
    }
}

/* ========================================================================= */
/* SECTION 4 - PATCH 2: Merge proclitic preposition onto its object          */
/* ========================================================================= */

__declspec(naked) void MergeCave(void) {
    __asm {
        pushad
        pushfd
        mov esi, edi            /* esi = scan pointer, edi = string base */
    mscan:
        mov al, byte ptr [esi]
        test al, al
        jz  mdone_scan
        cmp al, 0x20            /* want pattern 0x20 <prep> 0x20 */
        jne mnext
        mov al, byte ptr [esi + 1]
        cmp al, LAMED_CODE
        je  mchk2
        cmp al, BET_CODE
        jne mnext
    mchk2:
        cmp byte ptr [esi + 2], 0x20
        jne mnext
        /* match: [esi]=space, [esi+1]=prep, [esi+2]=space.
           shift [esi+1..] left by one byte over the leading space. */
        mov edx, esi            /* dst = esi (overwrite leading space) */
        lea ecx, [esi + 1]      /* src = esi+1 */
    mshift:
        mov al, byte ptr [ecx]
        test al, al
        jz  mpad                /* reached terminator -> pad */
        mov byte ptr [edx], al
        inc edx
        inc ecx
        jmp mshift
    mpad:
        mov byte ptr [edx], 0x20  /* fill vacated slot; keep old NUL */
        jmp mscan
    mnext:
        inc esi
        jmp mscan
    mdone_scan:
        popfd
        popad
        /* restore the two original instructions we hijacked */
        cmp dword ptr [esp + 0x44], ebp
        push esi
        /* absolute jump back into the game (register-indirect) */
        mov eax, MERGE_RETURN
        jmp eax
    }
}

/* ========================================================================= */
/* SECTION 5 - PATCH 3: Dynamic-numbered-phrase translation at draw time     */
/* ========================================================================= */

static const char* DynamicTranslateC(const char* str);   /* forward decl */

__declspec(naked) void DynamicTranslateCave(void) {
    __asm {
        pushad
        pushfd
        push edi               /* arg: string base */
        call DynamicTranslateC
        add  esp, 4
        popfd
        popad
        /* restore the 8 stolen bytes of FUN_0x00485900 */
        sub esp, 0x34
        push ebx
        mov ebx, dword ptr [esp + 0x3C]
        /* absolute jump back into the game (register-indirect) */
        mov eax, DYNTEXT_RETURN
        jmp eax
    }
}

/* English keys. */
#define PIECES_EN_LEN   15   /* "pieces of eight" */
#define PIECE_EN_LEN    14   /* "piece of eight" */
#define GUYBRUSH_LEN     8   /* "Guybrush" */
#define OTIS_LEN     4   /* "Otis" */
#define LENS_LEN  4   /* "lens" */

static const char PIECES_EN[]   = "pieces of eight";
static const char PIECE_EN[]    = "piece of eight";
static const char GUYBRUSH_EN[] = "Guybrush";
static const char OTIS_EN[] = "Otis";
static const char LENS_EN[] = "lens";

/* Real (non-padded) Hebrew payload byte-lengths. */
#define HEB_PLURAL_SZ    10
#define HEB_SINGULAR_SZ  11

/* Hebrew (reversed-for-LTR) payloads -- byte-for-byte identical to
   apply_mi1_dynamic_text_translate.py. */
static const BYTE enc_plural_heb[HEB_PLURAL_SZ] = {
    0xE6, 0xF1, 0xC7, 0x20, 0xE1, 0xCD, 0xEB, 0xE5, 0xE9, 0xD1
};
static const BYTE enc_singular_heb[HEB_SINGULAR_SZ] = {
    0xE6, 0xF1, 0xC7, 0x20, 0xEA, 0xE0, 0x20, 0xEB, 0xE5, 0xE9, 0xD1
};
static const BYTE enc_guybrush_heb[GUYBRUSH_LEN] = {
    0x20, 0xEB, 0xE5, 0xBA, 0xE0, 0xD2, 0xDF, 0xE5
};
static const BYTE enc_otis_heb[OTIS_LEN] = {
    0xDF, 0xCC, 0xF1, 0xC0
};
static const BYTE enc_lens_heb[LENS_LEN] = {
    0xC6, 0xE0, 0xC5, 0xEB
};

/* Pre-encoded (reversed-for-LTR) Hebrew byte strings, byte-for-byte identical
   to apply_mi1_dynamic_text_translate.py HEB_PLURAL / HEB_SINGULAR /
   GUYBRUSH_HEB.  Shorter than the English keys; LocalizeShiftPad() mirrors the
   Python cave: it writes the Hebrew, then LEFT-SHIFTS the trailing text flush
   against it (the `lea esi,[edi + PLURAL_PAD]` trick) and finally re-fills the
   reclaimed tail slots with SPACEs so the total byte count and the fixed NUL
   position are preserved. */

/* Localize an engLen English key at `start` to a shorter hebLen Hebrew payload,
   exactly like apply_mi1_dynamic_text_translate.py's PASS1/PASS2 assembly:
     "pieces of eight"(15)  -> 10 Hebrew bytes + left-shift + pad tail
     "piece of eight" (14)  -> 11 Hebrew bytes + left-shift + pad tail
   The engine draws this text with a FIXED length (see the merge patch notes:
   "the draw renders a fixed count, so a shorter string exposes the terminating
   NUL as a bogus glyph").  Therefore we must NOT shorten the line.  Instead:

     * write hebLen Hebrew bytes at `start`
       -> match_start .. match_start+hebLen-1
     * dst = start+hebLen, src = start+engLen
     * shift (copy) the text that FOLLOWED the English key leftwards so it sits
       flush right after the Hebrew  -- the "collapsing" step
     * finally write (engLen-hebLen) SPACEs at `dst` (the slots just before the
       ORIGINAL NUL).  The NUL never moves, so strlen()/cached draw count and
       the fixed-distance glyph reader all stay consistent and never render a
       NUL/box or a stale tail byte over the following word.
   Because we shifted the follow-on text flush first, these pad spaces sit only
   at the very end of the line -- there is no gap inserted *between* the Hebrew
   and the word that follows it. */
static void LocalizeShiftPad(BYTE* start, int engLen,
                             const BYTE* heb, int hebLen) {
    int k;
    for (k = 0; k < hebLen; k++) start[k] = heb[k];   /* Hebrew letters */

    {
        BYTE* dst       = start + hebLen;   /* start; advanced by the shift    */
        const BYTE* src = start + engLen;   /* text right after the key        */
        while (*src != 0) {                 /* LEFT-SHIFT tail flush to Hebrew */
            *dst = *src;
            ++src;
            ++dst;
        }
        /* Reclaim the (engLen-hebLen) freed bytes with SPACE, keeping the NUL:
           dst now sits exactly (engLen-hebLen) bytes before the original NUL. */
        k = engLen - hebLen;
        while (k-- > 0) { *dst = 0x20; ++dst; }
    }
}

static const char* DynamicTranslateC(const char* str) {
    size_t slen = strnlen(str, 1024);
    
    /* Move the encoded timestamp label from the beginning to the end. */
    static const BYTE timestamp_label[] = {
        0x3A, 0xBF, 0xC9, 0xE0, 0xD1, 0x20, 0xEC, 0xD1, 0xC8
    };
    const size_t timestamp_label_len = sizeof(timestamp_label);
    if (slen >= timestamp_label_len + 1 &&
        memcmp(str, timestamp_label, timestamp_label_len) == 0 &&
        str[timestamp_label_len] == ' ') {
        char* mutable_str = (char*)str;
        size_t remainder_len = slen - timestamp_label_len - 1;

        memmove(mutable_str,
            mutable_str + timestamp_label_len + 1,
            remainder_len + 1);
        mutable_str[remainder_len] = ' ';
        memcpy(mutable_str + remainder_len + 1,
            timestamp_label,
            timestamp_label_len);
        return str;
    }

    /* Move the encoded percentage label from the beginning to the end. */
    static const BYTE percentage_label[] = {
        0x3A, 0xC6, 0xD1, 0xEA, 0xE0, 0xC6, 0x20, 0xC8, 0xCD, 0xC9, 0xC0
    };
    const size_t percentage_label_len = sizeof(percentage_label);
    if (slen >= percentage_label_len + 1 &&
        memcmp(str, percentage_label, percentage_label_len) == 0 &&
        str[percentage_label_len] == ' ') {
        char* mutable_str = (char*)str;
        size_t remainder_len = slen - percentage_label_len - 1;

        memmove(mutable_str,
            mutable_str + percentage_label_len + 1,
            remainder_len + 1);
        mutable_str[remainder_len] = ' ';
        memcpy(mutable_str + remainder_len + 1,
            percentage_label,
            percentage_label_len);
        return str;
    }

    if (slen >= PIECES_EN_LEN) {
        for (size_t i = 0; i + PIECES_EN_LEN <= slen; i++) {
            if (str[i] == 'p' && memcmp(str + i, PIECES_EN, PIECES_EN_LEN) == 0) {
                int leftOk  = (i == 0) || str[i - 1] == ' ';
                char after  = (i + PIECES_EN_LEN < slen) ? str[i + PIECES_EN_LEN] : 0;
                int rightOk = (after == 0 || after == ' ');
                if (leftOk && rightOk) {
                    /* If there's a numeric token immediately before the phrase
                       (e.g. "480 pieces of eight ..."), move that number to
                       appear after the Hebrew phrase so the rendered order
                       becomes "מטבעות כסף 480 ..." rather than keeping the
                       number at the start. */
                    size_t num_start = 0, num_len = 0;
                    if (i >= 2 && str[i - 1] == ' ') {
                        int j = (int)i - 2;
                        while (j >= 0 && isdigit((unsigned char)str[j])) j--;
                        if (j != (int)i - 2) {
                            size_t candidate_start = (size_t)(j + 1);
                            /* ensure the number is a separate token (preceded by
                               start or a space) so we don't grab digits that are
                               glued to a word */
                            if (candidate_start == 0 || str[candidate_start - 1] == ' ') {
                                num_start = candidate_start;
                                num_len = (size_t)((int)i - 1 - (int)num_start);
                            }
                        }
                    }

                    if (num_len > 0) {
                        /* extract number */
                        char numbuf[64];
                        if (num_len >= sizeof(numbuf)) num_len = sizeof(numbuf) - 1;
                        memcpy(numbuf, str + num_start, num_len);
                        numbuf[num_len] = '\0';

                        /* remove "<number><space>" by sliding the rest left */
                        size_t shift = num_len + 1; /* digits + the space */
                        size_t slen_now = strnlen(str, 1024);
                        /* move including terminating NUL */
                        memmove((char*)str + num_start, (char*)str + i, slen_now - i + 1);

                        /* phrase now lives at new index */
                        size_t new_i = num_start;

                        /* replace English phrase with Hebrew and shift tail */
                        LocalizeShiftPad((BYTE*)(str + new_i),
                                         PIECES_EN_LEN,
                                         enc_plural_heb,
                                         HEB_PLURAL_SZ);

                        /* insert the number after the Hebrew phrase, ensuring a
                           single space before and after the number */
                        size_t insert_pos = new_i + HEB_PLURAL_SZ;
                        size_t cur_len = strnlen(str, 1024);
                        int has_leading_space = (insert_pos > 0 && ((char*)str)[insert_pos - 1] == ' ');
                        int has_trailing_space = (insert_pos < cur_len && ((char*)str)[insert_pos] == ' ');
                        char insertbuf[16];
                        size_t ins_len;
                        /* Build insertbuf with exactly one space before and after
                           the number, avoiding duplicates if spaces already exist
                           around the insertion point. */
                        if (has_leading_space) {
                            /* no leading space */
                            if (has_trailing_space) {
                                /* no trailing space */
                                if (num_len >= sizeof(insertbuf)) num_len = sizeof(insertbuf) - 1;
                                memcpy(insertbuf, numbuf, num_len);
                                insertbuf[num_len] = '\0';
                                ins_len = num_len;
                            } else {
                                /* add trailing space only */
                                if (num_len + 1 >= sizeof(insertbuf)) num_len = sizeof(insertbuf) - 2;
                                memcpy(insertbuf, numbuf, num_len);
                                insertbuf[num_len] = ' ';
                                insertbuf[num_len + 1] = '\0';
                                ins_len = num_len + 1;
                            }
                        } else {
                            /* need leading space */
                            if (has_trailing_space) {
                                /* add leading space only */
                                if (num_len + 1 >= sizeof(insertbuf)) num_len = sizeof(insertbuf) - 2;
                                insertbuf[0] = ' ';
                                memcpy(insertbuf + 1, numbuf, num_len);
                                insertbuf[num_len + 1] = '\0';
                                ins_len = num_len + 1;
                            } else {
                                /* add both leading and trailing spaces */
                                if (num_len + 2 >= sizeof(insertbuf)) num_len = sizeof(insertbuf) - 3;
                                insertbuf[0] = ' ';
                                memcpy(insertbuf + 1, numbuf, num_len);
                                insertbuf[num_len + 1] = ' ';
                                insertbuf[num_len + 2] = '\0';
                                ins_len = num_len + 2;
                            }
                        }
                        size_t tail_bytes = cur_len - insert_pos + 1; /* include NUL */
                        memmove((char*)str + insert_pos + ins_len, (char*)str + insert_pos, tail_bytes);
                        memcpy((char*)str + insert_pos, insertbuf, ins_len);

                        printf("[+] MI1 dyntext: replaced 'pieces of eight' (moved number)\n");
                        return str;
                    } else {
                        LocalizeShiftPad((BYTE*)(str + i),
                                         PIECES_EN_LEN,
                                         enc_plural_heb,
                                         HEB_PLURAL_SZ);
                        printf("[+] MI1 dyntext: replaced 'pieces of eight'\n");
                        return str;
                    }
                }
            }
        }
    }
    if (slen >= PIECE_EN_LEN) {
        for (size_t i = 0; i + PIECE_EN_LEN <= slen; i++) {
            if (str[i] == 'p' && memcmp(str + i, PIECE_EN, PIECE_EN_LEN) == 0) {
                int leftOk  = (i == 0) || str[i - 1] == ' ';
                char after  = (i + PIECE_EN_LEN < slen) ? str[i + PIECE_EN_LEN] : 0;
                int rightOk = (after == 0 || after == ' ');
                if (leftOk && rightOk) {
                    /* Handle numeric prefix as with plural: move any number that
                       immediately precedes the phrase to after the Hebrew word. */
                    size_t num_start = 0, num_len = 0;
                    if (i >= 2 && str[i - 1] == ' ') {
                        int j = (int)i - 2;
                        while (j >= 0 && isdigit((unsigned char)str[j])) j--;
                        if (j != (int)i - 2) {
                            size_t candidate_start = (size_t)(j + 1);
                            if (candidate_start == 0 || str[candidate_start - 1] == ' ') {
                                num_start = candidate_start;
                                num_len = (size_t)((int)i - 1 - (int)num_start);
                            }
                        }
                    }

                    if (num_len > 0) {
                        char numbuf[64];
                        if (num_len >= sizeof(numbuf)) num_len = sizeof(numbuf) - 1;
                        memcpy(numbuf, str + num_start, num_len);
                        numbuf[num_len] = '\0';

                        size_t slen_now = strnlen(str, 1024);
                        memmove((char*)str + num_start, (char*)str + i, slen_now - i + 1);

                        size_t new_i = num_start;
                        LocalizeShiftPad((BYTE*)(str + new_i),
                                         PIECE_EN_LEN,
                                         enc_singular_heb,
                                         HEB_SINGULAR_SZ);

                        /* insert the number after the Hebrew singular phrase */
                        size_t insert_pos = new_i + HEB_SINGULAR_SZ;
                        size_t cur_len = strnlen(str, 1024);
                        int has_leading_space = (insert_pos > 0 && ((char*)str)[insert_pos - 1] == ' ');
                        int has_trailing_space = (insert_pos < cur_len && ((char*)str)[insert_pos] == ' ');
                        char insertbuf[16];
                        size_t ins_len;
                        /* Build insertbuf with exactly one space before and after
                           the number, avoiding duplicates if spaces already exist
                           around the insertion point. */
                        if (has_leading_space) {
                            /* no leading space */
                            if (has_trailing_space) {
                                /* no trailing space */
                                if (num_len >= sizeof(insertbuf)) num_len = sizeof(insertbuf) - 1;
                                memcpy(insertbuf, numbuf, num_len);
                                insertbuf[num_len] = '\0';
                                ins_len = num_len;
                            } else {
                                /* add trailing space only */
                                if (num_len + 1 >= sizeof(insertbuf)) num_len = sizeof(insertbuf) - 2;
                                memcpy(insertbuf, numbuf, num_len);
                                insertbuf[num_len] = ' ';
                                insertbuf[num_len + 1] = '\0';
                                ins_len = num_len + 1;
                            }
                        } else {
                            /* need leading space */
                            if (has_trailing_space) {
                                /* add leading space only */
                                if (num_len + 1 >= sizeof(insertbuf)) num_len = sizeof(insertbuf) - 2;
                                insertbuf[0] = ' ';
                                memcpy(insertbuf + 1, numbuf, num_len);
                                insertbuf[num_len + 1] = '\0';
                                ins_len = num_len + 1;
                            } else {
                                /* add both leading and trailing spaces */
                                if (num_len + 2 >= sizeof(insertbuf)) num_len = sizeof(insertbuf) - 3;
                                insertbuf[0] = ' ';
                                memcpy(insertbuf + 1, numbuf, num_len);
                                insertbuf[num_len + 1] = ' ';
                                insertbuf[num_len + 2] = '\0';
                                ins_len = num_len + 2;
                            }
                        }
                        size_t tail_bytes = cur_len - insert_pos + 1; /* include NUL */
                        memmove((char*)str + insert_pos + ins_len, (char*)str + insert_pos, tail_bytes);
                        memcpy((char*)str + insert_pos, insertbuf, ins_len);

                        printf("[+] MI1 dyntext: replaced 'piece of eight' (moved number)\n");
                        return str;
                    } else {
                        LocalizeShiftPad((BYTE*)(str + i),
                                         PIECE_EN_LEN,
                                         enc_singular_heb,
                                         HEB_SINGULAR_SZ);
                        printf("[+] MI1 dyntext: replaced 'piece of eight'\n");
                        return str;
                    }
                }
            }
        }
    }
    if (slen >= GUYBRUSH_LEN) {
        for (size_t i = 0; i + GUYBRUSH_LEN <= slen; i++) {
            if (str[i] == 'G' && memcmp(str + i, GUYBRUSH_EN, GUYBRUSH_LEN) == 0) {
                int leftOk  = (i == 0) || str[i - 1] == ' ';
                char after  = (i + GUYBRUSH_LEN < slen) ? str[i + GUYBRUSH_LEN] : 0;
                int rightOk = (after == 0 || after == ' ');
                if (leftOk && rightOk) {
                    BYTE* p = (BYTE*)(str + i);
                    memcpy(p, enc_guybrush_heb, GUYBRUSH_LEN);
                    printf("[+] MI1 dyntext: replaced 'Guybrush'\n");
                    return str;
                }
            }
        }
    }

    if (slen >= OTIS_LEN) {
        for (size_t i = 0; i + OTIS_LEN <= slen; i++) {
            if (str[i] == 'O' && memcmp(str + i, OTIS_EN, OTIS_LEN) == 0) {
                int leftOk = (i == 0) || str[i - 1] == ' ';
                char after = (i + OTIS_LEN < slen) ? str[i + OTIS_LEN] : 0;
                int rightOk = (after == 0 || after == ' ');
                if (leftOk && rightOk) {
                    BYTE* p = (BYTE*)(str + i);
                    memcpy(p, enc_otis_heb, OTIS_LEN);
                    printf("[+] MI1 dyntext: replaced 'Otis'\n");
                    return str;
                }
            }
        }
    }

    if (slen >= LENS_LEN) {
        for (size_t i = 0; i + LENS_LEN <= slen; i++) {
            if (str[i] == 'l' && memcmp(str + i, LENS_EN, LENS_LEN) == 0) {
                int leftOk = (i == 0) || str[i - 1] == ' ';
                char after = (i + LENS_LEN < slen) ? str[i + LENS_LEN] : 0;
                int rightOk = (after == 0 || after == ' ');
                if (leftOk && rightOk) {
                    BYTE* p = (BYTE*)(str + i);
                    memcpy(p, enc_lens_heb, LENS_LEN);
                    printf("[+] MI1 dyntext: replaced 'lens'\n");
                    return str;
                }
            }
        }
    }

    /* If the string contains game-encoded (high-bit) glyphs and a standalone
   1..3-digit number appears early, move that number two words to the right.
   Example:
     "ê 480 æñÇ áÍëåéÑ ìá " -> "ê æñÇ áÍëåéÑ 480 ìá " */
    int has_high = 0;
    for (size_t _i = 0; _i < slen; ++_i) {
        if (((unsigned char)str[_i]) & 0x80) { has_high = 1; break; }
    }

    if (has_high) {
        size_t num_start = 0, num_len = 0;
        for (size_t i = 0; i < slen; ++i) {
            if (isdigit((unsigned char)str[i])) {
                size_t j = i;
                while (j < slen && isdigit((unsigned char)str[j])) ++j;
                size_t len = j - i;
                if (len >= 1 && len <= 5) {
                    char before = (i == 0) ? 0 : str[i - 1];
                    char after = (j < slen) ? str[j] : 0;
                    if ((i == 0 || before == ' ') && (after == ' ')) {
                        num_start = i;
                        num_len = len;
                        break;
                    }
                }
                i = j;
            }
        }

        if (num_len > 0) {
            /* Find the insertion point two words after the number. */
            size_t insert_pos = num_start + num_len;
            size_t words_moved = 0;
            while (insert_pos < slen && str[insert_pos] == ' ')
                ++insert_pos;
            while (words_moved < 2 && insert_pos < slen) {
                while (insert_pos < slen && str[insert_pos] != ' ')
                    ++insert_pos;
                ++words_moved;
                while (insert_pos < slen && str[insert_pos] == ' ')
                    ++insert_pos;
            }

            if (words_moved == 2) {
                char numbuf[8];
                if (num_len >= sizeof(numbuf)) num_len = sizeof(numbuf) - 1;
                memcpy(numbuf, str + num_start, num_len);
                numbuf[num_len] = '\0';

                /* remove "<space><number>" from original place */
                size_t removal_start = (num_start == 0) ? 0 : (num_start - 1);
                size_t removal_len = num_len + ((num_start == 0) ? 0 : 1);
                size_t slen_now = strnlen(str, 1024);
                memmove((char*)str + removal_start,
                    (char*)str + removal_start + removal_len,
                    slen_now - (removal_start + removal_len) + 1);

                /* adjust insertion position if earlier removal shifted buffer */
                if (removal_start < insert_pos) insert_pos -= removal_len;

                /* insert the number at the target position, ensuring exactly
                   one space before and one after the number */
                size_t cur_len = strnlen(str, 1024);
                /* check if there's already a space immediately before
                   the insertion point (after removal) */
                int has_leading_space = (insert_pos > 0 && ((char*)str)[insert_pos - 1] == ' ');
                int has_trailing_space = (insert_pos < cur_len && ((char*)str)[insert_pos] == ' ');
                char insertbuf[16];
                size_t ins_len;
                /* Build insertbuf with exactly one space before and after
                   the number, avoiding duplicates if spaces already exist
                   around the insertion point. */
                if (has_leading_space) {
                    /* no leading space */
                    if (has_trailing_space) {
                        /* no trailing space */
                        if (num_len >= sizeof(insertbuf)) num_len = sizeof(insertbuf) - 1;
                        memcpy(insertbuf, numbuf, num_len);
                        insertbuf[num_len] = '\0';
                        ins_len = num_len;
                    }
                    else {
                        /* add trailing space only */
                        if (num_len + 1 >= sizeof(insertbuf)) num_len = sizeof(insertbuf) - 2;
                        memcpy(insertbuf, numbuf, num_len);
                        insertbuf[num_len] = ' ';
                        insertbuf[num_len + 1] = '\0';
                        ins_len = num_len + 1;
                    }
                }
                else {
                    /* need leading space */
                    if (has_trailing_space) {
                        /* add leading space only */
                        if (num_len + 1 >= sizeof(insertbuf)) num_len = sizeof(insertbuf) - 2;
                        insertbuf[0] = ' ';
                        memcpy(insertbuf + 1, numbuf, num_len);
                        insertbuf[num_len + 1] = '\0';
                        ins_len = num_len + 1;
                    }
                    else {
                        /* add both leading and trailing spaces */
                        if (num_len + 2 >= sizeof(insertbuf)) num_len = sizeof(insertbuf) - 3;
                        insertbuf[0] = ' ';
                        memcpy(insertbuf + 1, numbuf, num_len);
                        insertbuf[num_len + 1] = ' ';
                        insertbuf[num_len + 2] = '\0';
                        ins_len = num_len + 2;
                    }
                }

                size_t tail_bytes = cur_len - insert_pos + 1; /* include NUL */
                memmove((char*)str + insert_pos + ins_len,
                    (char*)str + insert_pos,
                    tail_bytes);
                memcpy((char*)str + insert_pos, insertbuf, ins_len);
            }
        }
    }
    return str;
}

/* ========================================================================= */
/* SECTION 6 - Install / remove the three in-memory hooks                    */
/* ========================================================================= */

static int  g_hooksInstalled = 0;
static BYTE g_savedReversal[5];
static BYTE g_savedMerge[5];
static BYTE g_savedDyntext[8];

static void InstallHooks(void) {
    /* Patch 1: reversal (5 bytes at 0x0047C3DB) */
    {
        BYTE* p = (BYTE*)(DWORD_PTR)REVERSAL_HOOK;
        memcpy(g_savedReversal, p, 5);
        if (p[0] == 0xE9) {
            long origRel = *(long*)(p + 1);
            DWORD target = (REVERSAL_HOOK + 5) + origRel;
            if (target == COMPONENT_INSERTER) {
                PatchJmp5(REVERSAL_HOOK, (DWORD_PTR)ReversalCave);
                printf("[+] MI1 hook: sentence-line RTL reversal installed @ 0x%08X\n",
                       (DWORD)REVERSAL_HOOK);
            } else {
                printf("[!] MI1 hook: reversal target 0x%08X != 0x%08X - skipping\n",
                       (DWORD)target, (DWORD)COMPONENT_INSERTER);
            }
        } else {
            printf("[!] MI1 hook: reversal site not a JMP - skipping\n");
        }
    }

    /* Patch 2: merge (5 bytes at 0x0048590B) */
    {
        BYTE* p = (BYTE*)(DWORD_PTR)MERGE_HOOK;
        memcpy(g_savedMerge, p, 5);
        if (p[0] == 0x39 && p[1] == 0x6C && p[2] == 0x24 &&
            p[3] == 0x44 && p[4] == 0x56) {
            PatchJmp5(MERGE_HOOK, (DWORD_PTR)MergeCave);
            printf("[+] MI1 hook: lamed/bet merge installed @ 0x%08X\n",
                   (DWORD)MERGE_HOOK);
        } else {
            printf("[!] MI1 hook: merge site bytes unexpected - skipping\n");
        }
    }

    /* Patch 3: dynamic translate (8 bytes at 0x00485900) */
    {
        BYTE* p = (BYTE*)(DWORD_PTR)DYNTEXT_HOOK;
        memcpy(g_savedDyntext, p, 8);
        if (p[0] == 0x83 && p[1] == 0xEC && p[2] == 0x34 &&
            p[3] == 0x53 && p[4] == 0x8B && p[5] == 0x5C &&
            p[6] == 0x24 && p[7] == 0x3C) {
            PatchJmp8(DYNTEXT_HOOK, (DWORD_PTR)DynamicTranslateCave);
            printf("[+] MI1 hook: dynamic-phrase translate installed @ 0x%08X\n",
                   (DWORD)DYNTEXT_HOOK);
        } else {
            printf("[!] MI1 hook: dyntext site bytes unexpected - skipping\n");
        }
    }

    g_hooksInstalled = 1;
}

static void RemoveHooks(void) {
    if (!g_hooksInstalled) return;

    {
        DWORD oldProtect;
        BYTE* p = (BYTE*)(DWORD_PTR)REVERSAL_HOOK;
        if (VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &oldProtect)) {
            memcpy(p, g_savedReversal, 5);
            VirtualProtect(p, 5, oldProtect, &oldProtect);
        }
    }
    {
        DWORD oldProtect;
        BYTE* p = (BYTE*)(DWORD_PTR)MERGE_HOOK;
        if (VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &oldProtect)) {
            memcpy(p, g_savedMerge, 5);
            VirtualProtect(p, 5, oldProtect, &oldProtect);
        }
    }
    {
        DWORD oldProtect;
        BYTE* p = (BYTE*)(DWORD_PTR)DYNTEXT_HOOK;
        if (VirtualProtect(p, 8, PAGE_EXECUTE_READWRITE, &oldProtect)) {
            memcpy(p, g_savedDyntext, 8);
            VirtualProtect(p, 8, oldProtect, &oldProtect);
        }
    }
    g_hooksInstalled = 0;
}

/* ========================================================================= */
/* SECTION 7 - Entry point                                                    */
/* ========================================================================= */

static DWORD WINAPI HookWorkerThread(LPVOID lpParam) {
    (void)lpParam;
    InstallHooks();
    printf("[+] HebrewMI1Hook: hooks installed\n");
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(hModule);
        int console_ok = 0;
        //if (AttachConsole(ATTACH_PARENT_PROCESS) || AllocConsole()) {
        /*if (AllocConsole()) {
            FILE* fp;
            if (freopen_s(&fp, "CONOUT$", "w", stdout) == 0 &&
                freopen_s(&fp, "CONOUT$", "w", stderr) == 0) {
                setvbuf(stdout, NULL, _IONBF, 0);
                setvbuf(stderr, NULL, _IONBF, 0);
                SetConsoleTitleA("HebrewMI1Hook Console");
                console_ok = 1;
            }
        }
        if (!console_ok) {
            MessageBoxA(NULL,
                        "HebrewMI1Hook: Could not create or attach a console for printf output.\n"
                        "This usually means the target process has no visible desktop or lacks the"
                        "required privileges.",
                        "HebrewMI1Hook",
                        MB_OK | MB_ICONWARNING);
        } else {
            printf("[+] HebrewMI1Hook: worker thread started\n");
        }*/
        if (InitAvrtProxy()) {
            HANDLE hThread = CreateThread(NULL, 0, HookWorkerThread, NULL, 0, NULL);
            if (hThread) CloseHandle(hThread);
        }
        else {
			MessageBoxA(NULL,
				"HebrewMI1Hook: Could not initialize version proxy. The target process may be incompatible.",
				"HebrewMI1Hook",
				MB_OK | MB_ICONERROR);
        }
        break;
    case DLL_PROCESS_DETACH:
        RemoveHooks();
        /* Flush and close redirected streams and free the console */
        fflush(stdout);
        fflush(stderr);
        fclose(stdout);
        fclose(stderr);
        FreeConsole();
        break;
    }
    return TRUE;
}
