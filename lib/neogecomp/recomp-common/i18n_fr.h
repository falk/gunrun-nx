// SPDX-License-Identifier: GPL-3.0-only
// The in-game menu's words in French (i18n.h), for GunRun on Android: each English text, then what it is in French.
// Include i18n.h, not this. A text left out stays in English; {} in a text is filled in (Format), {1} {2} by place.
#pragma once

#include "i18n.h"

namespace recomp::i18n {

inline constexpr Entry kFrench[] = {
    {"Preset", "Préréglage"},
    {"Not sure? Leave it on Modern. Modern fills your screen, and you can walk and shoot all the way "
     "across it. Modern 60 is the same with 60fps on. Widescreen fills it too, but keeps the arcade's "
     "original edges. Arcade is the original 4:3 picture, limits and speed. The game restarts if it "
     "has to.",
     "Pas sûr ? Reste sur Moderne. Moderne remplit ton écran, et tu peux marcher et tirer sur toute la "
     "largeur. Moderne 60 est pareil, à 60 images par seconde. Écran large le remplit aussi, mais "
     "garde les bords d'origine de l'arcade. Arcade, c'est l'image 4:3, les limites et la vitesse "
     "d'origine. Le jeu redémarre s'il le faut."},
    {"Modern", "Moderne"},
    {"Modern 60", "Moderne 60"},
    {"Widescreen", "Écran large"},
    {"Custom", "Personnalisé"},
    {"Screen shape", "Format de l'image"},
    {"The shape of the picture. 4:3 always uses the original play area. The game restarts right away "
     "and picks up where you were.",
     "La forme de l'image. En 4:3, la zone de jeu est toujours celle d'origine. Le jeu redémarre "
     "aussitôt et reprend là où tu étais."},
    {"Play area", "Zone de jeu"},
    {"Full width lets you walk and shoot across the whole picture. Your saves won't carry over to the "
     "other play area, but they'll be there when you switch back. Changing it restarts the game, and "
     "you'll be asked first.",
     "Toute la largeur te laisse marcher et tirer dans toute l'image. Tes sauvegardes ne passent pas "
     "dans l'autre zone de jeu, mais tu les retrouves en revenant. Le changement redémarre le jeu, et "
     "on te demande d'abord."},
    {"Full width", "Toute la largeur"},
    {"Original", "D'origine"},
    {"Machine", "Machine"},
    {"Arcade is the coin-op machine. Home console is the version people had at home, with its own "
     "options screen and a set number of credits. Each has its own saves. Changing it restarts the "
     "game, and you'll be asked first.",
     "Arcade, c'est la borne. Console de salon, c'est la version qu'on avait chez soi, avec son propre "
     "écran d'options et un nombre fixe de crédits. Chacune a ses sauvegardes. Le changement redémarre "
     "le jeu, et on te demande d'abord."},
    {"Arcade (MVS)", "Arcade (MVS)"},
    {"Home console (AES)", "Console (AES)"},
    {"Music volume", "Volume de la musique"},
    {"How loud the music is. Changes right away.", "Le volume de la musique. Change aussitôt."},
    {"Effects volume", "Volume des effets"},
    {"How loud the sound effects and voices are. Changes right away.",
     "Le volume des bruitages et des voix. Change aussitôt."},
    {"On needs no coins. Off is like the real machine: put a coin in first. On a gamepad, choose a "
     "button for Coin under Controls. Takes effect the next time you start the game.",
     "Avec Oui, pas besoin de pièces. Avec Non, c'est comme sur la vraie borne : il faut d'abord "
     "mettre une pièce. Sur une manette, choisis un bouton pour Pièce dans les commandes. Prend effet "
     "au prochain démarrage du jeu."},
    {"Autosave", "Sauvegarde automatique"},
    {"Saves by itself at the start of each mission. It never touches your own saves. Load it from the "
     "launcher's Saves page. Changes right away.",
     "Sauvegarde tout seul au début de chaque mission, sans toucher à tes propres sauvegardes. Change "
     "aussitôt."},
    {"Boss health bar", "Barre de vie des boss"},
    {"Shows a boss's name and how much health it has left, at the top of the screen. Changes right "
     "away.",
     "Montre en haut de l'écran le nom du boss et la vie qu'il lui reste. Change aussitôt."},
    {"Slug attack", "Attaque du Slug"},
    {"The button that makes your Slug charge and blow up. With D, pressing Shoot and Jump together no "
     "longer does it, so you can jump while you keep firing. D is V on the keyboard and Y on a "
     "gamepad, unless you changed it. Changes right away.",
     "Le bouton qui lance ton Slug à l'attaque et le fait exploser. Avec D, presser Tir et Saut "
     "ensemble ne le fait plus, et tu peux sauter en tirant. D est Y sur une manette, sauf si tu l'as "
     "changé. Change aussitôt."},
    {"Shoot + Jump", "Tir + Saut"},
    {"Custom soundtrack", "Ta propre musique"},
    {"Plays your own music instead of the game's, from the game's soundtrack folder. Give a file the "
     "name of the song it replaces (songs.txt in the folder lists them), or put in any music and it "
     "plays one file after another. Ogg, MP3, FLAC and WAV. If you change this while you play, it "
     "starts with the next song.",
     "Joue ta propre musique à la place de celle du jeu, depuis son dossier soundtrack. Donne à un "
     "fichier le nom du morceau qu'il remplace (songs.txt les liste), ou mets-y ce que tu veux, et "
     "tout passe à la suite. Ogg, MP3, FLAC et WAV."},
    {"On, shuffled", "Oui, mélangée"},
    {"Instant replay", "Revoir l'action"},
    {"Always keeps the last 30 seconds ready to save. This takes some extra processor time and battery "
     "while you play.",
     "Garde toujours les 30 dernières secondes, prêtes à être enregistrées. Cela demande un peu plus "
     "au processeur et à la batterie."},
    {"Run", "Partie"},
    {"The run that Play a run plays. A new recording gets the next free number and never replaces "
     "another one.",
     "La partie que lance Rejouer une partie. Un nouvel enregistrement prend le prochain numéro libre "
     "et n'en remplace jamais un autre."},
    {"Input display", "Commandes à l'écran"},
    {"Shows the stick and the buttons you're pressing in the corner of the picture.",
     "Montre dans un coin de l'image le stick et les boutons que tu presses."},
    {"Practice point", "Point d'entraînement"},
    {"Marks a moment you can go back to as often as you like. Set it with the \\ key or the right "
     "shoulder button. Go back with Backspace or the left shoulder. Replay (the ] key, or click the "
     "right stick) shows your last try and hands you the controls when it ends. You can change these "
     "buttons on the launcher's Controllers page.",
     "Marque un moment où tu peux revenir autant que tu veux. Sur une manette, la gâchette haute "
     "droite le pose et la gauche y revient. Revoir (clic sur le stick droit) montre ton dernier essai "
     "et te rend les commandes à la fin."},
    {"Rewind", "Retour en arrière"},
    {"Hold R or the left trigger to run the game backwards, up to 90 seconds. Let go and you play on "
     "from there.",
     "Garde le bouton de retour ou la gâchette gauche appuyés pour faire reculer le jeu, jusqu'à 90 "
     "secondes. Lâche, et tu reprends de là."},
    {"Countdown after rewind", "Décompte après le retour"},
    {"Gives you a countdown to get ready when you let go of rewind. Off goes straight back to the game.",
     "Un compte à rebours pour te préparer quand tu lâches le retour en arrière. Sans lui, tu reprends "
     "aussitôt."},
    {"Fast forward", "Avance rapide"},
    {"Hold Tab or the right trigger to speed through a part you want to skip.",
     "Garde le bouton d'avance ou la gâchette droite appuyés pour passer vite une partie."},
    {"Fast forward speed", "Vitesse de l'avance rapide"},
    {"How fast the game runs while you hold fast forward. If your computer can't keep up, it goes as "
     "fast as it can. Only matters if Fast forward is on.",
     "La vitesse du jeu pendant l'avance rapide. Si ton appareil ne suit pas, il va aussi vite qu'il "
     "peut. Ne sert que si Avance rapide est activée."},
    {"Sound in fast forward and rewind", "Son pendant l'avance et le retour"},
    {"Keeps the sound on while you hold fast forward or rewind. You hear short pieces of it at their "
     "normal pitch, and backwards while you rewind.",
     "Garde le son pendant l'avance rapide et le retour en arrière. Tu en entends de courts morceaux à "
     "leur hauteur normale, et à l'envers quand tu reviens en arrière."},
    {"Show game info", "Infos du jeu"},
    {"Shows numbers like positions over the picture.",
     "Montre des nombres, comme les positions, sur l'image."},
    {"Show ground lines", "Lignes du sol"},
    {"Draws the ground as lines. They show up once the picture moves.",
     "Dessine le sol en lignes. Elles apparaissent dès que l'image bouge."},
    {"D destroys all enemies", "D détruit tous les ennemis"},
    {"Press D to destroy every enemy on the screen. D is V on the keyboard and Y on a gamepad, unless "
     "you changed it.",
     "Appuie sur D pour détruire tous les ennemis à l'écran. D est V au clavier et Y sur une manette, "
     "si tu ne l'as pas changé."},
    {"Enable debug page", "Page de débogage"},
    {"Lets you open the makers' debug menu in the game, under Esc > Training > Advanced > Debug. It's "
     "mostly in Japanese, and things can break. Autosave turns off once you've opened it, until you "
     "restart the game.",
     "Permet d'ouvrir le menu de débogage des créateurs dans le jeu, dans Échap > Entraînement > "
     "Avancé > Débogage. Il est surtout en japonais, et des choses peuvent casser. La sauvegarde "
     "automatique s'arrête dès que tu l'as ouvert, jusqu'au prochain démarrage du jeu."},
    {"Border", "Bordure"},
    {"Only shows with 4:3, or when your screen is wider than the picture, and with Picture size on "
     "Normal. A picture around the game, where the screen would be black. RetroArch's bezel overlays "
     "work too.",
     "Ne se voit qu'en 4:3, ou si ton écran est plus large que l'image, et avec Taille de l'image sur "
     "Normale. Une image autour du jeu, là où l'écran serait noir. Les cadres de RetroArch marchent "
     "aussi."},
    {"Record video", "Filmer une vidéo"},
    {"Starts a video of your game with its sound. Choose this again to stop and save it. The picture "
     "is the game's own, three times its size, without menus, shaders or anything else drawn over it. "
     "Keys: Alt+F12. Gamepad: press both sticks in.",
     "Filme ton jeu avec le son. Choisis-la encore pour arrêter et enregistrer. C'est l'image du jeu "
     "lui-même, trois fois plus grande, sans menus ni rien par-dessus."},
    {"Save the replay", "Garder les 30 dernières secondes"},
    {"Saves the last 30 seconds you played as a video. Needs Instant replay turned on first. Keys: "
     "Alt+Shift+F12.",
     "Enregistre en vidéo les 30 dernières secondes de jeu. Il faut d'abord activer Revoir l'action."},
    {"Take a screenshot", "Faire une capture"},
    {"Saves the picture as a PNG, three times the game's size. Key: F12.",
     "Enregistre l'image en PNG, trois fois plus grande que celle du jeu."},
    {"Record a run", "Enregistrer une partie"},
    {"Remembers every button you press, so the game can play the same run back exactly. Choose this "
     "again to stop. Loading a save, a reset or changing a setting that affects the game also ends it. "
     "Rewinding takes the run back with you. Key: F8.",
     "Retient chaque bouton que tu presses, pour rejouer exactement la même partie. Choisis-la encore "
     "pour arrêter. Charger une sauvegarde, une réinitialisation ou un réglage qui change le jeu "
     "l'arrête aussi."},
    {"Play a run", "Rejouer une partie"},
    {"Plays the run picked in Run. Your own game waits and comes back when it's over. Left and right "
     "skip 10 seconds, and Start lets you take over. Keys: Shift+F8.",
     "Rejoue la partie choisie dans Partie. Ton propre jeu attend et revient ensuite. Gauche et droite "
     "sautent 10 secondes, et Start te rend les commandes."},
    {"Open the folder", "Ouvrir le dossier"},
    {"Opens the folder with your videos, screenshots and runs. To delete one, delete its file there.",
     "Ouvre le dossier de tes vidéos, captures et parties. Pour en supprimer une, supprime son fichier."},
    {"All bosses", "Tous les boss"},
    {"Fight the boss of every mission against the clock, one after the other. For one player, from the "
     "boss of Mission 1. The time only runs during the fights. No saves, rewind, fast forward, cheats "
     "or training. This leaves the game you're in.",
     "Affronte le boss de chaque mission contre la montre, l'un après l'autre. Pour un joueur. Le "
     "temps ne compte que pendant les combats. Ni sauvegardes, ni retour en arrière, ni avance rapide, "
     "ni triche, ni entraînement. Tu quittes ta partie en cours."},
    {"Fight this boss alone against the clock. For one player. The time only runs during the fight. No "
     "saves, rewind, fast forward, cheats or training. This leaves the game you're in.",
     "Affronte ce boss seul contre la montre. Pour un joueur. Le temps ne compte que pendant le "
     "combat. Ni sauvegardes, ni retour en arrière, ni avance rapide, ni triche, ni entraînement. Tu "
     "quittes ta partie en cours."},
    {"Frame advance", "Image par image"},
    {"Pauses the game so you can go through it one frame at a time. Press O (your step hotkey), Tab or "
     "the right trigger for the next frame, or hold it to keep going. The frame's number is at the "
     "bottom of the picture. P (your pause hotkey), or this row again, lets the game run on.",
     "Met le jeu en pause pour avancer image par image. La gâchette droite montre la suivante, ou "
     "reste dessus pour continuer. Choisis cette ligne encore pour laisser le jeu reprendre."},
    {"Open debug menu", "Ouvrir le menu de test"},
    {"Works during a mission. A chooses, B goes back. The first row closes it.",
     "Pendant une mission. A choisit, B revient. La première ligne le ferme."},
    {"Set up buttons", "Régler les boutons"},
    {"Shows a picture of the controls. Press the button you want for each one as it lights up, then "
     "try them out. Start keeps them. The launcher's Controllers page has the same buttons.",
     "Montre une image des commandes. Presse le bouton que tu veux pour chacune quand elle s'allume, "
     "puis essaie-les. Start les garde."},
    {"Reset buttons", "Réinitialiser les boutons"},
    {"Puts every key and gamepad button back to the default, for both players. Press it twice.",
     "Remet tous les boutons par défaut, pour les deux joueurs. Presse deux fois."},
    {"Boss Rush", "Boss Rush"},
    {"Fight the boss of every mission against the clock, or just one of them.",
     "Affronte le boss de chaque mission contre la montre, ou un seul."},
    {"Debug", "Tests"},
    {"The makers' own tools for testing the game.", "Les outils de test des créateurs du jeu."},
    {"HDR settings", "Réglages HDR"},
    {"How bright HDR is on this screen. The picture beside the menu changes at once, and the menu "
     "itself is as bright as Paper white.",
     "La luminosité du HDR sur cet écran. L'image à côté du menu change aussitôt, et le menu a la "
     "luminosité de Blanc du papier."},
    {"A fight or a stage to practise in, and the aids for it.",
     "Un combat ou un niveau pour t'entraîner, et les aides qui vont avec."},
    {"Dummy", "Mannequin"},
    {"What player 2 does in a training session.",
     "Ce que fait le joueur 2 pendant l'entraînement."},
    {"Capture", "Captures"},
    {"Play", "Jouer"},
    {"Pick a mission", "Choisir une mission"},
    {"Start at any mission, at a later part of it or at its boss.",
     "Commence à n'importe quelle mission, plus loin dedans ou à son boss."},
    {"Plays your own music instead of the game's. Sound effects and voices stay. To replace a certain "
     "song, name your file after it (songs.txt in the folder has the names). Any other music plays as "
     "a playlist. You choose the folder on the game's page in the launcher.",
     "Joue ta propre musique à la place de celle du jeu, depuis son dossier soundtrack. Donne à un "
     "fichier le nom du morceau qu'il remplace (songs.txt les liste), ou mets-y ce que tu veux, et "
     "tout passe à la suite. Ogg, MP3, FLAC et WAV."},
    {"How hard the game is. 1 is the easiest and 8 the hardest. The arcade used 4. Takes effect the "
     "next time you start the game.",
     "La difficulté du jeu. 1 est la plus facile et 8 la plus dure. L'arcade était sur 4. Prend effet "
     "au prochain démarrage du jeu."},
    {"More lives let you last longer before you have to continue. The arcade gave you 3. Takes effect "
     "the next time you start the game.",
     "Plus de vies te font tenir plus longtemps avant de devoir continuer. L'arcade en donnait 3. "
     "Prend effet au prochain démarrage du jeu."},
    {"Lets you play on after a Game Over. Turn it off if you want a Game Over to be the end. Takes "
     "effect the next time you start the game.",
     "Te laisse continuer après un Game Over. Désactive-le si un Game Over doit être la fin. Prend "
     "effet au prochain démarrage du jeu."},
    {"Optimized gets rid of most of the original slowdown, so big fights run smoothly. It runs the Neo "
     "Geo's CPU at 200%. Arcade keeps the slowdown. We recommend Optimized.",
     "Fluide enlève presque tous les ralentissements d'origine : les grands combats restent fluides. "
     "Le processeur de la Neo Geo tourne à 200 %. Borne garde les ralentissements. Nous conseillons "
     "Fluide."},
    {"Choose red or white blood. Japan's arcades had red, most other countries got white. Takes effect "
     "the next time you start the game.",
     "Du sang rouge ou blanc. Il était rouge dans les salles japonaises, blanc dans la plupart des "
     "autres pays. Prend effet au prochain démarrage du jeu."},
    {"Makes a Slug's Vulcan easier to aim. Hold fire to lock its angle and keep shooting while you "
     "move. Let go to turn it again. The arcade didn't have this.",
     "Rend la Vulcan d'un Slug plus facile à viser. Garde le tir appuyé pour bloquer son angle et "
     "tirer en roulant. Relâche pour la tourner à nouveau. L'arcade n'avait pas cela."},
    {"Advanced", "Avancé"},
    {"Options you'll rarely need.", "Des options dont tu auras rarement besoin."},
    {"Add a border", "Ajouter une bordure"},
    {"Choose a picture (png or jpg) from your phone. It's in Border the next time you open this menu.",
     "Choisis une image (png ou jpg) de ton téléphone. Elle sera dans Bordure la prochaine fois que tu "
     "ouvres ce menu."},
    {"Difficulty", "Difficulté"},
    {"Takes effect with your next new game.", "Compte à partir de ta prochaine partie."},
    {"4 (normal)", "4 (normale)"},
    {"1 (easiest)", "1 (la plus facile)"},
    {"8 (hardest)", "8 (la plus dure)"},
    {"Lives", "Vies"},
    {"How many lives each credit gives. Takes effect with your next new game.",
     "Nombre de vies par crédit. Compte à partir de ta prochaine partie."},
    {"3 (normal)", "3 (normal)"},
    {"60fps", "60 images/s"},
    {"Draws an extra picture between every two of the game's own, so everything moves more smoothly. The game itself "
     "doesn't change. Turn it off if the game slows down.",
     "Ajoute une image entre deux images du jeu : les mouvements sont plus fluides. Le jeu lui-même ne change pas. À "
     "couper si le jeu ralentit."},
    {"Off", "Non"},
    {"On", "Oui"},
    {"Volume", "Volume"},
    {"How loud the game is. Changes right away.", "Le volume du jeu. Change tout de suite."},
    {"Muted", "Muet"},
    {"Invincibility", "Invincible"},
    {"Nothing can hurt you.", "Rien ne peut te blesser."},
    {"Infinite ammo", "Munitions infinies"},
    {"Special weapons never run out.", "Les armes spéciales ne se vident jamais."},
    {"Infinite vehicle armor", "Véhicule indestructible"},
    {"Your vehicle never breaks down. Its armor fills back up after every hit.",
     "Ton véhicule ne tombe jamais en panne : son blindage se refait après chaque coup."},
    {"Infinite lives", "Vies infinies"},
    {"You never run out of lives.", "Tu ne perds jamais ta dernière vie."},
    {"Infinite grenades", "Grenades infinies"},
    {"Grenades never run out.", "Les grenades ne s'épuisent jamais."},
    {"Infinite time", "Temps infini"},
    {"The clock never runs down.", "Le chrono ne descend jamais."},
    {"Game", "Jeu"},
    {"Board", "Borne"},
    {"Sound", "Son"},
    {"Cheats", "Triche"},
    {"Alternative modes", "Autres modes"},
    {"Other ways to play: training, and the game's other modes.",
     "D'autres façons de jouer : l'entraînement et les autres modes du jeu."},
    {"Training mode", "Mode entraînement"},
    {"Display", "Image"},
    {"Audio", "Son"},
    {"Controls", "Commandes"},
    {"System", "Système"},
    {"Insert coin", "Mettre une pièce"},
    {"Puts a coin in slot 1.", "Met une pièce dans la fente 1."},
    {"Online", "En ligne"},
    {"Training", "Entraînement"},
    {"Modes", "Modes"},
    {"Stage", "Niveau"},
    {"Back", "Retour"},
    {"Save state", "Sauver"},
    {"Load state", "Charger"},
    {"Slot", "Case"},
    {"Reset game", "Titre"},
    {"Quit game", "Quitter"},
    {"Quit", "Quitter"},
    {"Reset", "Revenir au titre"},
    {"Resume", "Reprendre"},
    {"Back to the game.", "Retour au jeu."},
    {"default", "par défaut"},
    {"Tap: choose or change   Slide: go through the rows",
     "Toucher : choisir ou changer   Glisser : parcourir la liste"},
    {"changed", "modifié"},
    {"Speed", "Vitesse"},
    {"Optimized overclocks the Neo Geo's CPU to 200%, which gets rid of most of the original slowdown. Arcade keeps "
     "it at 100%, slowdown and all. Changes right away.",
     "Fluide fait tourner le processeur de la Neo Geo à 200 %, ce qui supprime presque tous les ralentissements "
     "d'origine. Borne le laisse à 100 %, ralentissements compris. Change tout de suite."},
    {"Optimized", "Fluide"},
    {"Arcade", "Borne"},
    {"Picture size", "Taille de l'image"},
    {"Normal is as big as fits with the right proportions. Stretch to fill covers the whole screen, which can look "
     "wider. Integer scale keeps every pixel the same size, with a frame around the picture. Changes right away.",
     "Normale : la plus grande possible, avec les bonnes proportions. Étirée : tout l'écran, donc un peu plus large. "
     "Pixels entiers : tous les pixels ont la même taille, avec un cadre autour. Change tout de suite."},
    {"Normal", "Normale"},
    {"Stretch to fill", "Étirée"},
    {"Integer scale", "Pixels entiers"},
    {"Takes effect the next time you start the game.", "Compte au prochain lancement du jeu."},
    {"How many lives each credit gives. Takes effect the next time you start the game.",
     "Nombre de vies par crédit. Compte au prochain lancement du jeu."},
    {"Vulcan Fix", "Canon verrouillé"},
    {"Hold fire in a Slug to lock the Vulcan's angle and keep firing while you move. Let go to turn it again. Off is "
     "how the arcade played.",
     "Dans un Slug, garde le tir appuyé pour bloquer l'angle du canon et tirer en roulant. Relâche pour le tourner. "
     "Non : comme sur la borne."},
    {"Blood", "Sang"},
    {"Red is how Japan's arcades had it. White is how most other countries got it. Takes effect the next time you "
     "start the game.",
     "Rouge comme au Japon, ou blanc comme dans la plupart des autres pays. Compte au prochain lancement du jeu."},
    {"Red", "Rouge"},
    {"White", "Blanc"},
    {"Continues", "Continuer"},
    {"Off means a Game Over is really the end. Takes effect the next time you start the game.",
     "Non : un Game Over est vraiment la fin. Compte au prochain lancement du jeu."},
    {"Time limit", "Temps"},
    {"How much time the clock gives you. The machines were set to 60. Takes effect the next time you start the game.",
     "Le temps que donne le chrono. Les bornes étaient réglées sur 60. Compte au prochain lancement du jeu."},
    {"60 (normal)", "60 (normal)"},
    {"Free play", "Parties gratuites"},
    {"On needs no coins. Off is like the real machine: put a coin in with Select first. Takes effect the next time "
     "you start the game.",
     "Oui : pas besoin de pièce. Non : comme sur la vraie borne. Le bouton START met la pièce lui-même. Compte au "
     "prochain lancement du jeu."},
    {"Demo sound", "Son de la démo"},
    {"Sound while the title screen and demos play on their own. Takes effect the next time you start the game.",
     "Le son pendant l'écran titre et les démos. Compte au prochain lancement du jeu."},
    {"How to Play", "Mode d'emploi"},
    {"The instructions you see when you start a game. Takes effect the next time you start the game.",
     "Les explications au début d'une partie. Compte au prochain lancement du jeu."},
    {"Show level", "Afficher le niveau"},
    {"The difficulty level at the bottom of the screen. The first arcade game showed it, the others didn't. Takes "
     "effect the next time you start the game.",
     "La difficulté en bas de l'écran. Le premier jeu l'affichait, pas les autres. Compte au prochain lancement du "
     "jeu."},
    {"Like the arcade", "Comme la borne"},
    {"Show credits", "Afficher les crédits"},
    {"The number of coins at the bottom of the screen. With Free play on, you don't need it. Changes right away.",
     "Le nombre de pièces en bas de l'écran. Inutile avec les parties gratuites. Change tout de suite."},
    {"Game language", "Langue du jeu"},
    {"The language of the text inside the game. Changing it restarts the game from its title, and you'll be asked "
     "first.",
     "La langue des textes du jeu (le français n'existe pas). La changer relance le jeu à son titre, après "
     "confirmation."},
    {"English", "Anglais"},
    {"Japanese", "Japonais"},
    {"Portuguese", "Portugais"},
    {"Spanish", "Espagnol"},
    {"Sound filter", "Filtre du son"},
    {"The Neo Geo's sound can be harsh on headphones and good speakers. Soft takes the edge off, and Softer takes "
     "off more. Off leaves the sound as it is. Changes right away.",
     "Le son de la Neo Geo peut être agressif au casque. Doux l'arrondit, Très doux encore plus. Non le laisse tel "
     "quel. Change tout de suite."},
    {"Soft", "Doux"},
    {"Softer", "Très doux"},
    {"Rapid fire", "Tir automatique"},
    {"Hold the shoot button to keep firing. In a Slug, Vulcan Fix comes first: with it on, holding still locks the "
     "angle. Changes right away.",
     "Garde le tir appuyé pour tirer sans arrêt. Dans un Slug, Canon verrouillé passe d'abord : appuyer bloque alors "
     "l'angle. Change tout de suite."},
    {"Controller rumble", "Vibration de la manette"},
    {"Shakes your controller when you fire and when you get hit. Changes right away.",
     "La manette vibre quand tu tires et quand tu es touché. Change tout de suite."},
    {"FPS counter", "Compteur d'images/s"},
    {"Shows the frames per second in the top right corner. It should say 59, because the Neo Geo runs at 59.19 Hz. "
     "If it's lower, your computer can't keep up. Game speed is the game's own: 100% is full speed, and it drops "
     "when the game slows down like it did in the arcade.",
     "Les images par seconde, en haut à droite. 59 est normal : la Neo Geo tourne à 59,19 Hz. Moins, c'est que ton "
     "appareil ne suit pas. La vitesse du jeu est à part : 100 % est la pleine vitesse, et elle baisse quand le jeu "
     "ralentit comme sur la borne."},
    {"On, with game speed", "Oui, avec la vitesse"},
    {"Draws an extra picture between every two of the game's own, so everything moves more smoothly. The game itself "
     "doesn't change. Works best with Speed on Optimized. It adds 1/60 of a second of input lag, and you may see "
     "glitches. Turns the options under Less input lag off. Changes right away.",
     "Ajoute une image entre deux images du jeu : les mouvements sont plus fluides. Le jeu ne change pas. Mieux avec "
     "la vitesse sur Fluide. Ajoute 1/60 de seconde de retard, et de petits défauts sont possibles. Coupe les "
     "options de Réponse plus rapide. Change tout de suite."},
    {"Screen flashes", "Flashs"},
    {"The white flashes that fill the screen when you fire the shotgun, and in some explosions. Turn them off if "
     "they bother your eyes. Smaller flashes, like the ones on enemies you hit, stay. Changes right away.",
     "Les flashs blancs sur tout l'écran, avec le fusil à pompe et certaines explosions. Coupe-les s'ils te gênent. "
     "Les petits flashs, comme sur les ennemis touchés, restent. Change tout de suite."},
    {"Skip the game's delay", "Sauter le retard du jeu"},
    {"Cuts input lag (called run-ahead in other programs). The game takes a few frames to react to a button. This "
     "works those frames out in advance, so you see the result sooner. The game itself plays exactly the same. It "
     "needs a fast PC, even more so with 2 or more frames. Auto uses as many as your PC can handle, up to 3. If you "
     "pick a number and pictures come late, it turns itself down for a while. Changes right away. Turns 60fps off.",
     "Le jeu met quelques images à réagir à un bouton. Ceci les calcule d'avance (run-ahead), et tu vois le résultat "
     "plus tôt. Le jeu reste le même. Demande un appareil rapide, surtout à partir de 2 images. Auto en prend autant "
     "que possible, jusqu'à 3. Se réduit tout seul si les images arrivent en retard. Change tout de suite. Coupe les "
     "60 images/s."},
    {"Auto", "Auto"},
    {"1 frame", "1 image"},
    {"2 frames", "2 images"},
    {"3 frames", "3 images"},
    {"4 frames", "4 images"},
    {"Answer mid-frame", "Réagir en cours d'image"},
    {"Cuts input lag by about 8 ms (also called early frame). The next frame starts the moment you press or let go "
     "of a button, instead of up to a frame later. The game's speed stays the same. It uses a bit more of your "
     "processor, and does nothing while Rapid fire is on. Changes right away. Turns 60fps off.",
     "Environ 8 ms de retard en moins. L'image suivante commence dès que tu appuies ou relâches. La vitesse du jeu "
     "ne change pas. Sans effet avec le Tir automatique. Change tout de suite. Coupe les 60 images/s."},
    {"Show it a frame sooner", "Afficher une image plus tôt"},
    {"Cuts input lag by 17 ms (also called one frame less). Each picture is shown one frame sooner than the arcade "
     "board showed it. The game itself plays exactly the same. It needs a fast PC, as much as 1 frame of Skip the "
     "game's delay, and it turns itself off for a while if pictures come late. Changes right away. Turns 60fps off.",
     "17 ms de retard en moins : chaque image s'affiche une image plus tôt que sur la borne. Le jeu reste le même. "
     "Demande un appareil rapide, et se coupe un moment si les images arrivent en retard. Change tout de suite. "
     "Coupe les 60 images/s."},
    {"Input lag readout", "Mesure du retard"},
    {"Shows the input lag at the bottom of the picture: the total, how many frames the game takes to react, how many "
     "the options under Less input lag save, and how long this program takes. Your screen adds a little on top of "
     "that. Changes right away.",
     "Affiche le retard en bas de l'image : le total, les images que le jeu met à réagir, celles que gagnent les "
     "options de Réponse plus rapide, et le temps de l'application. Ton écran en ajoute un peu. Change tout de suite."},
    {"Countdown after the menu", "Décompte après le menu"},
    {"Gives you a countdown to get ready when you close the menu or load a save. Off goes straight back to the game.",
     "Un décompte pour te préparer quand tu fermes le menu ou charges une sauvegarde. Non : le jeu reprend aussitôt."},
    {"1 second", "1 seconde"},
    {"2 seconds", "2 secondes"},
    {"3 seconds", "3 secondes"},
    {"4 seconds", "4 secondes"},
    {"5 seconds", "5 secondes"},
    {"Overlay opacity", "Opacité des repères"},
    {"How solid the readouts, hit boxes and other extras look over the picture. Faint lets more of the picture "
     "through, and High contrast is the most solid. It doesn't affect the game's own graphics or this menu.",
     "La visibilité des mesures, des zones de contact et des autres repères sur l'image. Léger laisse mieux voir le "
     "jeu, Contraste fort se voit le plus. Ne change ni le jeu ni ce menu."},
    {"Faint", "Léger"},
    {"High contrast", "Contraste fort"},
    {"Mission", "Mission"},
    {"New games start at the mission you pick here. With The game's, they start the normal way. To go there right "
     "now, use Start there.",
     "Les nouvelles parties commencent à cette mission. Avec Celle du jeu, elles commencent normalement. Pour y "
     "aller tout de suite : Y aller maintenant."},
    {"The game's", "Celle du jeu"},
    {"Mission 1", "Mission 1"},
    {"Mission 2", "Mission 2"},
    {"Mission 3", "Mission 3"},
    {"Mission 4", "Mission 4"},
    {"Mission 5", "Mission 5"},
    {"Final Mission", "Mission finale"},
    {"Start from", "Commencer à"},
    {"Where each mission starts: the beginning, a later part or the boss. The part before it is played out of sight, "
     "and you drop in as if you'd just lost a life. To go there right now, use Start there.",
     "L'endroit où commence chaque mission : le début, une partie plus loin ou le boss. Tu y arrives comme après une "
     "vie perdue. Pour y aller tout de suite : Y aller maintenant."},
    {"Beginning", "Début"},
    {"Part 2", "Partie 2"},
    {"Part 3", "Partie 3"},
    {"Part 4", "Partie 4"},
    {"Boss", "Boss"},
    {"First weapon", "Première arme"},
    {"The weapon you have at the start of every life.", "L'arme que tu as au début de chaque vie."},
    {"Rocket Launcher", "Lance-roquettes"},
    {"Flame Shot", "Lance-flammes"},
    {"Shotgun", "Fusil à pompe"},
    {"Heavy Machine Gun", "Mitrailleuse lourde"},
    {"Dual Machine Gun", "Double mitrailleuse"},
    {"Laser Gun", "Laser"},
    {"Enemy Chaser", "Missiles à tête chercheuse"},
    {"Iron Lizard", "Lézard de fer"},
    {"Drop Shot", "Tir rebondissant"},
    {"Super Grenade", "Super grenade"},
    {"Thunder Cloud", "Nuage d'orage"},
    {"Call the Slug", "Appeler le Slug"},
    {"Press D to bring in a Slug when there isn't one around.",
     "Le bouton D fait venir un Slug quand il n'y en a pas."},
    {"Show hit boxes", "Zones de contact"},
    {"Draws boxes over the picture that show what can hit what, using the game's own numbers. You can change the "
     "color of each kind below, or hide it.",
     "Dessine des cadres qui montrent ce qui peut toucher quoi, d'après les chiffres du jeu. La couleur de chaque "
     "type se règle en dessous."},
    {"Hit boxes", "Zones de contact"},
    {"Boxes over the picture that show what can hit what. You can turn each kind on or off and change its color.",
     "Des cadres qui montrent ce qui peut toucher quoi. Chaque type se règle à part, avec sa couleur."},
    {"Player", "Joueur"},
    {"Where you and your vehicle can be hit.", "Où toi et ton véhicule pouvez être touchés."},
    {"Yellow", "Jaune"},
    {"Pink", "Rose"},
    {"Orange", "Orange"},
    {"Green", "Vert"},
    {"Cyan", "Cyan"},
    {"Blue", "Bleu"},
    {"Purple", "Violet"},
    {"Hidden", "Masqué"},
    {"Enemy attacks", "Attaques ennemies"},
    {"Enemy shots, explosions and blades, while they can hurt you.",
     "Les tirs, explosions et lames ennemis, tant qu'ils peuvent te blesser."},
    {"Enemies", "Ennemis"},
    {"Enemies and anything else you can shoot.", "Les ennemis et tout ce que tu peux toucher."},
    {"Player attacks", "Tes attaques"},
    {"Your shots, grenades, explosions and knife.", "Tes tirs, grenades, explosions et couteau."},
    {"Pickups", "Objets"},
    {"Where you can pick an item up.", "Où tu peux ramasser un objet."},
    {"Grenades and cannon shells refill as you use them.", "Les grenades et les obus se rechargent à mesure."},
    {"Use in every game", "Pour tous les jeux"},
    {"On: all the games use this list and these settings, and a change in one changes it in all of them. Off: each "
     "game has its own.",
     "Oui : tous les jeux partagent ces réglages. Non : chaque jeu a les siens."},
    {"Score attack", "Course au score"},
    {"Get the highest score you can on one credit. For one player, from Mission 1, with the arcade's difficulty and "
     "3 lives. No continues, cheats or rewind. Your best scores are kept. This leaves the game you're in.",
     "Le meilleur score possible avec un seul crédit. À un joueur, depuis la mission 1, avec la difficulté de la "
     "borne et 3 vies. Sans continuer ni tricher. Tes meilleurs scores sont gardés. Ta partie en cours s'arrête."},
    {"Speedrun", "Course contre la montre"},
    {"Play the whole game against the clock. For one player, from Mission 1. The time starts when you land and stops "
     "with the last hit on the last boss. No saves, rewind, fast forward, cheats or training. This leaves the game "
     "you're in.",
     "Tout le jeu contre la montre, à un joueur, depuis la mission 1. Le temps part à ton arrivée et s'arrête au "
     "dernier coup sur le dernier boss. Sans sauvegarde, triche ni entraînement. Ta partie en cours s'arrête."},
    {"Start there", "Y aller maintenant"},
    {"Starts a new game right now, at the place picked in Mission and Start from. With Mission on The game's, that's "
     "Mission 1. You'll leave the game you're in.",
     "Commence tout de suite une partie à l'endroit choisi avec Mission et Commencer à. Avec Celle du jeu, c'est la "
     "mission 1. Ta partie en cours s'arrête."},
    {"Less input lag", "Réponse plus rapide"},
    {"Ways to see your button presses sooner. The game itself plays exactly the same with any of them.",
     "Pour voir plus tôt l'effet de tes appuis. Le jeu lui-même reste exactement le même."},
    {"Test menu", "Menu de test"},
    {"GunRun's settings override the ones in here, like Difficulty and Lives. The arcade board's test switch. It "
     "opens the game's test menu, with its settings, tests and bookkeeping.",
     "L'interrupteur de test de la borne : il ouvre le menu de test du jeu, avec ses réglages et ses compteurs. Les "
     "réglages de GunRun, comme Difficulté et Vies, passent avant ceux de ce menu."},
    {"Gadgets", "Mesures"},
    {"empty", "vide"},
    {"none yet", "aucune"},
    {"Yes", "Oui"},
    {"No", "Non"},
    {"Reset all options", "Tout remettre par défaut"},
    {"Reset all options: are you sure?", "Tout remettre par défaut : sûr ?"},
    {"Reset all", "Tout remettre"},
    {"Puts every option on this page back to its default.", "Remet toutes les options de cette page par défaut."},
    {"Keeps every option as it is.", "Garde toutes les options telles quelles."},
    {"Reset to defaults.", "Remis par défaut."},
    {"Every option is back as it first was.", "Toutes les options sont revenues par défaut."},
    {"Closes the game.", "Ferme le jeu."},
    {"Goes back to the title.", "Revient à l'écran titre."},
    {"Saves your game in this slot.", "Garde ta partie dans cette case."},
    {"The state could not be saved.", "La sauvegarde n'a pas marché."},
    {"No state in that slot (or one from another version).",
     "Pas de sauvegarde dans cette case (ou d'une autre version)."},
    {"Saved.", "Sauvegardé."},
    {"You can only save during a mission.", "On ne peut sauver que pendant une mission."},
    {"There's no save in this slot.", "Pas de sauvegarde dans cette case."},
    {"Slot {}", "Case {}"},
    {"{} of {}", "{} sur {}"},
    {"{} changed", "{} modifiés"},
    {"{} again to quit the game.", "Encore une fois pour quitter le jeu."},
    {"{} again to reset the game.", "Encore une fois pour revenir au titre."},
    {"Left and right pick the slot. Press anything else when you're done.", "Gauche et droite choisissent la case."},
    {"Left/Right: the slot (1-{}) that Save state and Load state use.",
     "La case (1 à {}) qu'utilisent Sauver et Charger."},
    {"Back to the first page. Left does the same.", "Retour à la première page."},
    {"Turns the game's sound off or back on.", "Coupe ou remet le son du jeu."},
    {"Mute", "Muet"},
    {"Save", "Sauver"},
    {"Load", "Charger"},
    {"Picture", "Affichage"},
    {"Look", "Style"},
    {"On-screen info", "Infos sur l'image"},
    {"Sure?", "Sûr ?"},
    {"CHANGE LANGUAGE?", "CHANGER LA LANGUE ?"},
    {"The game will restart from its title, and you'll lose your place. Save first if you want to keep it. A save "
     "keeps the language it was made in.",
     "Le jeu va redémarrer à son titre, et ta partie en cours sera perdue. Sauve d'abord si tu veux la garder. Une "
     "sauvegarde garde la langue dans laquelle elle a été faite."},
    {"Continue", "Continuer"},
    {"Cancel", "Annuler"},
    {"This couldn't be saved.", "La sauvegarde n'a pas marché."},
    {"Loads the save in this slot.", "Reprend la sauvegarde de cette case."},
    {"Loads the save in this slot. That ends your Score attack run.",
     "Reprend la sauvegarde de cette case. Ta Course au score s'arrête."},
    {"Puts every option back to its default, and the speed back to full.",
     "Remet toutes les options par défaut, et la vitesse normale."},
    {"Shader list", "Liste des shaders"},
    {"Shader settings", "Réglages des shaders"},
    {"Shader", "Shader"},
    {"Your own", "Le tien"},
    {"Scanlines: light", "Scanlines : légères"},
    {"Scanlines: strong", "Scanlines : fortes"},
    {"Scanlines: dark", "Scanlines : sombres"},
    {"Scanlines: OSSC", "Scanlines : OSSC"},
    {"Sharp bilinear", "Bilinéaire net"},
    {"Bilinear", "Bilinéaire"},
    {"Bicubic", "Bicubique"},
    {"Makes the picture look like an old monitor, using RetroArch's shaders. CRT Geom is a curved arcade monitor. CRT Lottes is bright and slightly curved. CRT Guest is flat and sharp. CRT Royale is the closest to a real monitor's glass, and the slowest. CRT Light suits slower computers. CRT Newpixie adds ghosting, a slight curve and color fringes. Scanlines adds only the lines. Bilinear softens the whole picture, Bicubic a bit less, and Sharp bilinear only the edges of the pixels. xBRZ and ScaleFX smooth out the pixels instead. Your own uses a .slangp preset from the shaders folder, which you pick under Your own preset.",
     "Donne à l'image l'air d'un vieux moniteur, avec les shaders de RetroArch. CRT Geom est un moniteur d'arcade bombé. CRT Lottes est lumineux et un peu bombé. CRT Guest est plat et net. CRT Royale est le plus proche du verre d'un vrai moniteur, et le plus lent. CRT Light convient aux appareils lents. CRT Newpixie ajoute de la rémanence, une légère courbure et des franges de couleur. Scanlines n'ajoute que les lignes. Bilinéaire adoucit toute l'image, Bicubique un peu moins, et Bilinéaire net seulement le bord des pixels. xBRZ et ScaleFX lissent plutôt les pixels. Le tien utilise un preset .slangp du dossier de shaders, que tu choisis dans Ton propre preset."},
    {"Choose a shader", "Choisir un shader"},
    {"Add a shader", "Ajouter un shader"},
    {"No shader: {}", "Pas de shader : {}"},
    {"this phone can't load the shader library",
     "ce téléphone n'arrive pas à charger la bibliothèque des shaders"},
    {"Each shader's own settings, presets of your own, and several shaders one after another. The picture beside the menu changes at once.",
     "Les réglages de chaque shader, tes propres presets, et plusieurs shaders l'un après l'autre. L'image à côté du menu change tout de suite."},
    {"Press for its settings, its place in the list, or to remove it.",
     "Appuie pour ses réglages, sa place dans la liste, ou pour le retirer."},
    {"The ones that come with the game, and any RetroArch preset (.slangp) you added in the app's settings, under Display, Advanced. Each shader is given the picture the one before it drew. Pixel smoothers (xBRZ, ScaleFX) go first, monitors last.",
     "Ceux du jeu, et les presets RetroArch (.slangp) ajoutés dans les réglages de l'application, dans Image, Avancé. Chaque shader reçoit l'image du précédent. Ceux qui lissent les pixels (xBRZ, ScaleFX) d'abord, les moniteurs à la fin."},
    {"Save as my preset", "Enregistrer mon preset"},
    {"Makes a .slangp of this shader with your settings in your shaders folder. RetroArch can use it too.",
     "Fait un .slangp de ce shader avec tes réglages, dans ton dossier de shaders. RetroArch peut l'utiliser aussi."},
    {"Keeps the whole list with its settings in your shaders folder, to choose again later. RetroArch's own file can't hold several presets, so this one is for these games only.",
     "Garde toute la liste avec ses réglages dans ton dossier de shaders, pour la reprendre plus tard. Un fichier RetroArch ne peut pas contenir plusieurs presets : celui-ci n'est que pour ces jeux."},
    {"Look for new shaders", "Chercher de nouveaux shaders"},
    {"Reads the folders and the shaders in use again, after you've added or edited files.",
     "Relit les dossiers et les shaders utilisés, après un ajout ou un changement de fichiers."},
    {"Shaders", "Shaders"},
    {"Off shows the plain picture and keeps the list.", "Non montre l'image simple et garde la liste."},
    {"Choose another", "En choisir un autre"},
    {"Another preset in this one's place.", "Un autre preset à la place de celui-ci."},
    {"Move up", "Monter"},
    {"Draws it before the one above it.", "Le dessine avant celui du dessus."},
    {"Move down", "Descendre"},
    {"Draws it after the one below it.", "Le dessine après celui du dessous."},
    {"Remove", "Retirer"},
    {"Takes it off the list. Its settings are kept.", "Le retire de la liste. Ses réglages sont gardés."},
    {"Reset its settings", "Remettre ses réglages"},
    {"Puts every setting below back to the preset's own value. To put back only one, choose it and press Default (Delete, or X on a gamepad).",
     "Remet chaque réglage ci-dessous à la valeur du preset. Pour un seul, choisis-le et appuie sur Défaut (X sur une manette)."},
    {"Off leaves it out and keeps its settings.", "Non le laisse de côté et garde ses réglages."},
    {"Size for the next one", "Taille pour le suivant"},
    {"How large a picture this one hands on. Automatic suits most. A larger one is smoother, but the next shader's scanlines get finer and can vanish.",
     "La taille de l'image qu'il passe au suivant. Automatique convient presque toujours. Plus grande, elle est plus lisse, mais les lignes du shader suivant deviennent plus fines et peuvent disparaître."},
    {"Automatic", "Automatique"},
    {"Window's", "Celle de l'écran"},
    {"Draws with it at once. Left and Right go ten rows.",
     "L'utilise tout de suite. Gauche et Droite sautent dix lignes."},
    {"A list you saved: its shaders go here.", "Une liste enregistrée : ses shaders viennent ici."},
    {"Opens the folder. Left and Right go ten rows.", "Ouvre le dossier. Gauche et Droite sautent dix lignes."},
    {"Reset to the preset's own values.", "Remis aux valeurs du preset."},
    {"The shaders were read again.", "Les shaders ont été relus."},
    {"The shader {} was left out: {}", "Le shader {} a été laissé de côté : {}"},
    {"The first of your own", "Le premier des tiens"},
    {"On this phone it takes about %.1f of the %.1f ms there are for each picture. ",
     "Sur ce téléphone, il prend environ %.1f des %.1f ms prévues pour chaque image. "},
    {"you haven't added a preset yet. Do it in the app's settings, under Display, Advanced",
     "tu n'as pas encore ajouté de preset. Ça se fait dans les réglages de l'application, dans Image, Avancé"},
    {"{} wasn't found", "{} est introuvable"},
    {"{} wasn't found. A preset made for RetroArch may need the rest of its shaders in the folder too",
     "{} est introuvable. Un preset fait pour RetroArch peut avoir besoin du reste de ses shaders dans le dossier"},
    {"Every game uses this list from its next start.",
     "Tous les jeux auront cette liste à leur prochain démarrage."},
    {"Each game has its own shaders again.", "Chaque jeu a de nouveau ses propres shaders."},
    {"< Back to the folders", "< Retour aux dossiers"},
    {"The ones that come with the game", "Ceux du jeu"},
    {"Your shaders folder", "Ton dossier de shaders"},
    {"This game's shaders folder", "Le dossier de shaders de ce jeu"},
    {"No .slangp presets here yet", "Pas encore de preset .slangp ici"},
    {"There is nothing in this file.", "Il n'y a rien dans ce fichier."},
    {"Only a shader that is drawn now can be saved.", "Seul un shader affiché maintenant peut être enregistré."},
    {"Subtle", "Léger"},
    {"Strong", "Fort"},
    {"Brighter highlights, for an HDR screen such as the Steam Deck OLED's. Subtle keeps the picture as bright as it is and lifts only the brightest parts. Strong lifts the whole bright half, best together with a CRT shader.",
     "Des lumières plus vives, pour un écran HDR. Léger garde la luminosité de l'image et ne relève que les parties les plus vives. Fort relève toute la moitié claire, c'est plus beau avec un shader CRT."},
    {"Brighter highlights, for an HDR screen such as the Steam Deck OLED's. Subtle keeps the picture as bright as it is and lifts only the brightest parts. Strong lifts the whole bright half, best together with a CRT shader. HDR settings, below, has the brightness.",
     "Des lumières plus vives, pour un écran HDR. Léger garde la luminosité de l'image et ne relève que les parties les plus vives. Fort relève toute la moitié claire, c'est plus beau avec un shader CRT. La luminosité est dans Réglages HDR, ci-dessous."},
    {"Peak brightness", "Luminosité maximale"},
    {"How bright the brightest highlights get, in nits. Set it to what your screen can do: 1000 on a Steam Deck OLED.",
     "La luminosité des lumières les plus vives, en nits. Mets ce que ton écran peut faire : 1000 sur un Steam Deck OLED."},
    {"Paper white", "Blanc du papier"},
    {"How bright an ordinary white is, such as this menu's, in nits. Raise it if the whole picture is too dark, lower it for a dark room.",
     "La luminosité d'un blanc ordinaire, comme celui de ce menu, en nits. Monte-la si toute l'image est trop sombre, baisse-la dans une pièce sombre."},
    {"Contrast", "Contraste"},
    {"Higher makes the dark parts darker, lower makes them lighter. 5 is the game's own.",
     "Plus haut, les parties sombres sont plus sombres ; plus bas, plus claires. 5 est celui du jeu."},
    {"Wide colour", "Couleurs étendues"},
    {"Stronger colours than the game was drawn with.", "Des couleurs plus fortes que celles du jeu."},
};

} // namespace recomp::i18n
