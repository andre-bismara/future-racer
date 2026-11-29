/* JNI glue. The library is freestanding: it needs no C library or NDK. */
#include <jni.h>
#include <stddef.h>
#include "platform.h"
#include "soft.h"

/* Minimal memory functions, since no C library is linked */
void *memcpy(void *d, const void *s, size_t n) { char *a = d; const char *b = s; while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n)
{
    char *a = d; const char *b = s;
    if (a < b) while (n--) *a++ = *b++;
    else while (n--) a[n] = b[n];
    return d;
}
void *memset(void *d, int c, size_t n) { char *a = d; while (n--) *a++ = (char)c; return d; }

#define FN(ret, name) JNIEXPORT ret JNICALL Java_com_andrebismara_futureracer_Native_##name

/* init: starts the game */
FN(void, init)(JNIEnv *env, jclass cls) { (void)env; (void)cls; game_init(); }

/* update: advances one frame */
FN(void, update)(JNIEnv *env, jclass cls, jint buttons) { (void)env; (void)cls; game_update(buttons); }

/* render: draws a frame and copies the pixels to Java */
FN(void, render)(JNIEnv *env, jclass cls, jintArray pixels)
{
    (void)cls;
    game_render();
    (*env)->SetIntArrayRegion(env, pixels, 0, SCREEN_W * SCREEN_H, (const jint *)fb);
}

/* audio: fills a Java buffer with sound */
FN(void, audio)(JNIEnv *env, jclass cls, jshortArray out)
{
    static int16_t tmp[4096];
    int n = (*env)->GetArrayLength(env, out);
    (void)cls;
    if (n > 4096) n = 4096;
    audio_render(tmp, n);
    (*env)->SetShortArrayRegion(env, out, 0, n, (const jshort *)tmp);
}
