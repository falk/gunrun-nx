// SPDX-License-Identifier: GPL-3.0-only
// For run_xx_test.py. XxTest starts FILE: what GameXXActivity gives the game, one start for each line of the file
// ("HOME|START|NEXT"); then NEXT takes the place of its options.txt, as if it had been changed in the game's menu.
// XxTest import HOME TABLES FILE...: the files brought in as in the first screen.
package local.gunrun;

import android.content.Intent;

import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

public final class XxTest {
    private static Method of(Class<?> type, String name, Class<?>... given) throws Exception {
        Method method = type.getDeclaredMethod(name, given);
        method.setAccessible(true);
        return method;
    }

    public static void main(String[] args) throws Exception {
        if (args[0].equals("import")) {
            bring(args);
            return;
        }
        Method settings = of(XxFiles.class, "settings", String.class, boolean.class);
        Field homeField = GameXXActivity.class.getDeclaredField("home"), how = GameXXActivity.class.getDeclaredField("how");
        homeField.setAccessible(true);
        how.setAccessible(true);
        for (String line : Files.readAllLines(new File(args[1]).toPath())) {
            String[] one = line.split("\\|");
            File home = new File(one[0]), options = new File(home, "saves/options.txt");
            settings.invoke(null, home.getPath(), true);
            GameXXActivity game = new GameXXActivity();
            game.intent = new Intent(Integer.parseInt(one[1]));
            homeField.set(game, home);
            how.set(game, of(GameXXActivity.class, "how").invoke(game));
            System.out.println("START");
            for (String argument : (String[]) of(GameXXActivity.class, "getArguments").invoke(game))
                System.out.println("argument " + argument);
            for (String option : Files.readAllLines(options.toPath()))
                System.out.println("option " + option);
            Files.copy(new File(one[2]).toPath(), options.toPath(), StandardCopyOption.REPLACE_EXISTING);
            settings.invoke(null, home.getPath(), false);
        }
    }

    private static void bring(String[] args) throws Exception {
        Method add = of(XxFiles.class, "add", String.class, String.class, String.class, XxFiles.Progress.class);
        File games = new File(args[1]), home = new File(games, "mslugxx");
        home.mkdirs();
        RomImport r = new RomImport();
        String[] told = {""};
        r.other = file -> {
            try {
                told[0] = (String) add.invoke(null, file.getPath(), home.getPath(), args[2], null);
            } catch (ReflectiveOperationException e) {
                throw new AssertionError(e);
            }
            return told[0].equals(XxFiles.GAME) || told[0].equals(XxFiles.LEONA);
        };
        for (int i = 3; i < args.length; i++) {
            told[0] = "-";
            try (InputStream in = new FileInputStream(args[i])) {
                r.zip(new File(args[i]).getName(), in, games);
            }
            System.out.println("told " + new File(args[i]).getName() + ": " + told[0]);
        }
        System.out.println("kept " + r.kept + " unknown " + r.unknown + " notzip " + r.notZip);
    }
}
