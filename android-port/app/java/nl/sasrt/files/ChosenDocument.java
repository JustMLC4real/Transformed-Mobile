package nl.sasrt.files;

import android.content.Context;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.util.Log;
import java.io.File;
import java.io.FileNotFoundException;

/** A file of the player's own, as Android's screen for choosing files gives it, which the app may have to delete. */
final class ChosenDocument {
  private static final String STORAGE = "com.android.externalstorage.documents";
  /** What STORAGE calls the device itself; a card goes by the name of its folder in /storage. */
  private static final String INSIDE = "primary";

  private final Context context;
  private final Uri uri;
  private boolean isDeleted;

  ChosenDocument(Context context, Uri uri) {
    this.context = context;
    this.uri = uri;
  }

  /** What can't be deleted stays: the player still has it then, and nothing is lost. */
  void delete() {
    if (isDeleted) {
      return;
    }
    isDeleted = true;
    try {
      DocumentsContract.deleteDocument(context.getContentResolver(), uri);
    } catch (FileNotFoundException | RuntimeException e) {
      Log.w("sasrt", "a chosen file stays: " + e);
    }
  }

  /** Whether deleting it makes room in the folder; no when that can't be told. */
  boolean isOnDiskOf(File folder) {
    if (!STORAGE.equals(uri.getAuthority())) {
      return false;
    }
    String disk = DocumentsContract.getDocumentId(uri).split(":")[0];
    return folder.getPath().startsWith(disk.equals(INSIDE) ? "/storage/emulated/" : "/storage/" + disk + "/");
  }
}
