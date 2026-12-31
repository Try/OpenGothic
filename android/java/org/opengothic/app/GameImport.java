package org.opengothic.app;

import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.text.format.Formatter;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** Copies a game from a folder chosen by the user. Outlives the activity, for example when the screen rotates. */
final class GameImport {
  private static final String[] SOURCE_DIRS = {"data", "_work", "system"};

  private static GameImport current;

  private final Context    context;
  private final GameStore  store;
  private final Uri        tree;
  private final Handler    ui        = new Handler(Looper.getMainLooper());
  private volatile boolean cancelled = false;
  private Listener         listener;
  private int              percent   = -1;

  interface Listener {
    void onProgress(int percent);
    /** Without error and id, the import was cancelled. */
    void onFinished(String id, String error);
    }

  private static final class Entry {
    final Uri    uri;
    final String path;
    final long   size;

    Entry(Uri uri, String path, long size) {
      this.uri  = uri;
      this.path = path;
      this.size = size;
      }
    }

  private static final class ImportException extends Exception {
    ImportException(String message) {
      super(message);
      }
    }

  private GameImport(Context context, Uri tree) {
    this.context = context;
    this.store   = new GameStore(context);
    this.tree    = tree;
    }

  static GameImport current() {
    return current;
    }

  static void start(Context context, Uri tree) {
    if(current!=null)
      return;
    current = new GameImport(context.getApplicationContext(), tree);
    new Thread(current::run, "Game import").start();
    }

  void setListener(Listener listener) {
    this.listener = listener;
    if(listener!=null)
      listener.onProgress(percent);
    }

  void cancel() {
    cancelled = true;
    }

  private void run() {
    String id    = store.newId();
    String error = null;
    try {
      context.getContentResolver().takePersistableUriPermission(tree, Intent.FLAG_GRANT_READ_URI_PERMISSION);
      copyGame(id);
      }
    catch(ImportException e) {
      error = e.getMessage();
      }
    catch(Exception e) {
      // Document providers may throw any runtime exception
      Log.e(GameStore.TAG, "Unable to import game files", e);
      error = context.getString(R.string.copy_failed, String.valueOf(e.getMessage()));
      }
    if(error!=null || cancelled)
      id = null;
    store.cleanup();
    try {
      context.getContentResolver().releasePersistableUriPermission(tree, Intent.FLAG_GRANT_READ_URI_PERMISSION);
      }
    catch(SecurityException e) {
      Log.i(GameStore.TAG, "No permission to release");
      }

    final String finalId    = id;
    final String finalError = cancelled ? null : error;
    ui.post(() -> {
      current = null;
      if(listener!=null)
        listener.onFinished(finalId, finalError);
      });
    }

  private void copyGame(String id) throws IOException, ImportException {
    if(!store.isAvailable())
      throw new ImportException(context.getString(R.string.no_storage));

    final List<Entry> files = new ArrayList<>();
    listFiles(DocumentsContract.getTreeDocumentId(tree), "", files);
    if(cancelled)
      return;

    long    total      = 0;
    boolean hasData    = false;
    boolean hasScripts = false;
    for(Entry e : files) {
      final String path = e.path.toLowerCase(Locale.ROOT);
      total      += e.size;
      hasData    |= path.startsWith("data/");
      hasScripts |= path.startsWith("_work/data/scripts/_compiled/");
      }
    if(!hasData || !hasScripts)
      throw new ImportException(context.getString(R.string.wrong_folder));

    // An interrupted copy keeps its temporary name and never looks like an installed game
    final File target = store.partDir(id);
    if(!target.mkdirs())
      throw new IOException("Unable to create " + target);
    if(target.getUsableSpace()<total)
      throw new ImportException(context.getString(R.string.no_space, Formatter.formatFileSize(context, total)));

    copyFiles(files, target, total);
    if(!cancelled)
      store.install(id, GameStore.detectName(target));
    }

  private void listFiles(String parent, String path, List<Entry> out) throws IOException {
    final String[] columns = {Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME,
                              Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE};
    final Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, parent);
    try(Cursor c = context.getContentResolver().query(children, columns, null, null, null)) {
      if(c==null)
        throw new IOException("Unable to list /" + path);
      while(c.moveToNext() && !cancelled) {
        final String id   = c.getString(0);
        final String name = c.getString(1);
        if(name==null || name.isEmpty() || name.equals(".") || name.equals("..") || name.contains("/"))
          continue;
        if(path.isEmpty() && !isSourceDir(name))
          continue;
        if(Document.MIME_TYPE_DIR.equals(c.getString(2)))
          listFiles(id, path + name + "/", out);
        else
          out.add(new Entry(DocumentsContract.buildDocumentUriUsingTree(tree, id), path + name, c.getLong(3)));
        }
      }
    }

  private static boolean isSourceDir(String name) {
    for(String dir : SOURCE_DIRS)
      if(dir.equalsIgnoreCase(name))
        return true;
    return false;
    }

  private void copyFiles(List<Entry> files, File target, long total) throws IOException {
    final ContentResolver resolver = context.getContentResolver();
    final byte[]          buffer   = new byte[1024*1024];
    long                  copied   = 0;
    int                   last     = -1;
    for(Entry e : files) {
      final File file = new File(target, e.path);
      final File dir  = file.getParentFile();
      if(dir!=null && !dir.isDirectory() && !dir.mkdirs())
        throw new IOException("Unable to create " + dir);
      try(InputStream  in  = resolver.openInputStream(e.uri);
          OutputStream out = new FileOutputStream(file)) {
        if(in==null)
          throw new IOException("Unable to open " + e.path);
        for(int size = in.read(buffer); size>=0; size = in.read(buffer)) {
          if(cancelled)
            return;
          out.write(buffer, 0, size);
          copied += size;
          final int next = total>0 ? (int)Math.min(100, copied*100/total) : 0;
          if(next!=last) {
            last = next;
            ui.post(() -> showProgress(next));
            }
          }
        }
      }
    }

  private void showProgress(int percent) {
    this.percent = percent;
    if(listener!=null)
      listener.onProgress(percent);
    }
  }
