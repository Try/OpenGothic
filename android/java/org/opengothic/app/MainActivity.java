package org.opengothic.app;

import android.content.ActivityNotFoundException;
import android.net.Uri;
import android.os.Bundle;
import android.text.TextUtils;
import android.util.Log;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.TextView;

import androidx.activity.EdgeToEdge;
import androidx.activity.result.ActivityResultLauncher;
import androidx.activity.result.contract.ActivityResultContracts;
import androidx.appcompat.app.AppCompatActivity;
import androidx.appcompat.widget.PopupMenu;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;

import com.google.android.material.appbar.MaterialToolbar;
import com.google.android.material.checkbox.MaterialCheckBox;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import com.google.android.material.progressindicator.LinearProgressIndicator;
import com.google.android.material.snackbar.Snackbar;
import com.google.android.material.textfield.MaterialAutoCompleteTextView;
import com.google.android.material.textfield.TextInputEditText;

import java.io.IOException;
import java.io.OutputStream;
import java.io.PrintStream;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/** Start screen: lists the installed games. */
public final class MainActivity extends AppCompatActivity implements GameImport.Listener {
  private final ActivityResultLauncher<Uri>    pickFolder =
      registerForActivityResult(new ActivityResultContracts.OpenDocumentTree(), this::onFolderPicked);
  private final ActivityResultLauncher<String> pickLogFile =
      registerForActivityResult(new ActivityResultContracts.CreateDocument("text/plain"), this::onLogFilePicked);
  private final ActivityResultLauncher<String> pickExportFile =
      registerForActivityResult(new ActivityResultContracts.CreateDocument("application/zip"), this::onExportFilePicked);
  private final ActivityResultLauncher<String[]> pickSaves =
      registerForActivityResult(new ActivityResultContracts.OpenMultipleDocuments(), this::onSavesPicked);

  private static final String KEY_GAME = "game";

  private GameStore store;
  private String    pickedGame; // the game that an open file picker belongs to

  @Override
  protected void onCreate(Bundle savedInstanceState) {
    EdgeToEdge.enable(this);
    super.onCreate(savedInstanceState);
    setContentView(R.layout.activity_main);
    store = new GameStore(this);
    if(savedInstanceState!=null)
      pickedGame = savedInstanceState.getString(KEY_GAME);

    final MaterialToolbar toolbar = findViewById(R.id.toolbar);
    toolbar.setOnMenuItemClickListener(item -> {
      launch(pickLogFile, "opengothic-log.txt");
      return true;
      });
    findViewById(R.id.add).setOnClickListener(v -> launch(pickFolder, null));
    findViewById(R.id.import_cancel).setOnClickListener(v -> {
      if(GameImport.current()!=null)
        GameImport.current().cancel();
      });
    applyInsets();

    if(store.isAvailable() && GameImport.current()==null) {
      store.migrate();
      if(savedInstanceState==null)
        store.cleanup();
      }
    }

  @Override
  protected void onStart() {
    super.onStart();
    if(GameImport.current()!=null)
      GameImport.current().setListener(this);
    refresh();
    }

  @Override
  protected void onStop() {
    if(GameImport.current()!=null)
      GameImport.current().setListener(null);
    super.onStop();
    }

  @Override
  protected void onSaveInstanceState(Bundle state) {
    super.onSaveInstanceState(state);
    state.putString(KEY_GAME, pickedGame);
    }

  // Content scrolls behind the navigation bar, the button stays above it
  private void applyInsets() {
    final View                       scroll = findViewById(R.id.scroll);
    final View                       add    = findViewById(R.id.add);
    final ViewGroup.MarginLayoutParams params = (ViewGroup.MarginLayoutParams)add.getLayoutParams();
    final int                        margin = params.bottomMargin;
    ViewCompat.setOnApplyWindowInsetsListener(scroll, (v, windowInsets) -> {
      final Insets bars = windowInsets.getInsets(WindowInsetsCompat.Type.systemBars() | WindowInsetsCompat.Type.displayCutout());
      v.setPadding(bars.left, 0, bars.right, bars.bottom);
      params.setMargins(margin+bars.left, margin, margin+bars.right, margin+bars.bottom);
      add.setLayoutParams(params);
      return windowInsets;
      });
    }

  private <T> void launch(ActivityResultLauncher<T> launcher, T input) {
    try {
      launcher.launch(input);
      }
    catch(ActivityNotFoundException e) {
      showMessage(getString(R.string.no_picker));
      }
    }

  private void showMessage(String text) {
    Snackbar.make(findViewById(R.id.root), text, Snackbar.LENGTH_LONG)
        .setAnchorView(R.id.add)
        .setTextMaxLines(5)
        .show();
    }

  private void refresh() {
    final boolean    importing = GameImport.current()!=null;
    final List<Game> games     = store.list();
    final ViewGroup  list      = findViewById(R.id.games);
    list.removeAllViews();
    for(Game game : games)
      list.addView(createCard(list, game));
    findViewById(R.id.empty).setVisibility(games.isEmpty() && !importing ? View.VISIBLE : View.GONE);
    findViewById(R.id.import_card).setVisibility(importing ? View.VISIBLE : View.GONE);
    findViewById(R.id.add).setEnabled(!importing);
    if(importing)
      getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    else
      getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }

  private View createCard(ViewGroup parent, Game game) {
    final View     card     = LayoutInflater.from(this).inflate(R.layout.item_game, parent, false);
    final TextView title    = card.findViewById(R.id.title);
    final TextView subtitle = card.findViewById(R.id.subtitle);
    final View     play     = card.findViewById(R.id.play);
    final View     more     = card.findViewById(R.id.more);
    final boolean  complete = GameStore.isComplete(game.files);

    title.setText(game.name);
    if(!complete)
      subtitle.setText(R.string.missing_files);
    else if(game.mod.isEmpty())
      subtitle.setText(R.string.original_game);
    else
      subtitle.setText(game.mod);

    play.setEnabled(complete);
    play.setOnClickListener(v -> startActivity(GameActivity.createIntent(this, game)));
    more.setContentDescription(getString(R.string.more, game.name));
    more.setOnClickListener(v -> {
      final PopupMenu menu = new PopupMenu(this, more);
      menu.inflate(R.menu.game);
      menu.setOnMenuItemClickListener(item -> {
        final int id = item.getItemId();
        if(id==R.id.edit)
          showEditDialog(game);
        else if(id==R.id.export_saves)
          pickExport(game);
        else if(id==R.id.import_saves)
          pickImport(game);
        else
          showDeleteDialog(game);
        return true;
        });
      menu.show();
      });
    return card;
    }

  private void showEditDialog(Game game) {
    final View                         view  = LayoutInflater.from(this).inflate(R.layout.dialog_game, null);
    final TextInputEditText            name  = view.findViewById(R.id.name);
    final MaterialAutoCompleteTextView mod   = view.findViewById(R.id.mod);
    final Map<String,String>           mods  = GameStore.findMods(game);
    final List<String>                 files  = new ArrayList<>();
    final List<String>                 titles = new ArrayList<>();
    final int[]                        selected = {0};

    files.add("");
    titles.add(getString(R.string.original_game));
    for(Map.Entry<String,String> e : mods.entrySet()) {
      files.add(e.getKey());
      titles.add(e.getValue());
      }
    selected[0] = Math.max(0, files.indexOf(game.mod));

    name.setText(game.name);
    mod.setSimpleItems(titles.toArray(new String[0]));
    mod.setText(titles.get(selected[0]), false);
    mod.setOnItemClickListener((parent, v, position, id) -> selected[0] = position);
    view.findViewById(R.id.mod_layout).setVisibility(mods.isEmpty() ? View.GONE : View.VISIBLE);

    new MaterialAlertDialogBuilder(this)
        .setTitle(R.string.edit)
        .setView(view)
        .setNegativeButton(R.string.cancel, null)
        .setPositiveButton(R.string.save, (dialog, which) -> {
          final String text = String.valueOf(name.getText()).trim();
          try {
            store.save(game.id, text.isEmpty() ? game.name : text, files.get(selected[0]));
            }
          catch(IOException e) {
            Log.e(GameStore.TAG, "Unable to save the game", e);
            showMessage(getString(R.string.save_failed));
            }
          refresh();
          })
        .show();
    }

  private void showDeleteDialog(Game game) {
    new MaterialAlertDialogBuilder(this)
        .setTitle(getString(R.string.delete_title, game.name))
        .setMessage(R.string.delete_message)
        .setNegativeButton(R.string.cancel, null)
        .setPositiveButton(R.string.delete, (dialog, which) -> {
          try {
            store.remove(game);
            }
          catch(IOException e) {
            Log.e(GameStore.TAG, "Unable to delete the game", e);
            showMessage(getString(R.string.save_failed));
            }
          // An import cleans up when it ends
          if(GameImport.current()==null)
            store.cleanup();
          refresh();
          })
        .show();
    }

  private void onFolderPicked(Uri tree) {
    if(tree==null)
      return;
    GameImport.start(this, tree);
    GameImport.current().setListener(this);
    refresh();
    }

  @Override
  public void onProgress(int percent) {
    final TextView                status   = findViewById(R.id.import_status);
    final LinearProgressIndicator progress = findViewById(R.id.import_progress);
    if(percent<0) {
      status.setText(R.string.reading_folder);
      progress.setProgress(0);
      return;
      }
    status.setText(getString(R.string.copying, percent));
    progress.setProgressCompat(percent, true);
    }

  @Override
  public void onFinished(String id, String error) {
    refresh();
    if(error!=null)
      showMessage(error);
    for(Game game : store.list())
      if(game.id.equals(id))
        showEditDialog(game);
    }

  private void pickExport(Game game) {
    if(new SaveArchive(game).saves().isEmpty()) {
      showMessage(getString(R.string.no_saves));
      return;
      }
    pickedGame = game.id;
    final String name = game.name.replaceAll("[\\\\/:*?\"<>|\\p{Cntrl}]", "");
    final String date = new SimpleDateFormat("yyyy-MM-dd", Locale.ROOT).format(new Date());
    launch(pickExportFile, name + " saves " + date + ".zip");
    }

  private void pickImport(Game game) {
    pickedGame = game.id;
    // Savegames have no MIME type of their own
    launch(pickSaves, new String[]{"*/*"});
    }

  private Game findPickedGame() {
    for(Game game : store.list())
      if(game.id.equals(pickedGame))
        return game;
    return null;
    }

  private void onExportFilePicked(Uri uri) {
    final Game game = findPickedGame();
    if(uri!=null && game!=null)
      new Thread(() -> exportSaves(game, uri), "Save export").start();
    }

  private void exportSaves(Game game, Uri uri) {
    int message = R.string.export_failed;
    try(OutputStream file = getContentResolver().openOutputStream(uri, "wt")) {
      if(file!=null) {
        new SaveArchive(game).write(file);
        message = R.string.export_done;
        }
      }
    catch(Exception e) {
      // Document providers may throw any runtime exception
      Log.e(GameStore.TAG, "Unable to export the saves", e);
      message = R.string.export_failed;
      }
    final int result = message;
    runOnUiThread(() -> showMessage(getString(result)));
    }

  private void onSavesPicked(List<Uri> files) {
    final Game game = findPickedGame();
    if(!files.isEmpty() && game!=null)
      new Thread(() -> readSaves(game, files), "Save import").start();
    }

  private void readSaves(Game game, List<Uri> files) {
    final SaveArchive archive = new SaveArchive(game);
    boolean           read    = false;
    try {
      archive.read(getContentResolver(), files);
      read = true;
      }
    catch(Exception e) {
      // Document providers may throw any runtime exception
      Log.e(GameStore.TAG, "Unable to read the saves", e);
      }
    final boolean success = read;
    runOnUiThread(() -> {
      if(success && !archive.importedSaves().isEmpty() && !isFinishing() && !isDestroyed()) {
        showImportDialog(game, archive);
        return;
        }
      discard(archive);
      showMessage(getString(success ? R.string.import_empty : R.string.import_failed));
      });
    }

  private void showImportDialog(Game game, SaveArchive archive) {
    final List<String>     saves    = archive.importedSaves();
    final List<String>     existing = archive.saves();
    final List<String>     replaced = new ArrayList<>(saves);
    final View             view     = LayoutInflater.from(this).inflate(R.layout.dialog_import, null);
    final MaterialCheckBox settings = view.findViewById(R.id.settings);
    replaced.retainAll(existing);
    settings.setVisibility(archive.hasImportedSettings() ? View.VISIBLE : View.GONE);
    settings.setChecked(existing.isEmpty());

    final String count = getResources().getQuantityString(R.plurals.import_count, saves.size(), saves.size(), game.name);
    new MaterialAlertDialogBuilder(this)
        .setTitle(R.string.import_saves)
        .setMessage(replaced.isEmpty() ? count : count + "\n\n" + getString(R.string.import_replace, TextUtils.join("\n", replaced)))
        .setView(view)
        .setNegativeButton(R.string.cancel, (dialog, which) -> dialog.cancel())
        .setOnCancelListener(dialog -> discard(archive))
        .setPositiveButton(replaced.isEmpty() ? R.string.import_action : R.string.replace, (dialog, which) -> {
          try {
            archive.install(settings.isChecked());
            showMessage(getString(R.string.import_done));
            }
          catch(IOException e) {
            Log.e(GameStore.TAG, "Unable to import the saves", e);
            showMessage(getString(R.string.import_failed));
            }
          })
        .show();
    }

  private static void discard(SaveArchive archive) {
    try {
      archive.discard();
      }
    catch(IOException e) {
      Log.e(GameStore.TAG, "Unable to clean up", e);
      }
    }

  private void onLogFilePicked(Uri uri) {
    if(uri!=null)
      new Thread(() -> saveLog(uri), "Log export").start();
    }

  private void saveLog(Uri uri) {
    boolean saved = false;
    try(OutputStream file = getContentResolver().openOutputStream(uri, "wt")) {
      if(file!=null) {
        final PrintStream out = new PrintStream(file, false, "UTF-8");
        LogReport.write(this, out);
        saved = !out.checkError();
        }
      }
    catch(Exception e) {
      // Document providers may throw any runtime exception
      Log.e(GameStore.TAG, "Unable to save the log", e);
      saved = false;
      }
    final int message = saved ? R.string.log_saved : R.string.log_failed;
    runOnUiThread(() -> showMessage(getString(message)));
    }
  }
