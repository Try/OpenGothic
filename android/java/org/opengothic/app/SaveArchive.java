package org.opengothic.app;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

/** Exports the savegames and settings of a game to a zip file, and reads them back. */
final class SaveArchive {
  private static final String  SETTINGS = "Gothic.ini";
  private static final String  PART_DIR = "import.part";
  // Browsers and file managers append (1) to the names of copies
  private static final Pattern SAVE     = Pattern.compile("save_slot_(\\d{1,4})(?: ?\\(\\d+\\))?\\.sav", Pattern.CASE_INSENSITIVE);

  private final File target;
  private final File part;

  SaveArchive(Game game) {
    target = game.saves;
    part   = new File(target, PART_DIR);
    }

  /** Savegames of the game by file name. */
  List<String> saves() {
    return listSaves(target);
    }

  /** Savegames that were read by read(). */
  List<String> importedSaves() {
    return listSaves(part);
    }

  boolean hasImportedSettings() {
    return new File(part, SETTINGS).isFile();
    }

  void write(OutputStream file) throws IOException {
    final List<String> names = saves();
    if(new File(target, SETTINGS).isFile())
      names.add(SETTINGS);
    final ZipOutputStream zip = new ZipOutputStream(file);
    for(String name : names) {
      final File     source = new File(target, name);
      final ZipEntry entry  = new ZipEntry(name);
      entry.setTime(source.lastModified());
      zip.putNextEntry(entry);
      try(InputStream in = new FileInputStream(source)) {
        copy(in, zip);
        }
      zip.closeEntry();
      }
    zip.finish();
    zip.flush();
    }

  /** Reads exported zip files or single savegames, without changing the game yet. */
  void read(ContentResolver resolver, List<Uri> files) throws IOException {
    discard();
    if(!part.mkdirs())
      throw new IOException("Unable to create " + part);
    for(Uri uri : files) {
      final String name = targetName(displayName(resolver, uri));
      try(InputStream in = resolver.openInputStream(uri)) {
        if(in==null)
          throw new IOException("Unable to open " + uri);
        if(name!=null)
          unpack(in, name);
        else
          readZip(in);
        }
      }
    }

  /** Moves the files from read() to the game and replaces existing ones. */
  void install(boolean settings) throws IOException {
    final List<String> names = importedSaves();
    if(settings && hasImportedSettings())
      names.add(SETTINGS);
    for(String name : names) {
      if(!new File(part, name).renameTo(new File(target, name)))
        throw new IOException("Unable to replace " + name);
      }
    discard();
    }

  void discard() throws IOException {
    GameStore.deleteTree(part);
    }

  private void readZip(InputStream in) throws IOException {
    final ZipInputStream zip = new ZipInputStream(in);
    for(ZipEntry entry = zip.getNextEntry(); entry!=null; entry = zip.getNextEntry()) {
      final String path = entry.getName().replace('\\', '/');
      final String name = targetName(path.substring(path.lastIndexOf('/')+1));
      if(name!=null && !entry.isDirectory())
        unpack(zip, name);
      }
    }

  private void unpack(InputStream in, String name) throws IOException {
    final File file = new File(part, name);
    try(OutputStream out = new FileOutputStream(file)) {
      copy(in, out);
      }
    if(!name.equals(SETTINGS) && !isSave(file) && !file.delete())
      throw new IOException("Unable to delete " + file);
    }

  // Savegames of OpenGothic are zip files, those of the original game are not
  private static boolean isSave(File file) throws IOException {
    try(InputStream in = new FileInputStream(file)) {
      return in.read()=='P' && in.read()=='K';
      }
    }

  private static String targetName(String name) {
    if(name==null)
      return null;
    if(name.equalsIgnoreCase(SETTINGS))
      return SETTINGS;
    final Matcher m = SAVE.matcher(name);
    return m.matches() ? "save_slot_" + Integer.parseInt(m.group(1)) + ".sav" : null;
    }

  private static String displayName(ContentResolver resolver, Uri uri) {
    try(Cursor c = resolver.query(uri, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) {
      return c!=null && c.moveToFirst() ? c.getString(0) : null;
      }
    }

  private static List<String> listSaves(File dir) {
    final List<String> ret   = new ArrayList<>();
    final String[]     names = dir.list();
    if(names==null)
      return ret;
    for(String name : names)
      if(name.equals(targetName(name)) && !name.equals(SETTINGS))
        ret.add(name);
    Collections.sort(ret);
    return ret;
    }

  private static void copy(InputStream in, OutputStream out) throws IOException {
    final byte[] buffer = new byte[64*1024];
    for(int size = in.read(buffer); size>=0; size = in.read(buffer))
      out.write(buffer, 0, size);
    }
  }
