package nl.sasrt.files;

import java.io.IOException;
import java.io.InputStream;
import nl.sasrt.common.Bytes;

/** A file in what the player chose (Supply): in a folder, or packed in something. */
abstract class SuppliedFile {
  private static final int ANY_ORDER = -1;

  /** Its folders and name, within what was chosen; what is in a packed file is as in a folder of that name. */
  final String path;
  final long size;
  /**
   * Its number in an archive that is read from front to back (Archive), less than 0 when it can be read at any time.
   */
  final int order;
  private byte[] kept; // (going back in an archive takes long)
  /** What the player chose: this file itself, or what it is packed in. */
  ChosenDocument document;
  boolean isPacked;

  SuppliedFile(String path, long size) {
    this(path, size, ANY_ORDER);
  }

  SuppliedFile(String path, long size, int order) {
    this.path = path;
    this.size = size;
    this.order = order;
  }

  boolean isInOrder() {
    return order >= 0;
  }

  abstract InputStream open() throws IOException;

  /** Where it lies as it is, or null when it is packed. */
  abstract FileZone zone() throws IOException;

  /** All that is in it; an error when it is larger than expected. */
  byte[] readAll(int most) throws IOException {
    if (kept != null) {
      return kept;
    }
    if (size > most) {
      throw new IOException(path);
    }
    try (InputStream in = open()) {
      byte[] data = Bytes.read(in, (int) size);
      if (data.length != size) {
        throw new IOException(path);
      }
      if (isInOrder()) {
        kept = data;
      }
      return data;
    }
  }
}
