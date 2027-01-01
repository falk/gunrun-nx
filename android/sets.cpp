// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the player's sets that come as a .7z (SevenZip.java), read by the PC launcher's own reader
// (launcher/recomp-common/archive.h). tools/android_sets.py makes libsets.so from it.
#include "archive.h"
#include <cstdio>
#include <exception>
#include <jni.h>

static recomp::Archive *Of(jlong archive) {
    return reinterpret_cast<recomp::Archive *>(archive);
}

static std::string Text(JNIEnv *env, jstring from) {
    const char *all = env->GetStringUTFChars(from, nullptr);
    const std::string text = all ? all : "";
    if (all) env->ReleaseStringUTFChars(from, all);
    return text;
}

// 0: not a .7z that can be read
extern "C" JNIEXPORT jlong JNICALL Java_local_gunrun_SevenZip_open(JNIEnv *env, jclass, jstring file) {
    auto *archive = new recomp::Archive;
    try {
        if (archive->Open(Text(env, file)) && archive->kind == recomp::Archive::Kind::SevenZip)
            return reinterpret_cast<jlong>(archive);
    } catch (const std::exception &) { // (a damaged one may ask for more memory than there is)
    }
    delete archive;
    return 0;
}

extern "C" JNIEXPORT void JNICALL Java_local_gunrun_SevenZip_close(JNIEnv *, jclass, jlong archive) {
    delete Of(archive);
}

extern "C" JNIEXPORT jint JNICALL Java_local_gunrun_SevenZip_count(JNIEnv *, jclass, jlong archive) {
    return static_cast<jint>(Of(archive)->entries.size());
}

// As bytes: Java's own text for native code isn't UTF-8 for every letter
extern "C" JNIEXPORT jbyteArray JNICALL Java_local_gunrun_SevenZip_name(JNIEnv *env, jclass, jlong archive, jint at) {
    const std::string &name = Of(archive)->entries[static_cast<size_t>(at)].name;
    const jbyteArray made = env->NewByteArray(static_cast<jsize>(name.size()));
    if (made) env->SetByteArrayRegion(made, 0, static_cast<jsize>(name.size()), reinterpret_cast<const jbyte *>(name.data()));
    return made;
}

// -1: the archive doesn't say
extern "C" JNIEXPORT jlong JNICALL Java_local_gunrun_SevenZip_crc(JNIEnv *, jclass, jlong archive, jint at) {
    const auto &entry = Of(archive)->entries[static_cast<size_t>(at)];
    return entry.hasCrc ? static_cast<jlong>(entry.crc) : -1;
}

// 0: done. 1: damaged. 2: couldn't be written
extern "C" JNIEXPORT jint JNICALL Java_local_gunrun_SevenZip_unpack(
    JNIEnv *env, jclass, jlong archive, jint at, jstring to) {
    std::vector<uint8_t> data;
    try {
        if (!Of(archive)->Read(Of(archive)->entries[static_cast<size_t>(at)], data)) return 1;
    } catch (const std::exception &) {
        return 1;
    }
    FILE *file = std::fopen(Text(env, to).c_str(), "wb");
    if (!file) return 2;
    const bool all = std::fwrite(data.data(), 1, data.size(), file) == data.size();
    return std::fclose(file) == 0 && all ? 0 : 2;
}
