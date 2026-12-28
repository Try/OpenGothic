package org.opengothic.app;

import android.content.Context;
import android.util.Log;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.Charset;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Properties;
import java.util.TreeMap;

/** Installed games. Large files are in external app storage, savegames and settings in internal storage. */
final class GameStore {
  static final String TAG = "app";

  private static final String GAMES      = "games";
  private static final String PROPERTIES = "game.properties";
  private static final String PART       = ".part";
  private static final String OLD_DIR    = "Gothic2";

  private final File external;
  private final File internal;

  GameStore(Context context) {
    external = context.getExternalFilesDir(null);
    internal = context.getFilesDir();
    }

  boolean isAvailable() {
    return external!=null;
    }

  List<Game> list() {
    final List<Game> ret  = new ArrayList<>();
    final File[]     dirs = new File(internal, GAMES).listFiles();
    if(dirs==null || !isAvailable())
      return ret;
    for(File dir : dirs) {
      final Properties p = new Properties();
      try(InputStream in = new FileInputStream(new File(dir, PROPERTIES))) {
        p.load(in);
        }
      catch(IOException | IllegalArgumentException e) {
        Log.e(TAG, "Unable to read " + dir, e);
        continue;
        }
      final String id = dir.getName();
      ret.add(new Game(id, p.getProperty("name", id), p.getProperty("mod", ""), filesDir(id), dir));
      }
    // Identifiers are creation times
    Collections.sort(ret, (a, b) -> a.id.compareTo(b.id));
    return ret;
    }

  void save(String id, String name, String mod) throws IOException {
    final File dir = savesDir(id);
    if(!dir.isDirectory() && !dir.mkdirs())
      throw new IOException("Unable to create " + dir);
    final Properties p = new Properties();
    p.setProperty("name", name);
    p.setProperty("mod",  mod);
    final File temp = new File(dir, PROPERTIES + PART);
    try(OutputStream out = new FileOutputStream(temp)) {
      p.store(out, null);
      }
    move(temp, new File(dir, PROPERTIES));
    }

  String newId() {
    return String.valueOf(System.currentTimeMillis());
    }

  File partDir(String id) {
    return new File(new File(external, GAMES), id + PART);
    }

  void install(String id, String name) throws IOException {
    move(partDir(id), filesDir(id));
    save(id, name, "");
    }

  /** Removes the game from the list. The remaining files are deleted by cleanup(). */
  void remove(Game game) throws IOException {
    if(game.files.exists())
      move(game.files, partDir(game.id));
    deleteTree(game.saves);
    }

  /** Deletes incomplete and removed games. Must not run during an import. */
  void cleanup() {
    final File[] dirs = new File(external, GAMES).listFiles();
    if(dirs==null)
      return;
    for(File dir : dirs) {
      if(!dir.getName().endsWith(PART))
        continue;
      try {
        deleteTree(dir);
        }
      catch(IOException e) {
        Log.e(TAG, "Unable to clean up", e);
        }
      }
    }

  /** Adopts the single game of app versions without a game list. */
  void migrate() {
    final File old = findChild(external, OLD_DIR);
    if(old==null)
      return;
    final String id = newId();
    try {
      final File files = filesDir(id);
      final File games = files.getParentFile();
      if(games!=null && !games.isDirectory() && !games.mkdirs())
        throw new IOException("Unable to create " + games);
      move(old, files);
      save(id, detectName(files), "");
      final File[] saves = internal.listFiles();
      if(saves==null)
        return;
      for(File f : saves) {
        final String name = f.getName();
        if(name.endsWith(".sav") || name.equals("Gothic.ini") || name.equals("log.txt") || name.equals("crash.log"))
          move(f, new File(savesDir(id), name));
        }
      }
    catch(IOException e) {
      Log.e(TAG, "Unable to adopt the existing game", e);
      }
    }

  static boolean isComplete(File files) {
    return findPath(files, "Data")!=null && findPath(files, "_work", "Data", "Scripts", "_compiled")!=null;
    }

  static String detectName(File files) {
    final File data   = findPath(files, "Data");
    final File system = findPath(files, "System");
    if(findChild(data, "Worlds_Addon.vdf")!=null)
      return "Gothic II: Night of the Raven";
    if(findChild(system, "Gothic2.exe")!=null)
      return "Gothic II";
    return "Gothic";
    }

  /** Titles of the installed mods by the name of their ini file. */
  static Map<String,String> findMods(Game game) {
    final Map<String,String> ret    = new TreeMap<>(String.CASE_INSENSITIVE_ORDER);
    final File               system = findChild(game.files, "System");
    final File[]             files  = system==null ? null : system.listFiles();
    if(files==null)
      return ret;
    for(File f : files) {
      if(!f.getName().toLowerCase(Locale.ROOT).endsWith(".ini"))
        continue;
      final String title = readModTitle(f);
      if(title!=null)
        ret.put(f.getName(), title);
      }
    return ret;
    }

  // A mod lists its archives in [FILES] VDF; ini files of the game itself have no such entry
  private static String readModTitle(File ini) {
    String  section = "";
    String  title   = ini.getName();
    boolean isMod   = false;
    try(BufferedReader in = new BufferedReader(new InputStreamReader(new FileInputStream(ini), Charset.forName("windows-1252")))) {
      for(String line = in.readLine(); line!=null; line = in.readLine()) {
        line = line.trim();
        if(line.startsWith("[")) {
          section = line.toUpperCase(Locale.ROOT);
          continue;
          }
        final int split = line.indexOf('=');
        if(split<0)
          continue;
        final String key   = line.substring(0, split).trim();
        final String value = line.substring(split+1).trim();
        if(value.isEmpty())
          continue;
        if(section.equals("[FILES]") && key.equalsIgnoreCase("VDF"))
          isMod = true;
        if(section.equals("[INFO]") && key.equalsIgnoreCase("Title"))
          title = value;
        }
      }
    catch(IOException e) {
      Log.e(TAG, "Unable to read " + ini, e);
      }
    return isMod ? title : null;
    }

  private File filesDir(String id) {
    return new File(new File(external, GAMES), id);
    }

  private File savesDir(String id) {
    return new File(new File(internal, GAMES), id);
    }

  private static File findPath(File dir, String... names) {
    for(String name : names)
      dir = findChild(dir, name);
    return dir;
    }

  // Game files come from Windows, so the case of names varies
  private static File findChild(File dir, String name) {
    final File[] files = dir==null ? null : dir.listFiles();
    if(files==null)
      return null;
    for(File f : files)
      if(f.getName().equalsIgnoreCase(name))
        return f;
    return null;
    }

  private static void move(File from, File to) throws IOException {
    if(!from.renameTo(to))
      throw new IOException("Unable to rename " + from + " to " + to);
    }

  static void deleteTree(File file) throws IOException {
    final File[] files = file.listFiles();
    if(files!=null) {
      for(File f : files)
        deleteTree(f);
      }
    if(file.exists() && !file.delete())
      throw new IOException("Unable to delete " + file);
    }
  }
