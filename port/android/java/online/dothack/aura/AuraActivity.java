package online.dothack.aura;

import android.content.Intent;
import android.content.pm.ApplicationInfo;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.util.Log;
import org.libsdl.app.SDLActivity;

// The app: SDL's activity, running the game's library (port/android/android.cpp).
public class AuraActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "main" }; // (SDL is inside it)
    }

    // A debug build takes the game's options: adb shell am start -n online.dothack.aura/.AuraActivity
    // -e args "--frames 600 env:IMOQ_SCREENSHOT=500". Other apps could send them too, so no other build.
    @Override
    protected String[] getArguments() {
        String given = getIntent() == null ? null : getIntent().getStringExtra("args");
        boolean debug = (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0;
        return debug && given != null && !given.trim().isEmpty() ? given.trim().split("\\s+") : new String[0];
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

    // Called by the game's thread, which ends the process after.
    public void restart() {
        Intent again = getPackageManager().getLaunchIntentForPackage(getPackageName());
        startActivity(Intent.makeRestartActivityTask(again.getComponent()));
    }
}
