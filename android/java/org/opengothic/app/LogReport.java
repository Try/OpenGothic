package org.opengothic.app;

import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.os.Build;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.PrintStream;
import java.util.Date;

/** Collects everything that is known about the last runs of the game. */
final class LogReport {
  private static final int MAX_EXITS      = 5;
  private static final int MIN_TRACE_TEXT = 6;

  private LogReport() {
    }

  static void write(Context context, PrintStream out) {
    out.println("Created: " + new Date());
    out.println("Device: " + Build.MANUFACTURER + " " + Build.MODEL);
    if(Build.VERSION.SDK_INT>=Build.VERSION_CODES.S)
      out.println("Chipset: " + Build.SOC_MANUFACTURER + " " + Build.SOC_MODEL);
    out.println("Android: " + Build.VERSION.RELEASE + " (API " + Build.VERSION.SDK_INT + ")");

    if(Build.VERSION.SDK_INT>=Build.VERSION_CODES.R)
      writeExits(context, out);
    for(Game game : new GameStore(context).list()) {
      out.println();
      out.println("=== game: " + game.name + (game.mod.isEmpty() ? "" : ", mod " + game.mod) + " ===");
      writeFile(new File(game.saves, "crash.log"), out);
      writeFile(new File(game.saves, "log.txt"), out);
      }
    writeLogcat(out);
    }

  private static void writeExits(Context context, PrintStream out) {
    if(Build.VERSION.SDK_INT<Build.VERSION_CODES.R)
      return;
    final ActivityManager manager = context.getSystemService(ActivityManager.class);
    for(ApplicationExitInfo info : manager.getHistoricalProcessExitReasons(null, 0, MAX_EXITS)) {
      out.println();
      out.println("=== process exit, " + new Date(info.getTimestamp()) + " ===");
      out.println(info);
      if(info.getReason()!=ApplicationExitInfo.REASON_CRASH_NATIVE)
        continue;
      try(InputStream trace = info.getTraceInputStream()) {
        if(trace!=null)
          writeText(new BufferedInputStream(trace), out);
        }
      catch(IOException e) {
        out.println("Unable to read the trace: " + e);
        }
      }
    }

  // Native crash traces are binary protobuf messages; the readable parts include the backtrace
  private static void writeText(InputStream in, PrintStream out) throws IOException {
    final StringBuilder text = new StringBuilder();
    for(int c = in.read(); c>=0; c = in.read()) {
      if(c>=' ' && c<='~') {
        text.append((char)c);
        continue;
        }
      if(text.length()>=MIN_TRACE_TEXT)
        out.println(text);
      text.setLength(0);
      }
    if(text.length()>=MIN_TRACE_TEXT)
      out.println(text);
    }

  private static void writeFile(File file, PrintStream out) {
    out.println();
    if(!file.exists()) {
      out.println("=== " + file.getName() + ": none ===");
      return;
      }
    out.println("=== " + file.getName() + ", " + new Date(file.lastModified()) + " ===");
    try(InputStream in = new FileInputStream(file)) {
      copy(in, out);
      }
    catch(IOException e) {
      out.println("Unable to read the file: " + e);
      }
    }

  // Without permissions, logcat returns only messages of this app
  private static void writeLogcat(PrintStream out) {
    out.println();
    out.println("=== logcat ===");
    try {
      final Process logcat = new ProcessBuilder("logcat", "-d", "-b", "main,system,crash", "-v", "threadtime")
          .redirectErrorStream(true).start();
      try(InputStream in = logcat.getInputStream()) {
        copy(in, out);
        }
      }
    catch(IOException e) {
      out.println("Unable to run logcat: " + e);
      }
    }

  private static void copy(InputStream in, PrintStream out) throws IOException {
    final byte[] buffer = new byte[64*1024];
    for(int size = in.read(buffer); size>=0; size = in.read(buffer))
      out.write(buffer, 0, size);
    out.println();
    }
  }
