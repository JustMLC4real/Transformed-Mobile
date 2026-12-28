package nl.sasrt.files;

import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract.Document;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import java.io.Closeable;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import nl.sasrt.common.Words;

/**
 * The files in what the player chose, whatever way they come: in a folder, or packed in a zip (an .ipa is one too),
 * .rar, .7z or .tar, also when that lies in the folder or in another one.
 */
final class Supply implements Closeable {
  private static final int DEEPEST_FOLDER = 9;
  private static final int MOST_FILES = 30000;
  /** Smaller packed files are not looked into: the game isn't in those. */
  private static final int SMALLEST_INNER = 1 << 20;
  private static final long SPACE_TO_LEAVE = 200L << 20;

  private static final String ONE_OF_SEVERAL_PARTS = "(?i).*(\\.part\\d+\\.rar|\\.r\\d\\d|\\.z\\d\\d|\\.\\d\\d\\d)";
  private static final String PACKED = "(?i).*\\.(ipa|zip|rar|7z|tar|tgz|txz|tar\\.gz|tar\\.xz)";
  private static final String IN_SOMETHING_PACKED = "(?i).*\\.(ipa|zip|rar|7z|tar|tgz|txz|gz|xz)/.*";

  private static final String[] COLUMNS = {
      Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE};

  final List<SuppliedFile> files = new ArrayList<>();
  /** What is open as long as the files may be read. */
  private final List<Closeable> held = new ArrayList<>();
  private final Context context;

  private Supply(Context context) {
    this.context = context;
  }

  @Override
  public void close() {
    for (Closeable each : held) {
      try {
        each.close();
      } catch (IOException ignored) {
        // it was only read
      }
    }
    held.clear();
  }

  static Supply ofFolder(Context context, Uri tree) {
    Supply supply = new Supply(context);
    supply.addFolder(tree, DocumentsContract.getTreeDocumentId(tree), "", 0);
    return supply;
  }

  static Supply ofFile(Context context, Uri file) throws IOException {
    if (nameOf(context, file).matches(ONE_OF_SEVERAL_PARTS)) {
      throw new IOException(Words.say("something packed in parts has to be unpacked first"));
    }
    Supply supply = new Supply(context);
    try {
      supply.addPacked(supply.open(file, -1), "", new ChosenDocument(context, file));
    } catch (IOException | RuntimeException e) {
      supply.close();
      throw e;
    }
    return supply;
  }

  private static String nameOf(Context context, Uri file) {
    String[] columns = {OpenableColumns.DISPLAY_NAME};
    try (Cursor found = context.getContentResolver().query(file, columns, null, null, null)) {
      if (found != null && found.moveToNext() && found.getString(0) != null) {
        return found.getString(0);
      }
    } catch (RuntimeException ignored) {
      // without a name it is judged by what is in it
    }
    return "";
  }

  // ---- a folder

  private static final class Folder {
    final String id;
    final String path;

    Folder(String id, String path) {
      this.id = id;
      this.path = path;
    }
  }

  private void addFolder(Uri tree, String id, String path, int depth) {
    if (depth > DEEPEST_FOLDER || files.size() > MOST_FILES) {
      return;
    }
    List<Folder> folders = new ArrayList<>();
    Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, id);
    try (Cursor found = context.getContentResolver().query(children, COLUMNS, null, null, null)) {
      while (found != null && found.moveToNext()) {
        String childId = found.getString(0);
        String name = found.getString(1);
        if (childId == null || name == null) {
          continue;
        }
        if (Document.MIME_TYPE_DIR.equals(found.getString(2))) {
          folders.add(new Folder(childId, path + name + "/"));
        } else {
          Uri file = DocumentsContract.buildDocumentUriUsingTree(tree, childId);
          files.add(fileInFolder(file, path + name, found.getLong(3)));
        }
      }
    }
    for (Folder folder : folders) {
      addFolder(tree, folder.id, folder.path, depth + 1);
    }
  }

  private SuppliedFile fileInFolder(Uri file, String path, long size) {
    SuppliedFile supplied = new SuppliedFile(path, size) {
      @Override
      InputStream open() throws IOException {
        InputStream in = context.getContentResolver().openInputStream(file);
        if (in == null) {
          throw new IOException(path);
        }
        return in;
      }

      @Override
      FileZone zone() throws IOException {
        return Supply.this.open(file, size);
      }
    };
    supplied.document = new ChosenDocument(context, file);
    return supplied;
  }

  // ---- reading from any place

  /** A file to read from any place in it; when Android only hands it over from front to back, a copy of it. */
  private FileZone open(Uri file, long expectedSize) throws IOException {
    ParcelFileDescriptor descriptor = context.getContentResolver().openFileDescriptor(file, "r");
    if (descriptor == null) {
      throw new IOException(file.getLastPathSegment());
    }
    FileInputStream in = new ParcelFileDescriptor.AutoCloseInputStream(descriptor);
    long size = descriptor.getStatSize();
    if (size > 0) {
      held.add(in);
      return new FileZone(in, descriptor.getFd(), 0, size);
    }
    in.close();
    InputStream stream = context.getContentResolver().openInputStream(file);
    if (stream == null) {
      throw new IOException(file.getLastPathSegment());
    }
    return copy(stream, expectedSize);
  }

  /** A copy that has no name any more: it goes when it is closed. */
  private FileZone copy(InputStream from, long size) throws IOException {
    File copy = File.createTempFile("chosen", null, context.getCacheDir());
    try (InputStream in = from; OutputStream out = new FileOutputStream(copy)) {
      if (size > context.getCacheDir().getUsableSpace() - SPACE_TO_LEAVE) {
        throw new IOException(Words.say("there is not enough free space on the device."));
      }
      byte[] block = new byte[1 << 20];
      int count;
      while ((count = in.read(block)) > 0) {
        out.write(block, 0, count);
      }
      ParcelFileDescriptor descriptor = ParcelFileDescriptor.open(copy, ParcelFileDescriptor.MODE_READ_ONLY);
      FileInputStream opened = new ParcelFileDescriptor.AutoCloseInputStream(descriptor);
      held.add(opened);
      return new FileZone(opened, descriptor.getFd(), 0, copy.length());
    } finally {
      copy.delete();
    }
  }

  // ---- something packed

  private void addPacked(FileZone zone, String path, ChosenDocument document) throws IOException {
    int before = files.size();
    List<SuppliedFile> zipped = ZipReader.isZip(zone) ? ZipReader.list(zone, path) : null;
    if (zipped != null) {
      files.addAll(zipped);
    } else {
      addArchive(zone, path);
    }
    for (SuppliedFile file : files.subList(before, files.size())) {
      file.document = document;
      file.isPacked = true;
    }
  }

  /** A .rar, .7z, .tar and the like. */
  private void addArchive(FileZone zone, String path) throws IOException {
    FileZone whole = zone.start == 0 ? zone : copy(zone.stream(0, zone.size), zone.size);
    Archive archive = new Archive(ParcelFileDescriptor.fromFd(whole.descriptor));
    held.add(archive);
    while (archive.next()) {
      if (archive.size() >= 0) {
        String name = archive.name().replaceFirst("^(\\./)+", "");
        files.add(fileInArchive(archive, path + name, archive.size(), archive.number()));
      }
    }
  }

  private static SuppliedFile fileInArchive(Archive archive, String path, long size, int number) {
    return new SuppliedFile(path, size, number) {
      @Override
      InputStream open() throws IOException {
        return archive.stream(number, size);
      }

      @Override
      FileZone zone() {
        return null;
      }
    };
  }

  /** The zips and .ipa files among the files, opened too: their files come after the others. */
  void openInner() throws IOException {
    IOException problem = null;
    for (SuppliedFile file : new ArrayList<>(files)) {
      if (!file.path.matches(PACKED) || file.size < SMALLEST_INNER) {
        continue;
      }
      try {
        FileZone zone = file.zone();
        addPacked(zone != null ? zone : copy(file.open(), file.size), file.path + "/", file.document);
      } catch (IOException e) {
        problem = e;
      }
    }
    if (problem != null && files.stream().noneMatch(file -> file.path.matches(IN_SOMETHING_PACKED))) {
      throw problem;
    }
  }
}
