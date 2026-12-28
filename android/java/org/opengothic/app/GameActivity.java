package org.opengothic.app;

import android.app.NativeActivity;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.view.View;
import android.view.WindowManager;

import androidx.core.view.ViewCompat;
import androidx.core.view.WindowCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.core.view.WindowInsetsControllerCompat;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

/** Runs one game. The engine reads its command line from the intent. */
public final class GameActivity extends NativeActivity {
  private static final String EXTRA_ARGS     = "args";
  private static final String EXTRA_SAVE_DIR = "saveDir";
  private static final long   HIDE_DELAY     = 1000;

  static Intent createIntent(Context context, Game game) {
    final List<String> args = new ArrayList<>();
    args.add("-g");
    args.add(game.files.getPath());
    if(!game.mod.isEmpty())
      args.add("-game:" + game.mod);
    return new Intent(context, GameActivity.class)
        .putExtra(EXTRA_ARGS, args.toArray(new String[0]))
        .putExtra(EXTRA_SAVE_DIR, game.saves.getPath());
    }

  @Override
  protected void onCreate(Bundle savedInstanceState) {
    super.onCreate(savedInstanceState);
    getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

    // Bars shown by a swipe hide on their own and are not reported here. All others would stay.
    final View     decor = getWindow().getDecorView();
    final Runnable hide  = this::hideBars;
    ViewCompat.setOnApplyWindowInsetsListener(decor, (v, insets) -> {
      v.removeCallbacks(hide);
      if(insets.isVisible(WindowInsetsCompat.Type.statusBars()) || insets.isVisible(WindowInsetsCompat.Type.navigationBars()))
        v.postDelayed(hide, HIDE_DELAY);
      return ViewCompat.onApplyWindowInsets(v, insets);
      });
    }

  @Override
  protected void onResume() {
    super.onResume();
    hideBars();
    }

  // NativeActivity passes this directory to the engine, which keeps savegames, settings and logs there
  @Override
  public File getFilesDir() {
    final Intent intent = getIntent();
    final String dir    = intent==null ? null : intent.getStringExtra(EXTRA_SAVE_DIR);
    return dir==null ? super.getFilesDir() : new File(dir);
    }

  @Override
  public void onWindowFocusChanged(boolean hasFocus) {
    super.onWindowFocusChanged(hasFocus);
    if(hasFocus)
      hideBars();
    }

  private void hideBars() {
    final WindowInsetsControllerCompat bars = WindowCompat.getInsetsController(getWindow(), getWindow().getDecorView());
    bars.setSystemBarsBehavior(WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
    bars.hide(WindowInsetsCompat.Type.systemBars());
    }
  }
