package nl.sasrt.files;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;
import nl.sasrt.common.SafeFiles;
import nl.sasrt.common.Words;
import nl.sasrt.sound.Sounds;

/**
 * Copies the files that the player chose, and makes out of them, as soon as the files for it are there, the start
 * screen's look and its sound, which come together, and then the look of the race screen.
 */
final class FileCopier {
  /** What the start screen itself needs comes first: for its pictures, with the key to them, and for its sound. */
  private static final List<String> FIRST =
      Arrays.asList(PcVersion.PROGRAM, PcVersion.FRONTEND_LIST, PcVersion.FRONTEND_PART, Sounds.BANKS, Sounds.STREAMS);
  private static final long SPACE_TO_LEAVE = 200L << 20;
  /**
   * Originals this large go as soon as each is copied, to make room for the next. The others go at the end: the player
   * has to be able to choose them again when the copying was broken off, and by the lists the app knows the game.
   */
  private static final long GOES_AT_ONCE = 16 << 20;
  /** After how many bytes it tells again how far it is. */
  private static final long STEP_SHOWN = 8 << 20;

  private final GameFiles files;
  private final Art art;
  private final File soundFolder;
  private final GameFiles.Progress progress;
  private final byte[] block = new byte[1 << 20];

  private final List<String> left = new ArrayList<>();
  /** All that the player chose, for when the originals are to go. */
  private final List<SuppliedFile> chosen = new ArrayList<>();
  private long bytesDone;
  private long bytesInAll;
  private long bytesShown;
  private boolean isFrontendNew;
  private boolean hasLook;
  private boolean hasSound;
  private boolean isSoundNew;

  FileCopier(GameFiles files, File appFolder, GameFiles.Progress progress) {
    this.files = files;
    this.progress = progress;
    art = files.art;
    soundFolder = Sounds.folder(appFolder);
    hasSound = Sounds.areIn(soundFolder);
  }

  /** Does all of it. Gives what is wrong with the player's files, or null; other problems come as an exception. */
  String run() throws IOException {
    listWhatIsLeft();
    chosen.addAll(files.pc == null ? Collections.emptyList() : files.pc.values());
    chosen.addAll(files.ios == null ? Collections.emptyList() : files.ios.values());
    if (files.folder.getUsableSpace() < roomNeeded() + SPACE_TO_LEAVE) {
      throw new IOException(Words.say("there is not enough free space on the device."));
    }
    boolean iosComesLast = areBothInOneArchive();
    makeWhatCan(!iosComesLast);
    while (!left.isEmpty()) {
      String name = left.get(0);
      SuppliedFile original = files.pc.get(name);
      copy(name, original);
      left.remove(0);
      String problem = problemOfCopied(name);
      if (problem != null) {
        return problem;
      }
      if (goesAtOnce(original)) {
        original.document.delete();
      }
      if (name.startsWith(PcVersion.FRONTEND)) {
        isFrontendNew = true;
      }
      makeWhatCan(!iosComesLast);
    }
    makeWhatCan(true);
    if (files.deletesCopies && files.missing() == null) {
      files.closeChosen();
      for (SuppliedFile original : chosen) {
        original.document.delete();
      }
    }
    return null;
  }

  // ---- the player's own copies

  /** Only a file by itself: of what is packed, each file is needed until the last. */
  private boolean goesAtOnce(SuppliedFile original) {
    return files.deletesCopies && !original.isPacked && original.size >= GOES_AT_ONCE;
  }

  /** The most that the copies take beside what is there now, while originals go that were on the same disk. */
  private long roomNeeded() {
    long taken = 0;
    long most = 0;
    for (String name : left) {
      SuppliedFile original = files.pc.get(name);
      taken += original.size;
      most = Math.max(most, taken);
      if (goesAtOnce(original) && original.document.isOnDiskOf(files.folder)) {
        taken -= original.size;
      }
    }
    return most;
  }

  // ---- copying

  private void listWhatIsLeft() {
    if (files.pc == null) {
      return;
    }
    for (String name : files.pc.keySet()) {
      File file = new File(files.folder, name);
      new File(files.folder, name + SafeFiles.UNFINISHED).delete();
      long size = files.pc.get(name).size;
      if (!file.isFile() || file.length() != size) {
        left.add(name);
        bytesInAll += size;
      }
    }
    left.sort(Comparator.comparingInt(this::turn));
  }

  /** The files with the lowest go first. An archive has its own order. */
  private int turn(String name) {
    SuppliedFile file = files.pc.get(name);
    if (file.isInOrder()) {
      return file.order;
    }
    return FIRST.contains(name) ? FIRST.indexOf(name) - 100 : -1;
  }

  /** Then the one has to be read after the other: going back in an archive takes long. */
  private boolean areBothInOneArchive() {
    return files.ios != null && files.pc != null && !left.isEmpty() && files.ios.get(IosVersion.LIST).isInOrder()
        && files.pc.get(left.get(0)).isInOrder();
  }

  private void copy(String name, SuppliedFile from) throws IOException {
    File to = new File(files.folder, name);
    File unfinished = new File(files.folder, name + SafeFiles.UNFINISHED);
    to.getParentFile().mkdirs();
    show(name);
    long copied = 0;
    try (InputStream in = from.open(); OutputStream out = new FileOutputStream(unfinished)) {
      int count;
      while ((count = in.read(block)) > 0) {
        out.write(block, 0, count);
        bytesDone += count;
        copied += count;
        if (bytesDone - bytesShown >= STEP_SHOWN) {
          bytesShown = bytesDone;
          show(name);
        }
      }
    }
    SafeFiles.settle(unfinished);
    if (copied != from.size || unfinished.length() != from.size) {
      unfinished.delete();
      throw new IOException(name);
    }
    if (!unfinished.renameTo(to)) {
      throw new IOException(name);
    }
    show(name);
  }

  private void show(String what) {
    progress.at(what, bytesDone, bytesInAll);
  }

  /**
   * What is wrong with a file that has just been copied, as far as it can be told by then; or null. What is wrong does
   * not stay.
   */
  private String problemOfCopied(String name) throws IOException {
    if (name.equals(PcVersion.PROGRAM)) {
      File program = new File(files.folder, name);
      if (!files.isRightProgram(program)) {
        program.delete();
        return PcVersion.isOther(name);
      }
      Packs.takeKey(program);
    }
    if (!Packs.canReadLists()) {
      return null; // (the key to them is in the program, which can come after them in an archive)
    }
    for (String pack : PcVersion.PACKS) {
      boolean isNew = name.equals(PcVersion.PROGRAM) || name.startsWith(pack + ".");
      if (isNew && isHere(pack + Packs.LIST)) {
        String wrong = deleteWrongPart(pack);
        if (wrong != null) {
          return PcVersion.isCutOff(wrong);
        }
        if (files.dropWrongList(pack)) {
          return PcVersion.isOther(pack + Packs.LIST);
        }
      }
    }
    return null;
  }

  /** Looks whether the parts of a pack that are here are as long as its list says. */
  private String deleteWrongPart(String pack) throws IOException {
    File list = new File(files.folder, pack + Packs.LIST);
    long[] sizes = Packs.sizes(Files.readAllBytes(list.toPath()));
    if (sizes == null) {
      list.delete();
      return pack + Packs.LIST;
    }
    for (int i = 0; i < sizes.length; i++) {
      String name = Packs.partName(pack, i);
      File part = new File(files.folder, name);
      if (sizes[i] > 0 && !left.contains(name) && part.length() < sizes[i]) {
        part.delete();
        return name;
      }
    }
    return null;
  }

  // ---- making

  private boolean isHere(String name) {
    return !left.contains(name) && new File(files.folder, name).isFile();
  }

  private void makeWhatCan(boolean mayReadIos) throws IOException {
    boolean canMakeSound = isHere(PcVersion.PROGRAM) && isHere(Sounds.BANKS) && isHere(Sounds.STREAMS);
    if (!hasSound && canMakeSound) {
      makeSound();
    }
    if (!isHere(PcVersion.PROGRAM) || !isHere(PcVersion.FRONTEND_LIST) || !isHere(PcVersion.FRONTEND_PART)) {
      return;
    }
    if (!hasLook && (hasSound || !isSoundNear())) {
      makeLook();
    }
    if (hasLook) {
      makeTouch(mayReadIos);
    }
  }

  /** Whether the files for the sound come next. In an archive with an order of its own they may be the last. */
  private boolean isSoundNear() {
    return files.pc != null && !files.pc.get(Sounds.STREAMS).isInOrder();
  }

  private void makeSound() throws IOException {
    if (files.pc != null) {
      byte[] program = Files.readAllBytes(new File(files.folder, PcVersion.PROGRAM).toPath());
      Sounds.make(Sounds.file(new File(files.folder, Sounds.BANKS)),
          Sounds.file(new File(files.folder, Sounds.STREAMS)), program, soundFolder);
    }
    hasSound = true;
    isSoundNew = true;
    if (hasLook) {
      progress.hasSound();
    }
  }

  private void makeLook() throws IOException {
    if (!art.hasMenu() || isFrontendNew) {
      show(Words.say("Unpacking the pictures"));
      art.makeMenu(data());
    }
    if (isFrontendNew) {
      art.forgetTouch();
    }
    hasLook = true;
    if (isSoundNew) {
      progress.hasSound(); // (first, so that the music is there when the pictures come)
    }
    progress.hasLook();
  }

  private void makeTouch(boolean mayReadIos) throws IOException {
    if (mayReadIos && files.ios != null) {
      show(Words.say("Reading the iOS version"));
      art.forgetTouch();
      IosVersion.keep(files.ios, art);
      files.ios = null;
    }
    if (files.ios == null && art.hasIos() && !art.hasTouch() && !art.lacksTouch()) {
      show(Words.say("Making the touch buttons"));
      art.makeTouch(data());
    }
  }

  private File data() {
    return new File(files.folder, "Data");
  }
}
