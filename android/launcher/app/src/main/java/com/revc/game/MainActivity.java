package com.revc.game;

import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.Settings;
import android.widget.Button;
import android.widget.TextView;

import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatActivity;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * The launcher finds the cache of Black Russia, asks for the permission to
 * read the memory card, and starts the game with the folder of the cache.
 *
 * The cache is 2.4 GB. It is not copied into the storage of this app: the
 * game reads it where the player keeps it, which saves the space of the
 * card and the minutes of the copy.
 */
public class MainActivity extends AppCompatActivity {
    private static final int CHOOSE_GAME_FOLDER = 1;
    private static final String[] DOCUMENT_COLUMNS = {
            DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            DocumentsContract.Document.COLUMN_MIME_TYPE
    };

    /**
     * The folders the cache of the city is looked for in. The first one is
     * the folder of the launcher of the original game, the second one is
     * the folder the player usually keeps it in, the third one is the
     * storage of this app, where it is imported when the card is not
     * readable.
     */
    private static final String[] CACHE_FOLDERS = {
            "/sdcard/files",
            "/sdcard/reVC",
            "/sdcard/BlackRussia",
    };

    private final ExecutorService io = Executors.newSingleThreadExecutor();
    private File gameRoot;
    private TextView status;
    private Button importButton;
    private Button playButton;
    private int importedFiles;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        setContentView(R.layout.activity_main);
        status = findViewById(R.id.game_status);
        importButton = findViewById(R.id.import_game);
        playButton = findViewById(R.id.play_game);

        importButton.setOnClickListener(view -> {
            Intent choose = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
            choose.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            startActivityForResult(choose, CHOOSE_GAME_FOLDER);
        });
        playButton.setOnClickListener(view -> {
            if (gameRoot == null || !hasGameFiles(gameRoot)) {
                status.setText(R.string.game_files_missing);
                return;
            }
            Intent game = new Intent(this, SDLActivity.class);
            game.putExtra("revc.gameDir", gameRoot.getAbsolutePath());
            startActivity(game);
        });
        runInBackground(this::prepare);
    }

    /**
     * Finds the folder of the cache, asks for the permission to read the
     * card if it is not there yet, and puts the files of reVC next to it.
     */
    private void prepare() throws IOException {
        if (!hasAllFilesAccess()) {
            requestAllFilesAccess();
            // The permission is given by the player in a screen of the
            // system, so the launcher comes back to life only later. Until
            // then there is nothing to do here.
            return;
        }
        File root = findCacheFolder();
        if (root == null) {
            File own = getExternalFilesDir(null);
            if (own == null) own = getFilesDir();
            if (!own.isDirectory() && !own.mkdirs())
                throw new IOException("Cannot create " + own);
            root = own;
            gameRoot = root;
            installSupportFiles(root);
            return;
        }
        gameRoot = root;
        // The cache of the city comes with the files of reVC in it: the
        // script of the free walk, the fonts, the texts. They are only put
        // in when one of them is missing, and never over what the cache
        // has.
        installMissingSupportFiles(root);
    }

    /**
     * The permission for all files is what lets the game read the cache
     * where the player keeps it. Without it the cache has to be imported
     * into the storage of this app, which the player can still do with the
     * button.
     */
    private boolean hasAllFilesAccess() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) return true;
        return Environment.isExternalStorageManager();
    }

    private void requestAllFilesAccess() {
        Intent intent = new Intent(
                Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                Uri.parse("package:" + getPackageName()));
        try {
            startActivity(intent);
        } catch (android.content.ActivityNotFoundException e) {
            startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        // The player comes back from the screen of the system where the
        // permission for all files is given.
        if (!hasAllFilesAccess()) return;
        if (gameRoot != null) return;
        runInBackground(this::prepare);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, @Nullable Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != CHOOSE_GAME_FOLDER || resultCode != RESULT_OK ||
                data == null || data.getData() == null) return;

        Uri tree = data.getData();
        runInBackground(() -> {
            importedFiles = 0;
            File target = getExternalFilesDir(null);
            if (target == null) target = getFilesDir();
            importFolder(tree, DocumentsContract.getTreeDocumentId(tree), target, 0);
            gameRoot = target;
            installSupportFiles(target);
        });
    }

    private interface BackgroundJob { void run() throws IOException; }

    private void runInBackground(BackgroundJob job) {
        importButton.setEnabled(false);
        playButton.setEnabled(false);
        status.setText(R.string.preparing_game);
        io.execute(() -> {
            String error = null;
            try {
                job.run();
            } catch (IOException | SecurityException e) {
                error = e.getMessage() == null ? e.toString() : e.getMessage();
            }
            boolean ready = gameRoot != null && hasGameFiles(gameRoot);
            String failure = error;
            runOnUiThread(() -> {
                importButton.setEnabled(true);
                playButton.setEnabled(ready);
                if (failure != null)
                    status.setText(getString(R.string.import_failed, failure));
                else if (ready)
                    status.setText(getString(R.string.game_ready, gameRoot.getAbsolutePath()));
                else
                    status.setText(R.string.game_files_missing);
            });
        });
    }

    // Android's document picker grants content:// access, not a filesystem
    // path. Copy into our app-specific storage, which the native engine can
    // actually open via POSIX file APIs (no all-files-storage permission).
    private void importFolder(Uri tree, String folderId, File target, int depth) throws IOException {
        if (depth > 32) throw new IOException("Game folder is too deeply nested");
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, folderId);
        try (Cursor cursor = getContentResolver().query(children, DOCUMENT_COLUMNS, null, null, null)) {
            if (cursor == null) throw new IOException("Cannot list the selected folder");
            while (cursor.moveToNext()) {
                String id = cursor.getString(0);
                String name = cursor.getString(1);
                String mime = cursor.getString(2);
                checkName(name);
                File destination = new File(target, name);
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    if (!destination.isDirectory() && !destination.mkdirs())
                        throw new IOException("Cannot create " + destination);
                    importFolder(tree, id, destination, depth + 1);
                } else {
                    Uri document = DocumentsContract.buildDocumentUriUsingTree(tree, id);
                    try (InputStream input = getContentResolver().openInputStream(document)) {
                        if (input == null) throw new IOException("Cannot read " + name);
                        copyAtomically(input, destination);
                    }
                    ++importedFiles;
                    if (importedFiles % 32 == 0) {
                        int count = importedFiles;
                        runOnUiThread(() -> status.setText(getString(R.string.import_progress, count)));
                    }
                }
            }
        }
    }

    private void installSupportFiles(File target) throws IOException {
        installAssetDirectory("", target);
    }

    /**
     * Puts the files of reVC into the folder of the cache, but only the
     * ones that are not there yet. The folder of the cache belongs to
     * another app, so the files that cannot be written are not a reason
     * to stop the launcher: the game reads the rest of them out of the
     * cache itself.
     */
    private void installMissingSupportFiles(File target) {
        try {
            installSupportFiles(target);
        } catch (IOException | SecurityException e) {
            status.setText(getString(R.string.import_failed,
                    e.getMessage() == null ? e.toString() : e.getMessage()));
        }
    }

    private void installAssetDirectory(String assetPath, File target) throws IOException {
        String[] entries = getAssets().list(assetPath);
        if (entries == null) throw new IOException("Cannot list reVC support files");
        if (entries.length == 0) {
            // The cache of the city has the files of reVC already, in the
            // folders of its own. They are not written over: the cache is
            // the player's, and the files of reVC are only a replacement
            // for the ones that are missing.
            if (target.exists() && target.length() > 0) return;
            try (InputStream input = getAssets().open(assetPath)) {
                copyAtomically(input, target);
            }
            return;
        }
        if (!target.isDirectory() && !target.mkdirs())
            throw new IOException("Cannot create " + target);
        for (String name : entries) {
            checkName(name);
            String child = assetPath.isEmpty() ? name : assetPath + "/" + name;
            installAssetDirectory(child, new File(target, name));
        }
    }

    private static void checkName(String name) throws IOException {
        if (name == null || name.isEmpty() || name.equals(".") || name.equals("..") ||
                name.indexOf('/') >= 0 || name.indexOf('\\') >= 0)
            throw new IOException("Invalid game file name: " + name);
    }

    private static void copyAtomically(InputStream source, File destination) throws IOException {
        File parent = destination.getParentFile();
        if (parent == null || (!parent.isDirectory() && !parent.mkdirs()))
            throw new IOException("Cannot create " + parent);
        File temporary = File.createTempFile(".revc-", ".tmp", parent);
        try {
            try (OutputStream output = new FileOutputStream(temporary)) {
                byte[] buffer = new byte[64 * 1024];
                int read;
                while ((read = source.read(buffer)) != -1)
                    output.write(buffer, 0, read);
            }
            if (destination.exists() && !destination.delete())
                throw new IOException("Cannot replace " + destination);
            if (!temporary.renameTo(destination))
                throw new IOException("Cannot install " + destination);
        } finally {
            temporary.delete();
        }
    }

    /**
     * Looks for the folder of the cache in the folders it is kept in. The
     * first folder that holds the archives of the city wins.
     */
    @Nullable
    private static File findCacheFolder() {
        for (String path : CACHE_FOLDERS) {
            File folder = new File(path);
            if (!folder.isDirectory()) continue;
            if (hasGameFiles(folder)) return folder;
        }
        return null;
    }

    /**
     * The game needs the Black Russia cache and nothing else. The models of
     * the city come out of the .bpc archives in the mesh folder, the
     * textures out of the ones in the textures folder, and the data files
     * (the placement lists, the objects, the handling) are ordinary files
     * in the data folder.
     *
     * The game data of Vice City is not needed and is not asked for: the
     * cache replaces it.
     */
    private static boolean hasGameFiles(File root) {
        return hasBrArchive(root, "mesh") || hasBrArchive(root, "textures") ||
                hasBrArchive(root, "audio");
    }

    // Looks for an archive of the cache in the given folder. The name of the
    // archives of the city starts with br_, the common one is called
    // common.zip.
    private static boolean hasBrArchive(File root, String folder) {
        File dir = childIgnoringCase(root, folder);
        if (dir == null) return false;
        File[] files = dir.listFiles();
        if (files == null) return false;
        for (File file : files) {
            String name = file.getName().toLowerCase();
            if (!file.isFile()) continue;
            if (name.endsWith(".bpc")) return true;
            if (name.startsWith("br_") && name.endsWith(".zip")) return true;
            if (name.equals("common.zip")) return true;
        }
        return false;
    }

    @Nullable
    private static File childIgnoringCase(@Nullable File parent, String name) {
        if (parent == null) return null;
        File[] files = parent.listFiles();
        if (files == null) return null;
        for (File file : files)
            if (file.getName().equalsIgnoreCase(name)) return file;
        return null;
    }

    @Override
    protected void onDestroy() {
        io.shutdown();
        super.onDestroy();
    }
}
