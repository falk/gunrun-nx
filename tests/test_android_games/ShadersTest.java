package local.gunrun;

import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;

// The shader presets as files: those of the app, and the player's own (Shaders.java)
final class ShadersTest {
    static int bad;

    static void check(String what, boolean fine) {
        System.out.println((fine ? "ok   " : "FAIL ") + what);
        if (!fine)
            bad++;
    }

    static Shaders.Source zip(String... names) throws IOException {
        ByteArrayOutputStream to = new ByteArrayOutputStream();
        try (ZipOutputStream zip = new ZipOutputStream(to)) {
            for (String name : names) {
                zip.putNextEntry(new ZipEntry(name));
                zip.write(name.getBytes());
            }
        }
        return () -> new ByteArrayInputStream(to.toByteArray());
    }

    public static void main(String[] args) throws IOException {
        File games = new File(args[0], "games"), ours = Shaders.ours(games), own = Shaders.own(games);
        Shaders.unpack(zip("crt/a.slangp", "crt/a.slang"), games, "1");
        check("the app's own are unpacked", Shaders.presets(ours).equals(List.of("crt/a.slangp")));
        Shaders.unpack(zip("crt/b.slangp"), games, "1");
        check("only once for a version", Shaders.presets(ours).equals(List.of("crt/a.slangp")));
        Shaders.unpack(zip("crt/b.slangp"), games, "2");
        check("a new version's replace them", Shaders.presets(ours).equals(List.of("crt/b.slangp")));

        check("a pack is added", Shaders.add(zip("mine/x.slangp", "mine/src/x.slang", "mine/run.exe"), "mine.zip", own));
        check("without a folder twice", Shaders.presets(own).equals(List.of("mine/x.slangp")) && new File(own, "mine/src/x.slang").isFile());
        check("only what belongs to shaders", !new File(own, "mine/run.exe").exists());
        check("nothing outside the folder", Shaders.add(zip("../../out.slangp", "in.slangp"), "b.zip", own) && !new File(own.getParentFile(), "out.slangp").exists()
            && !new File(games, "out.slangp").exists());
        check("a preset alone", Shaders.add(() -> new ByteArrayInputStream(new byte[1]), "c.slangp", own));
        check("a .zip without a preset isn't", !Shaders.add(zip("x.png"), "d.zip", own));
        check("another file isn't", !Shaders.add(zip("x"), "game.exe", own));
        Files.write(new File(own, Shaders.EVERY).toPath(), new byte[1]);
        check("what can be removed", Shaders.entries(own).equals(List.of("b", "c.slangp", "mine")));
        Shaders.remove(new File(own, "mine"));
        check("removed", Shaders.presets(own).equals(List.of("b/in.slangp", "c.slangp")));

        File home = new File(games, "mslug3");
        home.mkdirs();
        Setup.write(home, Map.of("shader", "crt"));
        Shaders.choose(home, "c.slangp");
        check("the chosen one is kept", Shaders.chosen(home).equals("c.slangp") && Setup.value(home, "[features]", "shader").equals("crt"));
        System.out.println("Shaders test: " + (bad == 0 ? "PASS" : "FAIL"));
        System.exit(bad == 0 ? 0 : 1);
    }
}
