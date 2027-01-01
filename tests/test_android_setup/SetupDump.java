// SPDX-License-Identifier: GPL-3.0-only
// For compare_with_pc.py: the variables Setup gives a game, one start for each line of the file ("HOME|GAME|START|LOAD")
package local.gunrun;

import java.io.File;
import java.io.PrintStream;
import java.nio.file.Files;
import java.util.Map;

public final class SetupDump {
    public static void main(String[] args) throws Exception {
        PrintStream out = new PrintStream(System.out, false, "UTF-8");
        for (String line : Files.readAllLines(new File(args[0]).toPath())) {
            String[] one = line.split("\\|");
            Setup setup = new Setup(new File(one[0]), one[1]);
            out.println("START " + line);
            for (Map.Entry<String, String> value :
                setup.variables(Integer.parseInt(one[2]), one[3].equals("1")).entrySet())
                if (!value.getValue().isEmpty())
                    out.println(value.getKey() + "=" + value.getValue());
            out.println("saves " + setup.savesName() + " " + (setup.fast() ? 2 : 1));
        }
        out.flush();
    }
}
