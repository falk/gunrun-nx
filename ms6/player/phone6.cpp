// The one call the app makes itself (Game6Activity.java): 10, the game goes on where the player left it. On Android's own thread
#include <atomic>
#include <jni.h>
static std::atomic<bool> place{false};
namespace phone6 { bool placeAsked() { return place.exchange(false); } }
extern "C" JNIEXPORT void JNICALL Java_local_gunrun_Game6Activity_ask(JNIEnv *, jclass, jint what) { if (what == 10) place = true; }
