// The options' descriptions in plainer words, by the options' names; an option not here keeps its own.
static const std::pair<const char *, const char *> kWords[] = {
    {"free_play",
        "No coins needed. Press Start to begin, and a second player can join with their own Start. This is the arcade "
        "board's own free play setting."},
    {"start_stage",
        "New games start at the stage you pick here. Off starts the normal way. To jump there right now, use Begin at "
        "the stage above."},
    {"start_point",
        "Where each stage starts: the beginning, a later part or the boss. The part before it is played out of sight, "
        "and you drop in as if you'd just lost a life. To go there right now, use Begin at the stage."},
    {"start_weapon", "The weapon you have at the start of every life."},
    {"infinite_ammo", "Special weapons never run out."},
    {"call_vehicle", "Press D to bring in a Slug when there isn't one around."},
    {"hit_boxes",
        "Draws boxes over the picture that show what can hit what, using the game's own numbers. You can change the "
        "color of each kind below, or hide it."},
    {"hit_box_ship", "Where you and your vehicle can be hit."},
    {"hit_box_bullet", "Enemy shots, explosions and blades, while they can hurt you."},
    {"hit_box_body", "Enemies and anything else you can shoot."},
    {"hit_box_shot", "Your shots, grenades, explosions and knife."},
    {"hit_box_pickup", "Where you can pick an item up."},
    {"invincible", "Nothing can hurt you."},
    {"infinite_health", "Your vehicle never breaks down. Its armor fills back up after every hit."},
    {"infinite_lives", "You never run out of lives."},
    {"infinite_bombs", "Grenades and cannon shells refill as you use them."},
    {"infinite_time", "The clock never runs down."},
    {"scaling",
        "How big the picture is. Whole pixels uses the largest exact multiple that fits, so every pixel is the same "
        "size and sharp, with a border around it. A fixed size such as 3x stays that size if your window has room. "
        "Fill the window makes the picture as big as it can, but the pixels come out slightly uneven."},
    {"shader",
        "Makes the picture look like an old monitor, using RetroArch's shaders. CRT Geom is a curved arcade monitor. "
        "CRT Lottes is bright and slightly curved. CRT Guest is flat and sharp. CRT Royale is the closest to a real monitor's glass, and "
        "the slowest. CRT Light suits slower computers. CRT Newpixie adds ghosting, a slight curve and color fringes. "
        "Scanlines adds only the lines. Bilinear softens the whole picture, and Sharp bilinear only the edges of the pixels. "
        "xBRZ and ScaleFX smooth out the pixels instead. Your own uses a .slangp preset "
        "from the shaders folder, which you pick under Your own preset."},
    {"run_ahead",
        "Cuts input lag. These games take a few frames to react to a button. Run-ahead works those frames out in "
        "advance, so you see the result sooner. The game plays exactly the same, slowdown and scores included. It "
        "needs a faster computer for each extra frame. Auto uses as many frames as your computer can handle, up to 3."},
    {"early_frame",
        "Starts the next frame as soon as you press or release a button, which cuts up to a frame of input lag (about "
        "8 ms on average). The game's speed doesn't change. It works together with Run-ahead, but only with VSync "
        "off."},
    {"one_frame_less",
        "Shows each picture one frame (16.9 ms) sooner than the arcade board did, so there's less input lag. The game "
        "itself runs exactly the same. It takes about twice the processor time."},
    {"keep_awake",
        "Keeps your processor busy between frames so it doesn't slow itself down. Full is the fastest and uses the "
        "most power. Light uses less, which helps on battery, but a few more frames may come late. Off lets the "
        "processor rest. With Run-ahead on Auto or at 2 frames or more, Light works like Full. The game plays the same "
        "with any of them."},
    {"resume_countdown",
        "Gives you a countdown to get ready when you close the menu or load a save. Off goes straight back to the "
        "game."},
    {"input_lag",
        "Shows the input lag at the bottom of the picture: how many frames the game takes to react, how much Run-ahead "
        "saves, how long this program takes, and the total. Your screen adds a little on top of that. It doesn't "
        "change how the game plays."},
    {"fps_counter",
        "Shows the frames per second in the top right corner. It should say 59, because the Neo Geo runs at 59.19 Hz. "
        "If it's lower, your computer can't keep up. The game's own slowdown doesn't show here. For that, turn on "
        "Speed readout."},
    {"overlay_opacity",
        "How solid the readouts, hit boxes and other extras look over the picture. Faint lets more of the picture "
        "through, and High contrast is the most solid. It doesn't affect the game's own graphics or this menu."},
    {"practice_point",
        "Marks a moment you can go back to as often as you like. Set it with the \\ key or the right shoulder button. "
        "Go back with Backspace or the left shoulder. Replay (the ] key, or click the right stick) shows your last try "
        "and hands you the controls when it ends. You can change these buttons on the launcher's Controllers page."},
    {"rewind",
        "Hold R or the left trigger to run the game backwards, up to 90 seconds. Let go and you play on from "
        "there."},
    {"rewind_countdown",
        "Gives you a countdown to get ready when you let go of rewind. Off goes straight back to the game."},
    {"fast_forward",
        "Hold Tab or the right trigger to speed through a part you want to skip."},
    {"input_display", "Shows the stick and the buttons you're pressing in the corner of the picture."},
    {"speed_readout",
        "Shows how fast the game is running, in the corner. 100% is full speed, and it drops when the game slows down "
        "like it did in the arcade. You can also show how long your computer takes for each frame. If that gets near "
        "16.9 ms, the slowdown is coming from your computer."},
    {"slowdown",
        "Arcade runs the Neo Geo's CPU at its original 12 MHz, slowdown and all. The others overclock it: 2x (200%) "
        "gets rid of most of the slowdown, 4x copes with the heaviest scenes, and 8x catches the few frames that 4x "
        "misses."},
    {"aspect",
        "The shape of the picture. As the cabinet matches the arcade's 4:3 monitor. Square pixels makes every pixel "
        "square, so the picture is a little wider than it was in the arcade."},
    {"overscan", SLUG_OVERSCAN_WORDS " Changes right away."},
    {"renderer",
        "What draws the picture. GPU uses your graphics chip and Software uses the processor. They look exactly the "
        "same. Try Software if you have weak built-in graphics. It takes effect the next time you start the game."},
    {"boot",
        "Straight to the title skips the board's checks, the warning and the logos when the game starts or resets. The "
        "whole boot shows all of it."},
    {"system_mode",
        "MVS is the arcade version. AES is the home console version, with its own menus and difficulty options, and "
        "the Coin button works as Select. AES needs a home BIOS (neo-epo.bin, neo-po.bin or aes.rom) in neogeo.zip. "
        "Without one, you get MVS."},
    {"custom_soundtrack",
        "Plays your own music instead of the game's. Sound effects and voices stay. To replace a certain song, name "
        "your file after it (songs.txt in the folder has the names). Any other music plays as a playlist. You choose "
        "the folder on the game's page in the launcher."},
    {"sound_filter",
        "The Neo Geo's sound can be harsh on headphones and good speakers. Soft takes the edge off, and Softer takes "
        "off more. Off leaves the sound as it is. Changes right away."},
    {"scene_clip_length", "How long Record clip records."},
    {"video_size",
        "The size of the videos you record or export. 3 times makes the picture three times as tall as the original, "
        "and so on. It uses the shape you've set on the Display page."},
    {"video_replay", "How much Save replay (Alt+Shift+F12) keeps. Each minute uses some tens of MB of memory."},
    {"replay_slot", "The slot that Record replay records to and Play replay plays from."},
    {"gadget_speed",
        "A graph of the game's speed over the last 30 seconds, so you can see where it slows down. It goes beside the "
        "picture, if your window has room there."},
    {"gadget_fps",
        "A graph of your computer's frame rate over the last 30 seconds. Late frames are red. The game's own slowdown "
        "is on the Speed graph instead. It goes beside the picture, if your window has room there."},
    {"gadget_controls", "Shows what player 1 is pressing. It goes beside the picture, if your window has room there."},
    {"side_art",
        "Fills the empty space beside the picture. On puts the game's cover on each side, and Split spreads one cover "
        "across both. Blurred game uses a blurred copy of the picture as you play. To use your own pictures, put "
        "left.png, right.png or split.png in side-art in the game's folder."},
    {"side_art_blur", "How blurry the sides are when Side art is set to Blurred game."},
    {"side_art_size", "Fit shows the whole picture. Fill covers the whole side and cuts off what doesn't fit."},
    {"side_art_picture",
        "Cover shows the same cover on both sides. Two covers puts a different one on the right, if the game has one."},
    {"display_borderless",
        "Full screen takes over the whole screen. Borderless window looks the same but works better with overlays, "
        "recording programs and RTX HDR. Arcade monitor modes always take over the screen."},
    {"difficulty", "Takes effect the next time you start the game."},
    {"lives", "How many lives each credit gives. Takes effect the next time you start the game."},
};
