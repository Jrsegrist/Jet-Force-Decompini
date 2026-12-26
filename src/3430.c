/*
 * Spatial audio: sound points placed in the level and their volume and pan (DKR's audio_spatial.c).
 */
#include "common.h"

/* From the Diddy Kong Racing decompilation (CC0 1.0); see CREDITS.md. */
extern u8 gJinglesOff;

/* DKR src/audio_spatial.h (reduced) */
typedef struct AudioPoint {
    /* 0x00 */ struct {
        f32 x, y, z;
    } pos;
    /* 0x0C */ u16 soundBite;
    /* 0x0E */ u8 volume;
    /* 0x0F */ u8 pitch;
    /* 0x10 */ u8 minVolume;
    /* 0x11 */ u8 flags;
    /* 0x12 */ u8 inRange;
    /* 0x13 */ u8 pad13;
    /* 0x14 */ s32 range;
    /* 0x18 */ void * N64P soundHandle;
    /* 0x1C */ struct AudioPoint * N64P * N64P userHandlePtr;
    /* 0x20 */ u8 fastFalloff;
    /* 0x21 */ u8 priority;
    /* 0x22 */ u8 triggeredOnce;
    /* 0x23 */ u8 groupId; // JFG
} AudioPoint;

extern AudioPoint * N64P * N64P gAudioPoints;
extern u16 gNumAudioPoints;
void audspat_point_stop_by_index(s32 index);

#define MAX_AUDIO_POINTS 40
#define COLOUR_TAG_CYAN 0x00FFFFFF

struct SoundData;
extern struct SoundData * N64P gSpatialSoundTable;
extern AudioPoint * N64P gAudioPointsPool;
extern AudioPoint * N64P * N64P gFreeAudioPoints;
void sound_table_properties(struct SoundData **table, s32 *size, s32 *count);
void *mempool_alloc_safe(s32 size, u32 colourTag);
void audspat_reset(void);

/* Sets up the audio point pools, then resets the spatial audio (0x80002830). */
/**
 * Initializes the audio spatial system.
 * JFG: no audio lines.
 * DKR: audspat_init
 */
void audspat_init(void) {
    s32 i;

    sound_table_properties(&gSpatialSoundTable, NULL, NULL);
    gAudioPointsPool = mempool_alloc_safe(sizeof(AudioPoint) * MAX_AUDIO_POINTS, COLOUR_TAG_CYAN);
    gFreeAudioPoints = mempool_alloc_safe(sizeof(AudioPoint *) * MAX_AUDIO_POINTS, COLOUR_TAG_CYAN);
    gAudioPoints = mempool_alloc_safe(sizeof(AudioPoint *) * MAX_AUDIO_POINTS, COLOUR_TAG_CYAN);
    gNumAudioPoints = 0;
    for (i = 0; i < MAX_AUDIO_POINTS; i++) {
        gAudioPointsPool[i].soundHandle = NULL;
    }
    audspat_reset();
}

/**
 * Stop any playing jingles, then block audio lines from playing anymore.
 * Does not stop audio lines that are playing sounds of type AUDIO_LINE_TYPE_SOUND.
 * Official Name: amAmbientPause
 */
void audspat_jingle_off(void) {
    music_jingle_stop();
    gJinglesOff = TRUE;
}

/**
 * Allow audio lines to play jingles.
 * Official Name: amAmbientRestart
 */
void audspat_jingle_on(void) {
    gJinglesOff = FALSE;
}

extern AudioPoint * N64P * N64P gFreeAudioPoints;
extern u8 gLastFreePointIndex;
extern u8 gJinglesOff;
/* JFG: a point's entry in its group (unk23 is the group, from 1) */
typedef struct AudioGroupEntry {
    /* 0x00 */ AudioPoint * N64P point;
    /* 0x04 */ f32 pitch;
    /* 0x08 */ u8 volume;
    /* 0x09 */ u8 fxMix;
    /* 0x0A */ u8 padA[2];
    /* 0x0C */ s32 pan;
} AudioGroupEntry;
extern AudioGroupEntry D_800F2A48[][3]; // JFG: the groups' entries
/* The point of every group entry after the first, referenced as their own symbols. */
extern AudioPoint * N64P D_800F2A58, * N64P D_800F2A68, * N64P D_800F2A78, * N64P D_800F2A88, * N64P D_800F2A98, * N64P D_800F2AA8, * N64P D_800F2AB8,
    * N64P D_800F2AC8, * N64P D_800F2AD8, * N64P D_800F2AE8, * N64P D_800F2AF8;
void sound_stop(void *soundHandle);
s32 runlink_module_loaded(s32 module);
void func_80054530();

/**
 * Stops all sounds and deletes all created audio points.
 * JFG: no audio or reverb lines; clears the four point groups and calls into module 0x2C when it is loaded.
 * DKR: audspat_reset
 */
void audspat_reset(void) {
    s32 i;
    void *sound;
    AudioPoint *audioPoint;

    audioPoint = gAudioPointsPool;
    gLastFreePointIndex = 0;
    while (gLastFreePointIndex < MAX_AUDIO_POINTS) {
        gFreeAudioPoints[gLastFreePointIndex] = audioPoint;
        audioPoint++;
        gLastFreePointIndex++;
    }

    gLastFreePointIndex--;

    for (i = 0; i < gNumAudioPoints; i++) {
        sound = gAudioPoints[i]->soundHandle;
        gAudioPoints[i]->inRange = FALSE;
        if (sound != NULL) {
            sound_stop(sound);
        }
    }
    gNumAudioPoints = 0;
    gJinglesOff = FALSE;
    D_800F2A48[0][0].point = NULL;
    D_800F2A58 = NULL;
    D_800F2A68 = NULL;
    D_800F2A78 = NULL;
    D_800F2A88 = NULL;
    D_800F2A98 = NULL;
    D_800F2AA8 = NULL;
    D_800F2AB8 = NULL;
    D_800F2AC8 = NULL;
    D_800F2AD8 = NULL;
    D_800F2AE8 = NULL;
    D_800F2AF8 = NULL;
    if (runlink_module_loaded(0x2C)) {
        func_80054530();
    }
}

extern MtxF gAudioListenerMtx; // JFG: the listener's matrix
s32 camera_count_get(void); // the number of cameras (defined u8 in 45750.c; the match needs s32 here)

/* The cameras (only the position is read here; 40240.c has the whole struct). */
typedef struct Camera {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ f32 x_position;
    /* 0x10 */ f32 y_position;
    /* 0x14 */ f32 z_position;
    /* 0x18 */ u8 pad18[0x34];
} Camera;

Camera *cam_get_cameras(void);
void mtx_view_persp_get(s32 arg0, MtxF *out);
f32 sqrtf(f32 x);
s32 audspat_calculate_spatial_pan(f32 x, f32 y, f32 z);
void sound_play_direct(u16 soundID, u8 volume, u8 pan, f32 pitch, u8 fxMix, void **handlePtr);
void sndp_set_param(void *soundMask, s16 type, u32 paramValue);
s32 sound_volume_half(s32 volume);
void func_80085E94(void *soundHandle, u8 priority);
void audspat_calculate_echo(void *soundHandle, f32 x, f32 y, f32 z);
void func_8000380C(AudioPoint *point, s32 volume, f32 pitch, s32 pan, s32 fxMix);
void audio_group_play(s32 group);
void audspat_point_group_remove(AudioPoint *point);

#define AUDIO_POINT_FLAG_ONE_TIME_TRIGGER 4
#define AUDIO_POINT_FLAG_SINGLE_PLAYER 2
#define MIN_VOLUME_THRESHOLD 10

/**
 * Updates the parameters of the audio points, then the point groups, and calls into module 0x2C.
 * From the Diddy Kong Racing decompilation (CC0 1.0), src/audio_spatial.c (audspat_update_all).
 * JFG: no audio lines or jingles; the pan comes from the point's world position (with the "behind" bit giving
 * the 0x80 effect mix); points in a group (unk23) are played through their group.
 * Official Name: amPlayAudioMap
 */
void audspat_update_all(struct Object **objList, s32 numObjects, s32 updateRate) {
    s32 i;
    s32 j;
    s32 volume;
    s32 numCameras;
    u32 pan;
    f32 dx, dy, dz;
    s32 distance;
    AudioPoint *audioPoint;
    u32 pan2;
    s32 fxMix;
    f32 pitch;
    Camera *cameras;
    f32 temp;
    s32 adjustedVolume;
    f32 minDistance;

    numCameras = camera_count_get();
    if (numCameras == 1) {
        mtx_view_persp_get(0, &gAudioListenerMtx);
    }
    cameras = cam_get_cameras();

    for (i = 0; i < gNumAudioPoints; i++) {
        audioPoint = gAudioPoints[i];
        volume = 0;

        if (audioPoint->flags & AUDIO_POINT_FLAG_SINGLE_PLAYER) {
            if (numCameras == 1) {
                dx = audioPoint->pos.x - cameras[0].x_position;
                dy = audioPoint->pos.y - cameras[0].y_position;
                dz = audioPoint->pos.z - cameras[0].z_position;
                distance = sqrtf(dx * dx + dy * dy + dz * dz);
                if (distance < audioPoint->range && !audioPoint->inRange) {
                    pitch = audioPoint->pitch / 100.0f;
                    pan2 = audspat_calculate_spatial_pan(audioPoint->pos.x, audioPoint->pos.y, audioPoint->pos.z);
                    if (pan2 >> 24) {
                        pan2 &= 0xFF;
                        fxMix = 0x80;
                    } else {
                        fxMix = 0;
                    }
                    // This can never be true
                    if (numCameras != 1) {
                        pan2 = 64;
                    }
                    if (audioPoint->soundHandle == NULL &&
                        (!audioPoint->triggeredOnce || !(audioPoint->flags & AUDIO_POINT_FLAG_ONE_TIME_TRIGGER))) {
                        sound_play_direct(audioPoint->soundBite, audioPoint->volume, pan2, pitch, fxMix,
                                          &audioPoint->soundHandle);
                        audioPoint->triggeredOnce = TRUE;
                    } else if (audioPoint->soundHandle != NULL) {
                        sndp_set_param(audioPoint->soundHandle, 8, sound_volume_half(audioPoint->volume << 8));
                        sndp_set_param(audioPoint->soundHandle, 16, *(s32 *) &pitch);
                        sndp_set_param(audioPoint->soundHandle, 4, pan2);
                        audspat_calculate_echo(audioPoint->soundHandle, audioPoint->pos.x, audioPoint->pos.y,
                                      audioPoint->pos.z);
                        sndp_set_param(audioPoint->soundHandle, 0x100, fxMix);
                    }
                    audioPoint->inRange = TRUE;
                } else if (distance > audioPoint->range && audioPoint->inRange) {
                    audioPoint->inRange = FALSE;
                }
            }
        } else {
            // Calculate volume and pan for all cameras and find the max volume
            for (j = 0; j < numCameras; j++) {
                dx = audioPoint->pos.x - cameras[j].x_position;
                dy = audioPoint->pos.y - cameras[j].y_position;
                dz = audioPoint->pos.z - cameras[j].z_position;
                distance = sqrtf(dx * dx + dy * dy + dz * dz);
                if (distance < audioPoint->range) {
                    if (!audioPoint->fastFalloff) {
                        adjustedVolume = (1.0f - (f32) distance / (f32) audioPoint->range) * audioPoint->volume;
                    } else {
                        temp = (f32) (audioPoint->range - distance) / (f32) audioPoint->range;
                        adjustedVolume = temp * temp * audioPoint->volume;
                    }
                    if (volume < adjustedVolume) {
                        volume = adjustedVolume;
                        pan = audspat_calculate_spatial_pan(audioPoint->pos.x, audioPoint->pos.y, audioPoint->pos.z);
                    }
                }
            }

            // If all cameras are far enough then set volume to minVolume
            // and calculate pan based on the closest camera
            if (volume < audioPoint->minVolume) {
                minDistance = 999999.0f;
                for (j = 0; j < numCameras; j++) {
                    dx = audioPoint->pos.x - cameras[j].x_position;
                    dy = audioPoint->pos.y - cameras[j].y_position;
                    dz = audioPoint->pos.z - cameras[j].z_position;
                    distance = sqrtf(dx * dx + dy * dy + dz * dz);
                    if (distance < minDistance) {
                        pan = audspat_calculate_spatial_pan(audioPoint->pos.x, audioPoint->pos.y, audioPoint->pos.z);
                        minDistance = distance;
                    }
                }
                volume = audioPoint->minVolume;
            }

            if (volume > MIN_VOLUME_THRESHOLD) {
                pitch = audioPoint->pitch / 100.0f;
                if (numCameras != 1) {
                    pan = 64;
                }
                if (pan >> 24) {
                    pan &= 0xFF;
                    fxMix = 0x80;
                } else {
                    fxMix = 0;
                }
                if (!audioPoint->groupId) {
                    if (audioPoint->soundHandle == NULL &&
                        (!audioPoint->triggeredOnce || !(audioPoint->flags & AUDIO_POINT_FLAG_ONE_TIME_TRIGGER))) {
                        sound_play_direct(audioPoint->soundBite, volume, pan, pitch, fxMix, &audioPoint->soundHandle);
                        audioPoint->triggeredOnce = TRUE;
                    } else if (audioPoint->soundHandle != NULL) {
                        sndp_set_param(audioPoint->soundHandle, 8, sound_volume_half(volume << 8));
                        sndp_set_param(audioPoint->soundHandle, 16, *(s32 *) &pitch);
                        sndp_set_param(audioPoint->soundHandle, 4, pan);
                        func_80085E94(audioPoint->soundHandle, audioPoint->priority);
                        audspat_calculate_echo(audioPoint->soundHandle, audioPoint->pos.x, audioPoint->pos.y,
                                      audioPoint->pos.z);
                        sndp_set_param(audioPoint->soundHandle, 0x100, fxMix);
                    }
                } else {
                    func_8000380C(audioPoint, volume, pitch, pan, fxMix);
                }
            } else {
                if (audioPoint->soundHandle != NULL) {
                    sound_stop(audioPoint->soundHandle);
                    if (audioPoint->groupId) {
                        audspat_point_group_remove(audioPoint);
                    }
                } else {
                    audioPoint->triggeredOnce = TRUE;
                }
            }
        }
    }

    for (i = 0; i < 4; i++) {
        audio_group_play(i);
    }

    for (i = 0; i < gNumAudioPoints; i++) {
        audioPoint = gAudioPoints[i];
        if (audioPoint->groupId) {
            audioPoint->triggeredOnce = TRUE;
        }
        if ((audioPoint->flags & AUDIO_POINT_FLAG_ONE_TIME_TRIGGER) && audioPoint->triggeredOnce &&
            audioPoint->soundHandle == NULL) {
            audspat_point_stop_by_index(i);
        }
    }

    if (runlink_module_loaded(0x2C)) {
        func_80054530(cameras, numCameras);
    }
}
void func_80048B60(MtxF *mf, f32 x, f32 y, f32 z, f32 *ox, f32 *oy, f32 *oz);
s32 func_80049C84(f32 x, f32 z); // arctangent as a 16-bit angle

/**
 * Computes the pan value based on the listener's position and orientation relative to the sound source.
 * JFG: centred with more than one camera; takes a world position; a sound behind the
 * listener has 0xFF000000 set.
 * Official Name: amCalcSfxStereo
 */
s32 audspat_calculate_spatial_pan(f32 x, f32 y, f32 z) {
    s16 angle;
    s32 pan;
    f32 ox, oy, oz;

    if (camera_count_get() >= 2) {
        return 64;
    }
    func_80048B60(&gAudioListenerMtx, x, y, z, &ox, &oy, &oz);
    angle = func_80049C84(ox, oz);
    if (angle >= -0x2000 && angle <= 0x2000) {
        pan = (angle * 63) / 8192 + 64;
    } else if (angle < -0x2000 && angle >= -0x5FFF) {
        pan = ((-angle * 63 - 0x17A000) / 16384 + 64) | 0xFF000000;
    } else if (angle > 0x2000 && angle < 0x6000) {
        pan = ((-angle * 63 + 0x17A000) / 16384 + 64) | 0xFF000000;
    } else {
        pan = 0xFF000040;
    }
    return pan;
}

/* DKR src/audio.h (Size: 0x0A bytes) */
typedef struct SoundData {
    u16 soundBite;
    u8 volume;
    u8 minVolume;
    u8 pitch;
    u8 unk5;
    u16 range;
    u8 priority;
    u8 unk9;
} SoundData;

extern SoundData * N64P gSpatialSoundTable;

/* JFG: there is an extra argument before the handle. */
void audspat_point_create(u16 soundBite, f32 x, f32 y, f32 z, u8 flags, u8 minVolume, u8 volume, u16 range,
                          u8 fastFalloff, u8 pitch, u8 priority, s32 unk, AudioPoint **handlePtr);

/**
 * Play Sound at position
 * JFG: does nothing if the handle already holds a point.
 * Official Name: amSndPlayXYZ
 */
void audspat_play_sound_at_position(u16 soundId, f32 x, f32 y, f32 z, u8 flags, AudioPoint **handlePtr) {
    if (handlePtr == NULL || *handlePtr == NULL) {
        audspat_point_create(gSpatialSoundTable[soundId].soundBite, x, y, z, flags,
                             gSpatialSoundTable[soundId].minVolume, gSpatialSoundTable[soundId].volume,
                             gSpatialSoundTable[soundId].range, FALSE, gSpatialSoundTable[soundId].pitch,
                             gSpatialSoundTable[soundId].priority, gSpatialSoundTable[soundId].unk5, handlePtr);
    }
}

/* Sets the volume of an audio point (0x800034C4). */
void audspat_point_set_volume(AudioPoint *point, u8 volume) {
    if (point != NULL) {
        point->volume = volume;
    }
}

/* Sets the pitch of an audio point (0x800034DC). */
void audspat_point_set_pitch(AudioPoint *point, u8 pitch) {
    if (point != NULL) {
        point->pitch = pitch;
    }
}

/**
 * Uncertain of the exact purpose of this function, but it directly takes a sound ID
 * and bypasses the sound table.
 * Official Name: amSndPlayDirectXYZ
 */
void audspat_play_sound_direct(u16 soundBite, f32 x, f32 y, f32 z, u8 flags, u8 volume, f32 pitch, s32 unused,
                               AudioPoint **handlePtr) {
    audspat_point_create(soundBite, x, y, z, flags, /* minVolume */ 100, volume, /* range */ 15000, FALSE, pitch,
                         /* priority */ 63, 0, handlePtr);
}

/**
 * Sets the position of an audio point.
 * JFG: ignores a NULL point.
 * Official Name: amSndSetXYZ
 */
void audspat_point_set_position(AudioPoint *audioPoint, f32 x, f32 y, f32 z) {
    if (audioPoint != NULL) {
        audioPoint->pos.x = x;
        audioPoint->pos.y = y;
        audioPoint->pos.z = z;
    }
}

/**
 * Official Name: amSndStopXYZ
 * Stops the sound associated with the audio point.
 * JFG: ignores a NULL point; the point list has a count.
 */
void audspat_point_stop(AudioPoint *point) {
    s32 i;
    if (point != NULL) {
        for (i = 0; i < gNumAudioPoints; i++) {
            if (point == gAudioPoints[i]) {
                audspat_point_stop_by_index(i);
                return;
            }
        }
    }
}

/* JFG: forget the user's handle of an audio point (the point keeps playing) (0x80003680). */
void audspat_point_handle_clear(AudioPoint *point) {
    s32 i;

    if (point != NULL) {
        for (i = 0; i < gNumAudioPoints; i++) {
            if (point == gAudioPoints[i]) {
                gAudioPoints[i]->userHandlePtr = NULL;
                return;
            }
        }
    }
}

#define MAX_AUDIO_POINTS 40

extern AudioPoint * N64P * N64P gFreeAudioPoints;
extern u8 gLastFreePointIndex;
extern s32 gMaxAudioPointsUsed; // JFG: the most audio points in use at once

/**
 * Creates a point sound source and sets its parameters
 * JFG: the pitch is an integer and there is one more byte; keeps a high-water mark.
 * Official Name: amCreateAudioPoint
 */
void audspat_point_create(u16 soundBite, f32 x, f32 y, f32 z, u8 flags, u8 minVolume, u8 volume, u16 range,
                          u8 fastFalloff, u8 pitch, u8 priority, s32 unk, AudioPoint **handlePtr) {
    AudioPoint *audioPoint;

    if (gMaxAudioPointsUsed < gNumAudioPoints) {
        gMaxAudioPointsUsed = gNumAudioPoints;
    }
    if (gNumAudioPoints == MAX_AUDIO_POINTS) {
        stubbed_printf("OUT OF AUDIO POINTS\n");
        if (handlePtr != NULL) {
            *handlePtr = NULL;
        }
        return;
    }
    audioPoint = gFreeAudioPoints[gLastFreePointIndex--];
    audioPoint->pos.x = x;
    audioPoint->pos.y = y;
    audioPoint->pos.z = z;
    audioPoint->soundBite = soundBite;
    audioPoint->flags = flags;
    audioPoint->minVolume = minVolume;
    audioPoint->volume = volume;
    audioPoint->pitch = pitch;
    audioPoint->range = range;
    audioPoint->fastFalloff = fastFalloff;
    audioPoint->priority = priority;
    audioPoint->triggeredOnce = 0;
    audioPoint->groupId = unk;
    audioPoint->userHandlePtr = handlePtr;
    gAudioPoints[gNumAudioPoints++] = audioPoint;
    if (handlePtr != NULL) {
        *handlePtr = audioPoint;
    }
}

/* JFG: empty (DKR's audspat_calculate_echo takes the same arguments) (0x800037F8). */
void audspat_calculate_echo(void *soundHandle, f32 x, f32 y, f32 z) {
}

extern s32 D_800A0800[]; // JFG: the number of entries of each group (groups from 1)

/* The loops have the ROM's shape (not unrolled: `while (TRUE) { ...; if (i < count) continue; break; }` under a
   count guard). The ROM keeps volume and fxMix in their homes; reading them through `(&v)[0]` does that, and
   storing volume first puts its reload before the other stores. The empty ifs test values set on every path
   (a parameter; minVolume, count and i): the second one's three blocks give i, minVolume and the volume temp the
   ROM's registers, so the original probably had a compiled-out check there. */
/* JFG: add a point to its group (unk23) with the given sound settings: update its entry, or take a free one,
 * or replace the quietest entry if this one is louder. */
void func_8000380C(AudioPoint *point, s32 volume, f32 pitch, s32 pan, s32 fxMix) {
    s32 count;
    s32 i;
    s32 quietest;
    AudioGroupEntry *entry;
    s32 minVolume;

    entry = D_800F2A48[point->groupId - 1];
    count = D_800A0800[point->groupId];
    i = 0;
    if (count > 0) {
        while (TRUE) {
            if (fxMix) {}
            if (point == entry->point) {
                entry->volume = (&volume)[0];
                entry->pitch = pitch;
                entry->pan = pan;
                entry->fxMix = (&fxMix)[0];
                return;
            }

            i++;
            entry++;
            if (i < count) {
                continue;
            }
            break;
        }
    }
    entry = D_800F2A48[point->groupId - 1];
    minVolume = entry->volume;
    i = 0;
    if (count > 0) {
        while (TRUE) {
            if (entry->point == NULL) {
                entry->point = point;
                entry->volume = (&volume)[0];
                entry->pitch = pitch;
                entry->pan = pan;
                entry->fxMix = (&fxMix)[0];
                return;
            }
            if (minVolume && count && i) {}
            if (entry->volume <= minVolume) {
                minVolume = entry->volume;
                quietest = i;
            }

            i++;
            entry++;
            if (i < count) {
                continue;
            }
            break;
        }
    }
    if (minVolume < volume) {
        entry = &D_800F2A48[point->groupId - 1][quietest];
        if (entry->point->soundHandle != NULL) {
            sound_stop(entry->point->soundHandle);
        }
        entry->point = point;
        entry->volume = (&volume)[0];
        entry->pitch = pitch;
        entry->pan = pan;
        entry->fxMix = (&fxMix)[0];
    }
}

extern s32 D_800A0804[]; // JFG: the number of entries of each group
void sound_play_direct(u16 soundID, u8 volume, u8 pan, f32 pitch, u8 fxMix, void **handlePtr);
void sndp_set_param(void *soundMask, s16 type, u32 paramValue);
s32 sound_volume_half(s32 volume);
void func_80085E94(void *soundHandle, u8 priority);

/* JFG: start (or update) the sounds of a group's points with the group's settings. */
void audio_group_play(s32 group) {
    AudioGroupEntry *entry = D_800F2A48[group];
    s32 i;
    AudioPoint *point;

    for (i = 0; i < D_800A0804[group]; i++, entry++) {
        if (entry->point != NULL) {
            point = entry->point;
            if (point->soundHandle == NULL && (!(point->flags & 4) || !point->triggeredOnce)) {
                sound_play_direct(point->soundBite, entry->volume, entry->pan, entry->pitch, entry->fxMix,
                                  &point->soundHandle);
            }
            if (point->soundHandle != NULL) {
                sndp_set_param(point->soundHandle, 8, sound_volume_half(entry->volume << 8)); // volume
                sndp_set_param(point->soundHandle, 0x10, *(u32 *) &entry->pitch);              // pitch
                sndp_set_param(point->soundHandle, 4, entry->pan);                             // pan
                func_80085E94(point->soundHandle, point->priority);
                audspat_calculate_echo(point->soundHandle, point->pos.x, point->pos.y, point->pos.z);
                sndp_set_param(point->soundHandle, 0x100, entry->fxMix); // effects mix
            }
            point->triggeredOnce = TRUE;
        }
    }
}

extern s32 D_800A0800[];               // JFG: the number of entries of each group

/* JFG: take a point out of its group. */
void audspat_point_group_remove(AudioPoint *point) {
    s32 i;
    AudioGroupEntry *entry = D_800F2A48[point->groupId - 1];

    for (i = 0; i < D_800A0800[point->groupId]; i++, entry++) {
        if (point == entry->point) {
            entry->point = NULL;
            break;
        }
    }
}

void audspat_point_group_remove(AudioPoint *point);
void sound_stop(void *soundHandle);

/**
 * Stops the sound associated with the given audio point.
 * If the sound is currently playing, it stops it and removes the audio point from the list.
 * JFG: takes the point out of its group; clears the freed list entry.
 */
void audspat_point_stop_by_index(s32 index) {
    AudioPoint *point;

    if (gNumAudioPoints != 0) {
        point = gAudioPoints[index];
        if (point->soundHandle != NULL) {
            sound_stop(point->soundHandle);
        }
        if (point->userHandlePtr != NULL) {
            *point->userHandlePtr = NULL;
        }
        if (point->groupId != 0) {
            audspat_point_group_remove(point);
        }
        // put it to the free list
        gLastFreePointIndex++;
        gFreeAudioPoints[gLastFreePointIndex] = gAudioPoints[index];
        // move the last element to the index of the one we are removing
        gAudioPoints[index] = gAudioPoints[gNumAudioPoints - 1];
        gNumAudioPoints--;
        gAudioPoints[gNumAudioPoints] = NULL;
    }
}

f32 sqrtf(f32 x);

/* JFG: the volume of a sound heard from a to b: the table volume fading over the range, at least minVolume. */
s32 audspat_volume_at_distance(u16 soundID, f32 *a, f32 *b) {
    f32 dx = a[0] - b[0];
    f32 dy = a[1] - b[1];
    f32 dz = a[2] - b[2];
    f32 distance = sqrtf(dx * dx + dy * dy + dz * dz);
    s32 volume = gSpatialSoundTable[soundID].minVolume;
    s32 v;

    if (distance < gSpatialSoundTable[soundID].range) {
        v = (1.0f - distance / gSpatialSoundTable[soundID].range) * gSpatialSoundTable[soundID].volume;
        if (volume < v) {
            volume = v;
        }
    }
    return volume;
}
