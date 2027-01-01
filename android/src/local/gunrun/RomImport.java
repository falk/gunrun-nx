// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: a zip or .7z the player chose, unpacked into the games' folders (Games.place). Only files a game reads
// are kept. A file whose content does not match the checksum its own zip gives is damaged: it is named, and the others
// are read all the same (so the zip is copied first and read by its directory, not as a stream, which ends at the first
// damage). Damaged pictures or sounds (the c and v files) are kept until an undamaged copy comes: the game plays with
// them, with faults to see or hear. A damaged program or anything else is not. No Android in here:
// tests/test_android_games runs it on a PC.
package local.gunrun;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Enumeration;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.zip.CRC32;
import java.util.zip.ZipEntry;
import java.util.zip.ZipException;
import java.util.zip.ZipFile;

final class RomImport {
    int kept, unknown, notZip;
    final List<String> damaged = new ArrayList<>(); // (names in the zip)
    final List<Zip> zips = new ArrayList<>(); // what each was, for RomCheck

    static final class Zip {
        final String name;
        final Map<String, Long> files = new LinkedHashMap<>(); // with the checksum the zip gives
        boolean opens = true, damaged;
        String said; // (what it was for Metal Slug XX)
        Zip(String name) {
            this.name = name;
        }
    }

    // For a file with nothing in it for the other games (XxFiles): true if it was for this one
    interface Other {
        boolean take(File file) throws IOException;
    }
    Other other;

    private final byte[] buf = new byte[1 << 16];

    void zip(String name, InputStream in, File games) throws IOException {
        Zip now = new Zip(name);
        zips.add(now);
        if (!games.isDirectory() && !games.mkdirs())
            throw new IOException("cannot make " + games);
        File copy = new File(games, "import.zip"), part = new File(games, "import.part");
        int[] before = {kept, unknown, notZip, damaged.size()};
        try {
            write(in, copy);
            try {
                all(now, copy, part, games);
            } catch (ZipException e) {
                now.opens = false;
                notZip++;
            }
            if (other != null && kept == before[0] && damaged.size() == before[3] && other.take(copy)) {
                unknown = before[1];
                notZip = before[2];
            }
        } finally {
            now.damaged = damaged.size() > before[3];
            copy.delete();
            part.delete();
        }
    }

    private static boolean sevenZip(File file) throws IOException {
        byte[] start = new byte[6];
        try (InputStream in = Files.newInputStream(file.toPath())) {
            return in.read(start) == 6 && Arrays.equals(start, new byte[] {'7', 'z', (byte) 0xBC, (byte) 0xAF, 0x27, 0x1C});
        }
    }

    private void all(Zip now, File copy, File part, File games) throws IOException {
        if (sevenZip(copy)) {
            try (SevenZip zip = new SevenZip(copy)) {
                for (int i = 0; i < zip.count(); i++) {
                    now.files.put(zip.name(i), zip.crc(i));
                    one(zip, i, part, games);
                }
            }
            return;
        }
        try (ZipFile zip = new ZipFile(copy)) {
            for (Enumeration<? extends ZipEntry> all = zip.entries(); all.hasMoreElements();) {
                ZipEntry e = all.nextElement();
                if (e.isDirectory())
                    continue;
                now.files.put(e.getName(), e.getCrc());
                one(zip, e, part, games);
            }
        }
    }

    // Of a .7z only what a game reads is unpacked. What is damaged doesn't come out of it at all
    private void one(SevenZip zip, int at, File part, File games) throws IOException {
        long crc = zip.crc(at);
        if (crc >= 0 && Games.place(games, crc) == null) {
            unknown++;
            return;
        }
        if (!zip.unpack(at, part)) {
            damaged.add(zip.name(at));
            return;
        }
        if (crc < 0)
            try (InputStream in = Files.newInputStream(part.toPath())) {
                CRC32 sum = new CRC32();
                for (int k; (k = in.read(buf)) > 0;)
                    sum.update(buf, 0, k);
                crc = sum.getValue();
            }
        File to = Games.place(games, crc);
        if (to == null) {
            unknown++;
            return;
        }
        store(part, to);
        Games.damagedMark(to).delete();
        kept++;
    }

    private void one(ZipFile zip, ZipEntry e, File part, File games) throws IOException {
        long said = e.getCrc(), crc;
        try (InputStream in = zip.getInputStream(e)) {
            crc = write(in, part);
        } catch (ZipException x) {
            crc = ~said; // (its compressed data cannot be read to the end)
        }
        File to = Games.place(games, crc);
        if (to == null) {
            to = crc != said ? Games.place(games, said) : null;
            if (to == null) {
                unknown++;
                return;
            }
            damaged.add(e.getName());
            if (!Games.playsDamaged(to) || to.isFile() && !Games.damagedMark(to).exists())
                return;
            try (RandomAccessFile f = new RandomAccessFile(part, "rw")) {
                f.setLength(e.getSize());
            } // (the size the game expects)
            store(part, to);
            new FileOutputStream(Games.damagedMark(to)).close();
            return;
        }
        store(part, to);
        Games.damagedMark(to).delete();
        kept++;
    }

    private static void store(File part, File to) throws IOException {
        File dir = to.getParentFile();
        if (!dir.isDirectory() && !dir.mkdirs())
            throw new IOException("cannot write " + to);
        Files.move(part.toPath(), to.toPath(), StandardCopyOption.REPLACE_EXISTING);
    }

    // Copies all of it; the checksum
    private long write(InputStream in, File to) throws IOException {
        CRC32 crc = new CRC32();
        try (OutputStream o = new FileOutputStream(to)) {
            for (int k; (k = in.read(buf)) > 0;) {
                o.write(buf, 0, k);
                crc.update(buf, 0, k);
            }
        }
        return crc.getValue();
    }
}
