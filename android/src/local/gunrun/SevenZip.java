// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: a .7z the player chose, for RomImport. Read by the PC launcher's own code (android/sets.cpp).
package local.gunrun;

import java.io.Closeable;
import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.zip.ZipException;

final class SevenZip implements Closeable {
    static {
        System.loadLibrary("sets");
    }

    private long archive;

    private static native long open(String file);
    private static native void close(long archive);
    private static native int count(long archive);
    private static native byte[] name(long archive, int at);
    private static native long crc(long archive, int at);
    private static native int unpack(long archive, int at, String to);

    SevenZip(File file) throws IOException {
        archive = open(file.getPath());
        if (archive == 0)
            throw new ZipException("not a 7z");
    }

    int count() {
        return count(archive);
    }

    String name(int at) {
        return new String(name(archive, at), StandardCharsets.UTF_8);
    }

    // -1: not known before it is unpacked
    long crc(int at) {
        return crc(archive, at);
    }

    // False: it is damaged
    boolean unpack(int at, File to) throws IOException {
        int result = unpack(archive, at, to.getPath());
        if (result == 2)
            throw new IOException("cannot write " + to);
        return result == 0;
    }

    @Override
    public void close() {
        if (archive != 0)
            close(archive);
        archive = 0;
    }
}
