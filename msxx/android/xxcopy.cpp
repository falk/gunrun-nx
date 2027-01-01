// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the player's own copy of Metal Slug XX (XxFiles.java). The reading, checking and unpacking, and the
// scenery for the sides of the wide picture, are the PC launcher's (launcher/slug/xxgame.h, xx/xxlaunch.h, xx/xxaddon.h).
#include "xxgame.h"
#include "xxoptions.h"
#include <jni.h>

namespace {
std::string Text(JNIEnv *env, jstring from) {
    const char *all = env->GetStringUTFChars(from, nullptr);
    std::string text = all ? all : "";
    if (all) env->ReleaseStringUTFChars(from, all);
    return text;
}
xxlaunch::Folders FoldersOf(const std::string &home, const std::string &tables) {
    xxlaunch::Folders folders = xxgame::FoldersOf(home);
    folders.tables = tables;
    return folders;
}
// Only plain letters come out of the launcher's code. Anything else would make Java stop
jstring Back(JNIEnv *env, std::string text) {
    for (char &letter : text)
        if (static_cast<unsigned char>(letter) >= 128) letter = '?';
    return env->NewStringUTF(text.c_str());
}
struct Tell {
    JNIEnv *env;
    jobject to;
    jmethodID percent;
    int last = -1;
    bool operator()(int now) {
        if (to && now != last) env->CallVoidMethod(to, percent, last = now);
        return !env->ExceptionCheck();
    }
};
Tell Teller(JNIEnv *env, jobject to) {
    return {env, to, to ? env->GetMethodID(env->GetObjectClass(to), "percent", "(I)V") : nullptr};
}
} // namespace

// A file the player chose. "game" or "leona" when it was that and is in its place now, otherwise why not
extern "C" JNIEXPORT jstring JNICALL Java_local_gunrun_XxFiles_add(
    JNIEnv *env, jclass, jstring file, jstring home, jstring tables, jobject progress) {
    const std::filesystem::path chosen = Text(env, file);
    xxlaunch::Folders folders = FoldersOf(Text(env, home), Text(env, tables));
    Tell tell = Teller(env, progress);
    const auto part = [&](int from, int to) { return [&tell, from, to](int now) { return tell(from + now * (to - from) / 100); }; };
    std::string why;
    try {
        xxgame::Chosen source = xxgame::Open(chosen);
        if (source.found.kind != xxcopy::Kind::kNothing) {
            if (!xxlaunch::HasGame(folders)) {
                if (source.inside)
                    source.inside->Unpack(folders.game, part(0, 40));
                else if (source.unpacked)
                    xxgame::Unpack(chosen, source.folder, folders.game, part(0, 40));
            }
            source.inside.reset();
            xxlaunch::Prepare(folders, source.found, part(40, 100));
            try { // (some zips have both)
                if (!xxlaunch::HasAddOn(folders)) xxlaunch::PutAddOn(folders, xxlaunch::FindAddOn<recomp::Archive>(chosen));
            } catch (const std::exception &) {
            }
            return Back(env, "game");
        }
        why = source.found.text;
    } catch (const std::exception &problem) {
        return Back(env, problem.what());
    }
    try {
        xxlaunch::PutAddOn(folders, xxlaunch::FindAddOn<recomp::Archive>(chosen));
        return Back(env, "leona");
    } catch (const std::exception &) {
    }
    return Back(env, why);
}

// Before each start: the scenery made again if an update brought other tables. "" or what is wrong
extern "C" JNIEXPORT jstring JNICALL Java_local_gunrun_XxFiles_prepare(JNIEnv *env, jclass, jstring home, jstring tables) {
    xxlaunch::Folders folders = FoldersOf(Text(env, home), Text(env, tables));
    try {
        xxcopy::Need(xxlaunch::HasGame(folders), "The game's files are missing. Add them again.");
        if (!xxlaunch::HasScenery(folders)) xxlaunch::Prepare(folders, {xxcopy::Kind::kFolder, folders.game, ""});
        return Back(env, "");
    } catch (const std::exception &problem) {
        return Back(env, problem.what());
    }
}

// The settings as the PC's launcher has them (launcher/slug/xxoptions.h). On the PC it waits for the game's end and then
// reads what changed. Here either side may be closed at any time: what the game was given is kept (given.txt), and only
// what differs from that now was changed in the game.
extern "C" JNIEXPORT jboolean JNICALL Java_local_gunrun_XxFiles_settings__Ljava_lang_String_2Z(
    JNIEnv *env, jclass, jstring home, jboolean give) {
    using namespace double_x;
    namespace fs = std::filesystem;
    const fs::path folder = Text(env, home), file = xxgame::FoldersOf(folder).OptionsTxt(), kept = folder / "given.txt";
    std::vector<recomp::FeatureInfo> settings;
    for (const Same &same : Table()) {
        recomp::FeatureInfo one{same.ours, "", "", "", 0, std::vector<std::string>(same.to.size())};
        if (one.name == "hdr") one.ids = {"off", "subtle", "strong"}, one.numbered = {"off", "strong", "subtle"};
        settings.push_back(one);
    }
    settings.insert(settings.end(), Training().begin(), Training().end());
    try {
        recomp::Ini ini(folder / "settings.ini");
        ini.load();
        const recomp::Ini before = ini;
        metalslugxx::Options options = metalslugxx::ReadOptionsFile(file);
        if (!options.empty()) {
            const metalslugxx::Options given = metalslugxx::ReadOptionsFile(kept);
            metalslugxx::Options ours = options, changed = options;
            Give(ini, settings, ours, false);
            const auto same = [&](const char *name) {
                const metalslugxx::Row &row = *RowOf(name);
                if (!given.empty() && xxlaunch::Chosen(given, row) == xxlaunch::Chosen(options, row))
                    xxlaunch::Choose(changed, row, xxlaunch::Chosen(ours, row));
            };
            for (const Same &one : Table()) same(one.its);
            for (const recomp::FeatureInfo &row : Training()) same(row.name.c_str());
            Take(ini, settings, changed, false);
            TakePads(ini, given, options);
            if (!ini.same(before) && !ini.save()) return false;
        }
        if (give) {
            fs::create_directories(file.parent_path());
            Give(ini, settings, options, false);
            GivePads(ini, options);
            xxlaunch::Choose(options, *RowOf("fullscreen"), 1);
            if (!metalslugxx::WriteOptionsFile(file, options)) return false;
        }
        return options.empty() || metalslugxx::WriteOptionsFile(kept, options);
    } catch (const std::exception &) {
        return false;
    }
}
