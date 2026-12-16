#include <jni.h>
#include <stdlib.h>
#include <string.h>

int hr_startup_check(void);
int void_host_main(const char *game, const char *data, int selftest);

static char *copy_path(JNIEnv *env, jbyteArray input)
{
    if (!input) return NULL;
    jsize size = (*env)->GetArrayLength(env, input);
    if (size <= 0 || size >= 1024) return NULL;
    char *result = malloc((size_t)size + 1);
    if (!result) return NULL;
    (*env)->GetByteArrayRegion(env, input, 0, size, (jbyte *)result);
    if ((*env)->ExceptionCheck(env) || result[0] != '/' || memchr(result, 0, (size_t)size)) {
        free(result);
        return NULL;
    }
    result[size] = 0;
    return result;
}

JNIEXPORT jint JNICALL Java_com_dimobox_hrrecomp_RuntimeCheckActivity_nativeCheck(
    JNIEnv *env, jclass type, jbyteArray game_path, jbyteArray data_path)
{
    (void)type;
    char *game = copy_path(env, game_path);
    char *data = game ? copy_path(env, data_path) : NULL;
    int result = game && data ? void_host_main(game, data, 1) : 64;
    if (!result) result = hr_startup_check();
    free(data);
    free(game);
    return result;
}
