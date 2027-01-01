// What each option does for the player: the same words in the launcher and in the menus of all the games. By the rows'
// titles; a row that is not here keeps the words of its list.
#pragma once
#include "slug_names.h"
#include <initializer_list>
#include <string>

namespace slug {
struct Help {
    const char *title, *has; // has: only where the list's own words have this in them (games that differ)
    const char *words;
};

inline std::string HelpFor(const std::string &title, const std::string &own) {
    static const Help all[] = {
        // Game
        {"Difficulty", "in the game itself",
            "How hard the game is when you start with Pick a mission, Start there or Continue from last save. In a normal "
            "game, you choose it in the game itself."},
        {"Difficulty", "", "How hard the game is. 1 is the easiest and 8 the hardest. The arcade used 4."},
        {"Lives", "start with", "More lives let you last longer before you have to continue."},
        {"Lives", "", "More lives let you last longer before you have to continue. The arcade gave you 3."},
        {"Continues", "", "Lets you play on after a Game Over. Turn it off if you want a Game Over to be the end."},
        {"Speed", "Optimized",
            "Optimized gets rid of most of the original slowdown, so big fights run smoothly. It runs the Neo Geo's CPU "
            "at 200%. Arcade keeps the slowdown. We recommend Optimized."},
        {"Blood", "arcade machine came", "Choose red or white blood. The arcade machine had white."},
        {"Blood", "comes with red", "Choose red or white blood. The game comes with red."},
        {"Blood", "", "Choose red or white blood. Japan's arcades had red, most other countries got white."},
        {"Vulcan Fix", "",
            "Makes a Slug's Vulcan easier to aim. Hold fire to lock its angle and keep shooting while you move. Let go to "
            "turn it again. The arcade didn't have this."},
        {"Time limit", "comes set", "Gives you more time on the clock. The game comes set to 60."},
        {"Time limit", "", "Gives you more time on the clock. The arcade gave you 60."},
        {"Free play", "",
            "Play without putting in coins. With it off, you need a coin before you can start, like in the arcade. On a "
            "gamepad, choose a button for Coin under Controls first."},
        {"Machine", "Home console",
            "Play the arcade machine, or the home console version with its own options screen and a set number of "
            "credits. Difficulty and Lives here only change the arcade."},
        {"Game language", "Metal Slug 5 only", "The language you read in the game. Metal Slug 5 only has English and Japanese."},
        {"Game language", "Metal Slug 6 only", "The language you read in the game. Metal Slug 6 only has English and Japanese."},
        {"Game language", "some menus",
            "The language you read in the game. In German, French, Spanish and Italian, some of its menus stay in English."},
        {"Game language", "", "The language you read in the game."},
        {"Straight to the title", "", "Gets you into the game faster by skipping the logos."},
        {"Countdown after the menu", "", "Gives you a moment to get ready before the game goes on."},
        {"Demo sound", "", "Lets you hear the title screen and demos. Turn it off if you want them quiet."},
        {"How to Play", "", "Shows the instructions when you start a game. Turn it off to get going sooner."},
        {"Show level", "",
            "Shows which difficulty you're on, at the bottom of the screen. In the arcade, only the first game did."},
        {"Show credits", "", "Shows how many coins you have left. With Free play on, you don't need it."},
        // Display
        {"Screen shape", "",
            "Pick the one that fits your screen. 16:9 is for most TVs and monitors, 16:10 for the Steam Deck. 4:3 is the "
            "original picture."},
        {"Play area", "",
            "Full width lets you walk and shoot all the way across the wide picture. Original stops you where the "
            "original game did."},
        {"Full screen", "", "Fills your whole screen. Turn it off to play in a window."},
        {"Shader", "Makes the picture look like",
            "Makes the picture look like an old arcade monitor or TV. CRT Royale looks the most real but is the slowest. "
            "CRT Light is good for slow computers. Scanlines adds only the lines. xBRZ and ScaleFX smooth out the pixels "
            "instead. You can also use your own presets, from the shaders folder."},
        {"60fps", "",
            "Makes everything move more smoothly. The game itself plays the same. It adds a little input lag, and you may "
            "see glitches."},
        {"Boss health bar", "", "Shows you how close a boss is to dying, with its name, at the top of the screen."},
        {"Screen flashes", "",
            "Turn this off if bright flashes bother your eyes. Small ones, like on enemies you hit, stay."},
        {SLUG_SIZE, "",
            "Normal is as big as fits without stretching. Stretch to fill covers the whole screen, which can look wider. "
            "Integer scale gives you the most even pixels, with a frame around the picture."},
        {SLUG_OVERSCAN, "",
            "Full shows 8 extra pixels at each side that arcade monitors usually hid. Some games have rough edges there, "
            "and Metal Slug 5 can flicker black."},
        {"HDR", "Brighter highlights",
            "Gives you brighter highlights if you have an HDR screen. It looks best with a CRT shader. Set the brightness "
            "in the game's menu, under Display, Advanced."},
        {"Brighter picture", "", "Makes this game as bright as the Neo Geo ones. Turn it off for the original, darker picture."},
        {"Arcade black bars", "",
            "Turn this on for the thin black bars the arcade had at the top and bottom. Off shows you more of the level "
            "there."},
        {"V-Sync", "",
            "Turn this on if the picture tears when it moves. It adds a little input lag and needs a screen of 60 Hz or "
            "more."},
        {"Graphics driver", "",
            "Only change this if a shader looks wrong. Automatic uses Vulkan, or OpenGL if your PC can't run it."},
        {"FPS counter", "should say 59",
            "Shows you whether your computer keeps up, in the top right corner. It should say 59, the Neo Geo's own speed."},
        {"FPS counter", "itself shows 30",
            "Shows you whether your computer keeps up, in the top right corner. It should say 30 while you play, or 60 with "
            "60fps on."},
        {"Input lag readout", "",
            "Shows you how long it takes until a button press is on the picture. Your screen adds a little on top of that."},
        {"Overlay opacity", "",
            "Makes the readouts easier to read, or less in the way. High contrast is the most solid, Faint the most "
            "see-through."},
        // Audio
        {"Volume", "", "Turns the whole game up or down."},
        {"Music volume", "", "Turns the music up or down."},
        {"Effects volume", "", "Turns the sound effects and voices up or down."},
        {"Custom soundtrack", "",
            "Lets you play with your own music. Put Ogg, MP3, FLAC or WAV files in the game's soundtrack folder. Give a file "
            "the name of a song to replace that song (songs.txt there lists them). Any other music plays one file after "
            "another."},
        {"Sound filter", "", "Turn this on if the sound is harsh on headphones or good speakers. Softer takes off more than Soft."},
        {"Mute in the background", "",
            "Keeps the game quiet while you're in another window. You only need it if Pause when you switch away is off."},
        // Controls
        {"Rapid fire", "Vulcan Fix comes first",
            "Hold the shoot button instead of tapping it. In a Slug, Vulcan Fix comes first: with it on, holding still "
            "locks the angle."},
        {"Rapid fire", "", "Hold the shoot button instead of tapping it."},
        {"Slug attack", "",
            "The button that makes your Slug charge and blow up. Pick D if jumping with Rapid fire on sets it off by accident: "
            "Shoot and Jump together no longer do it then. D is V on the keyboard and Y on a gamepad, unless you changed it."},
        {"Controller rumble", "own rumble", "Lets you feel the action in your controller. This is the game's own rumble."},
        {"Controller rumble", "", "Lets you feel it in your controller when you fire and when you get hit."},
        {SLUG_AHEAD, "",
            "Shows your button presses sooner, by skipping the few frames the game takes to react. It plays the same. It "
            "needs a fast PC, even more so with 2 or more frames. Auto uses as many as your PC can handle, up to 3."},
        {SLUG_EARLY, "8 ms",
            "Shows your button presses about 8 ms sooner. It uses a bit more of your processor, and does nothing while "
            "Rapid fire is on."},
        {SLUG_EARLY, "", "Shows your button presses a little sooner. It does nothing while Rapid fire is on."},
        {SLUG_SOONER, "",
            "Shows everything 17 ms sooner than the arcade machine did. It needs a fast PC, and turns itself off for a while "
            "if the picture can't keep up."},
        {SLUG_LATER, "", "Shows your button presses a little sooner, with almost no extra work for your computer."},
        {"Frontal attack", "",
            "Lets you do a frontal attack by pressing Shoot and Jump together. Your Special / Frontal attack button always "
            "does it."},
        // System
        {"Autosave", "",
            "Saves for you at the start of each mission, so you can always go back to it. Load it from the launcher's Saves "
            "page."},
        {"Pause when you switch away", "",
            "Keeps you safe while you're in another window. The game waits, and carries on when you come back."},
        {"Esc closes the game", "", "Lets you quit with one press of Esc, like in MAME. F1 still opens the menu."},
        // Training
        {"Practice point", "left trigger",
            "Lets you practice the same part again and again. Mark a spot with the \\ key or the left trigger, and go back "
            "to it with Backspace or by clicking the left stick. Replay (the ] key, or click the right stick) shows your "
            "last try and hands you the controls when it ends."},
        {"Practice point", "",
            "Lets you practice the same part again and again. Mark a spot with the \\ key or the right shoulder button, and "
            "go back to it with Backspace or the left shoulder. Replay (the ] key, or click the right stick) shows your last "
            "try and hands you the controls when it ends."},
        {"Rewind", "practice point is on",
            "Made a mistake? Hold R or the left trigger to go back, up to 90 seconds. Let go to play on from there. With the "
            "practice point on too, the left trigger rewinds and the \\ key marks the spot."},
        {"Rewind", "",
            "Made a mistake? Hold R or the left trigger to go back, up to 90 seconds. Let go to play on from there."},
        {"Fast forward", "right stick",
            "Hold Tab, or click and hold the right stick, to hurry through a part you want to skip. The number is how much "
            "faster it goes, if your computer can keep up."},
        {"Fast forward", "",
            "Hold Tab or the right trigger to hurry through a part you want to skip. The number is how much faster it goes, "
            "if your computer can keep up."},
        {"Input display", "", "Shows which buttons you press, in the corner of the picture. Handy for practice and for videos."},
        {"Show hit boxes", "below",
            "Shows you exactly what can hit what, with boxes over the picture. Change the color of each kind below, or hide "
            "it."},
        {"Show hit boxes", "", "Shows you exactly what can hit what, with boxes over the picture."},
        {"Countdown after rewind", "", "Gives you a moment to get ready when you let go of rewind."},
        {"Sound in fast forward and rewind", "", "Lets you hear the game while you fast forward or rewind."},
        {"Sound while fast forwarding", "", "Lets you hear the game while you fast forward."},
        // Cheats
        {"First weapon", "", "Start every life with the weapon you pick."},
        {"Infinite ammo", "", "Keep your special weapon for as long as you like. It never runs out."},
        {"Call the Slug", "Press D",
            "Get a Slug whenever there isn't one around. Press D, which is V on the keyboard and Y on a gamepad unless you "
            "changed it."},
        {"Call the Slug", "R3", "Get a Slug whenever there isn't one around. Press R3, or Backspace on the keyboard."},
        {"Infinite vehicle armor", "", "Your vehicle never breaks down, however often it gets hit."},
        {"Infinite time", "", "Take as long as you like. The clock never runs down."},
    };
    std::string words;
    for (const Help &help : all) {
        if (title == help.title && own.find(help.has) != std::string::npos) {
            words = help.words;
            break;
        }
    }
    if (words.empty()) return own;
    // What the list says about when it counts, and what else it changes, stays
    for (size_t at = 0; at < own.size();) {
        size_t end = own.find(". ", at);
        end = end == std::string::npos ? own.size() : end + 1;
        std::string one = own.substr(at, end - at);
        at = end + 1;
        if (one.rfind("Each has its own saves", 0) == 0) one = "Each has its own saves.";
        for (const char *what : {"Each has its own saves.", "restarts the game", "game restarts", "next time you start the game",
                 "next new game", "saves won't", "4:3 always uses", "Turns 60fps off", "Turns the options", "It never touches"}) {
            if (one.find(what) != std::string::npos) {
                words += " " + one;
                break;
            }
        }
    }
    return words;
}
} // namespace slug
