package nl.sasrt.sound;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.HashSet;
import java.util.Set;
import nl.sasrt.common.SafeFiles;

/**
 * The start screen's own small sound packages, some 15 MB: the few banks and pieces of music that it plays (Sound),
 * out of the player's PC version. With these it has its sound before the large packages are there.
 */
public final class Sounds {
  /** Something to read, that is opened only when it is needed. */
  interface Source {
    InputStream open() throws IOException;
  }

  public static final String BANKS = "Data/sound/SoundBanks.pck";
  public static final String STREAMS = "Data/sound/StreamsMulti.pck";
  private static final String CODE_BOOKS = "Data/sound/books.bin";

  /**
   * By the game's own numbers: Init, ASN_Music, ASN_UI_FE, ASN_UI_Ingame and ASN_Weapons: all that the start screen's
   * sounds reach.
   */
  private static final Set<Integer> WANTED_BANKS =
      numbers(1355168291L, 4253180977L, 2849596262L, 3534788818L, 268955271L);

  /** The loading music, the main menu's, the options', and the short pieces between them. */
  private static final Set<Integer> WANTED_STREAMS = numbers(918020351L, 361425586L, 571956658L, 416319396L, 45820256L,
      653190132L, 704311217L, 46609634L, 498303737L, 728903439L, 355394724L);

  private static Set<Integer> numbers(long... numbers) {
    Set<Integer> set = new HashSet<>();
    for (long number : numbers) {
      set.add((int) number);
    }
    return set;
  }

  public static File folder(File appFolder) {
    return new File(appFolder, "sound");
  }

  /** Whether they are in this folder: the code books come last. */
  public static boolean areIn(File folder) {
    return new File(folder, CODE_BOOKS).isFile();
  }

  public static Source file(File file) {
    return () -> new FileInputStream(file);
  }

  public static void make(Source banks, Source streams, byte[] program, File folder) throws IOException {
    File smallBanks = new File(folder, BANKS);
    File smallStreams = new File(folder, STREAMS);
    File codeBooks = new File(folder, CODE_BOOKS);
    codeBooks.delete();
    codeBooks.getParentFile().mkdirs();
    SoundPackage.copySome(banks, true, WANTED_BANKS, smallBanks);
    SoundPackage.copySome(streams, false, WANTED_STREAMS, smallStreams);
    SafeFiles.settle(smallBanks, smallStreams);
    SafeFiles.write(codeBooks, CodeBooks.of(program));
  }
}
