package nl.sasrt.game;

import android.content.Context;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.nio.file.Files;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Arrays;
import nl.sasrt.common.Bytes;

/**
 * The translated game as it comes with the app: what is the same in the PC version's program was left out of it
 * (scripts/android/take_out.py, which also tells what is in holes.bin), and is put back here out of the player's own.
 */
public final class Image {
  private static final int SUM_SIZE = 32;

  /** The stretches that were left out, as holes.bin lists them. */
  private static final class Holes {
    final int count;
    final byte[] sumOfStretches = new byte[SUM_SIZE];
    final byte[] sumOfImage = new byte[SUM_SIZE];
    private final ByteBuffer list;

    // the stretch that the list is at
    int inImage;
    int inProgram;
    int size;

    Holes(Context context) throws IOException {
      list = Bytes.littleEndian(asset(context, "holes.bin"));
      count = list.getInt();
      list.get(sumOfStretches);
      list.get(sumOfImage);
    }

    void next() {
      inImage = list.getInt();
      inProgram = list.getInt();
      size = list.getInt();
    }
  }

  private static byte[] asset(Context context, String name) throws IOException {
    try (InputStream in = context.getAssets().open(name)) {
      return Bytes.readAll(in);
    }
  }

  private static MessageDigest sha256() {
    try {
      return MessageDigest.getInstance("SHA-256");
    } catch (NoSuchAlgorithmException e) {
      throw new RuntimeException(e);
    }
  }

  /** Whether this is the program that the app needs. */
  public static boolean fits(Context context, byte[] program) throws IOException {
    Holes holes = new Holes(context);
    MessageDigest sum = sha256();
    for (int i = 0; i < holes.count; i++) {
      holes.next();
      if (holes.inProgram + holes.size > program.length) {
        return false;
      }
      sum.update(program, holes.inProgram, holes.size);
    }
    return Arrays.equals(holes.sumOfStretches, sum.digest());
  }

  static void make(Context context, File programFile, File to) throws IOException {
    byte[] image = asset(context, "game.so");
    byte[] program = Files.readAllBytes(programFile.toPath());
    Holes holes = new Holes(context);
    for (int i = 0; i < holes.count; i++) {
      holes.next();
      if (holes.inProgram + holes.size > program.length) {
        throw new IOException(programFile.getName());
      }
      System.arraycopy(program, holes.inProgram, image, holes.inImage, holes.size);
    }
    if (!Arrays.equals(holes.sumOfImage, sha256().digest(image))) {
      throw new IOException(programFile.getName());
    }
    try (OutputStream out = new FileOutputStream(to)) {
      out.write(image);
    }
  }
}
