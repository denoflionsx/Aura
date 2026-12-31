package online.dothack.aura;

import android.content.Intent;
import android.content.pm.ApplicationInfo;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.util.Log;
import android.view.View;
import android.view.inputmethod.InputMethodManager;
import android.widget.RelativeLayout;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.URL;
import java.util.Arrays;
import javax.net.ssl.HttpsURLConnection;
import org.libsdl.app.AuraTextEdit;
import org.libsdl.app.SDLActivity;

// The app: SDL's activity, running the game's library (port/android/android.cpp).
public class AuraActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "main" }; // (SDL is inside it)
    }

    // The website's Add to Aura: an aura://mod/NAME link (port/host/mod_link.h). The intent keeps none: SDL
    // would take it for a dropped file.
    private String link;

    private static String takeLink(Intent intent) {
        Uri uri = intent == null ? null : intent.getData();
        if (uri == null) {
            return null;
        }
        intent.setData(null);
        boolean again = (intent.getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0; // (from the recent apps)
        String text = uri.toString();
        return !again && "aura".equals(uri.getScheme()) && text.length() < 200 ? text : null;
    }

    // A link while the game runs: left where it looks.
    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        String text = takeLink(intent);
        File folder = getExternalFilesDir(null) != null ? getExternalFilesDir(null) : getFilesDir();
        if (text == null) {
            return;
        }
        File part = new File(folder, ".aura-link.part");
        try (OutputStream out = new FileOutputStream(part)) {
            out.write(text.getBytes("UTF-8"));
        } catch (Exception e) {
            Log.w("Aura", "A link can't be passed on: " + e);
            return;
        }
        part.renameTo(new File(folder, ".aura-link"));
    }

    // A debug build takes the game's options: adb shell am start -n online.dothack.aura/.AuraActivity
    // -e args "--frames 600 env:IMOQ_SCREENSHOT=500". Other apps could send them too, so no other build.
    @Override
    protected String[] getArguments() {
        String given = getIntent() == null ? null : getIntent().getStringExtra("args");
        boolean debug = (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0;
        String[] args = debug && given != null && !given.trim().isEmpty() ? given.trim().split("\\s+") : new String[0];
        if (link != null) {
            args = Arrays.copyOf(args, args.length + 2);
            args[args.length - 2] = "--link";
            args[args.length - 1] = link;
        }
        return args;
    }

    // Our text view in the place of the one SDL makes the first time the keyboard opens (AuraInputConnection
    // says why). Hidden until then, as SDL's is once it closes.
    @Override
    protected void onCreate(Bundle state) {
        link = takeLink(getIntent());
        super.onCreate(state);
        if (mTextEdit == null && mLayout != null) {
            mTextEdit = new AuraTextEdit(this);
            mTextEdit.setVisibility(View.GONE);
            mLayout.addView(mTextEdit, new RelativeLayout.LayoutParams(0, 0));
        }
    }

    // The game runs once in a process: the next start is in a new one.
    @Override
    protected void onDestroy() {
        super.onDestroy(); // (waits for the game to finish)
        System.exit(0);
    }

    // Called by the game: a file chosen in the picker, as a file descriptor it closes; -1 when it can't
    // be read (deleted, or no longer allowed).
    public int openContent(String address) {
        Uri uri = Uri.parse(address);
        try {
            // Kept for later starts too, where the file's app offers it.
            getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (RuntimeException e) {
            // (only until the app closes, then)
        }
        try (ParcelFileDescriptor file = getContentResolver().openFileDescriptor(uri, "r")) {
            return file == null ? -1 : file.detachFd();
        } catch (Exception e) {
            Log.w("Aura", "A chosen file can't be read: " + e);
            return -1;
        }
    }

    // Called by the game: what such a file is called; empty when its app doesn't say.
    public String contentName(String address) {
        String[] name = { OpenableColumns.DISPLAY_NAME };
        try (Cursor row = getContentResolver().query(Uri.parse(address), name, null, null, null)) {
            return row != null && row.moveToFirst() && row.getString(0) != null ? row.getString(0) : "";
        } catch (RuntimeException e) {
            return "";
        }
    }

    // Called by the game, on a thread of its own: an https address into a file (port/host/https_get.h).
    // Empty when it worked, else why not.
    public String download(String address, String path, long maxBytes, int maxSeconds) {
        long end = System.nanoTime() + maxSeconds * 1000000000L;
        HttpsURLConnection connection = null;
        try {
            URL url = new URL(address);
            for (int redirects = 0;; redirects++) {
                if (!"https".equals(url.getProtocol())) {
                    return "not an https address";
                }
                connection = (HttpsURLConnection) url.openConnection();
                connection.setInstanceFollowRedirects(false); // (followed here: only to https)
                connection.setConnectTimeout(15000);
                connection.setReadTimeout(Math.min(maxSeconds, 30) * 1000);
                connection.setUseCaches(false);
                connection.setRequestProperty("User-Agent", "Aura");
                connection.setRequestProperty("Accept-Encoding", "identity"); // (the file as it is)
                int code = connection.getResponseCode();
                String next = connection.getHeaderField("Location");
                if (code >= 300 && code < 400 && next != null) {
                    if (redirects == 5) {
                        return "too many redirects";
                    }
                    url = new URL(url, next);
                    connection.disconnect();
                    continue;
                }
                if (code != 200) {
                    return "the site answered " + code;
                }
                break;
            }
            long size = connection.getContentLengthLong(); // (-1: not said)
            if (size > maxBytes) {
                return "the file is too big";
            }
            try (InputStream in = connection.getInputStream(); OutputStream out = new FileOutputStream(new File(path))) {
                byte[] block = new byte[65536];
                long all = 0;
                for (int n; (n = in.read(block)) >= 0;) {
                    all += n;
                    if (all > maxBytes) {
                        return "the file is too big";
                    }
                    if (System.nanoTime() > end) {
                        return "it took too long";
                    }
                    out.write(block, 0, n);
                }
                if (size >= 0 && all != size) {
                    return "the download stopped early";
                }
            }
            return "";
        } catch (Exception e) {
            return e.getMessage() == null ? e.toString() : e.getMessage();
        } finally {
            if (connection != null) {
                connection.disconnect();
            }
        }
    }

    // Called by the game's thread: the text cursor went elsewhere, so the keyboard starts on an empty text
    // (a new AuraInputConnection).
    public void newText() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                InputMethodManager keyboard = (InputMethodManager) getSystemService(INPUT_METHOD_SERVICE);
                if (mTextEdit != null && keyboard != null) {
                    keyboard.restartInput(mTextEdit);
                }
            }
        });
    }

    // Called by the game's thread, which ends the process after.
    public void restart() {
        Intent again = getPackageManager().getLaunchIntentForPackage(getPackageName());
        startActivity(Intent.makeRestartActivityTask(again.getComponent()));
    }
}
