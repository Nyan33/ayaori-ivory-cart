/* SPDX-License-Identifier: AGPL-3.0-only
 * Optional UI-thread SoundFont selection bridge (separate opt-in, not an
 * ABI 2 requirement). No file paths or live audio-engine pointers cross it.
 * A host may select the bank and program without offering an editor.
 * Requests and focus changes must not destroy the caller reentrantly.
 */
#ifndef AYAORI_AY_EDITOR_MEDIA_V1_H
#define AYAORI_AY_EDITOR_MEDIA_V1_H
#include "ayeditor.h"
#ifdef __cplusplus
extern "C" {
#endif
#define AY_EDITOR_MEDIA_ABI_V1 1u
#define AY_EDITOR_MEDIA_PAGE_V1 128u
enum AyMediaStatusV1 { AY_MEDIA_EMPTY=0, AY_MEDIA_READY=1, AY_MEDIA_MISSING=2 };
typedef struct AyMediaHeaderV1 {
    uint64_t instance, revision; /* never zero; revision changes upon media replacement */
    uint32_t status, count;      /* up to 65535 programs */
    char label[128];            /* UTF-8, NUL terminated, leaf name only */
} AyMediaHeaderV1;
typedef struct AyMediaRowV1 {
    uint32_t bank, program;     /* 0..16383 and 0..127 */
    char name[96];              /* UTF-8, NUL terminated */
} AyMediaRowV1;
typedef struct AyEditorMediaV1 {
    uint32_t abi,size;
    void* context;
    /* Nonzero success. All requests validate instance and revision first.
       An empty bank has zero rows. A failed operation preserves the bank. */
    int32_t (*header)(void*, AyMediaHeaderV1*);
    int32_t (*rows)(void*, uint64_t instance, uint64_t revision, uint32_t start,
                    uint32_t count, AyMediaRowV1* dst);
    /* Prompt the user to open (relink=0) or relink by digest (relink=1).
       1 -> bank ready, 0 -> cancelled, -1 -> error. Never choose silently. */
    int32_t (*choose)(void*, uint64_t instance, uint64_t revision, uint32_t relink);
    /* Preview through a temporary instance, without changing selected patch
       or undo stack. Zero velocity stops the preview. */
    int32_t (*audition)(void*, uint64_t instance, uint64_t revision,
                        uint32_t bank, uint32_t program, uint32_t midi, float velocity);
} AyEditorMediaV1;
/* A compatible host may call this factory, exported by the companion as
   "ayaori_editor_media_v1", instead of AyEditorV1.create(). The same normal
   AyEditorV1 methods show/close/destroy the result. Callbacks outlive it. */
typedef void* (*AyCreateMediaEditorV1)(const AyEditorHostV1*, const AyEditorMediaV1*);
#ifdef __cplusplus
}
#endif
#endif
