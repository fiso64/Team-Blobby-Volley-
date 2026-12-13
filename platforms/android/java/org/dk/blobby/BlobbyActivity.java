package org.dk.blobby;

import android.app.DownloadManager;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.ActivityInfo;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import org.libsdl.app.SDLActivity;

public class BlobbyActivity extends SDLActivity {
    @Override protected String[] getLibraries() {
        return new String[] { "SDL2", "blobby" };
    }

    // The game is landscape only; don't let SDL pick portrait from the window size.
    @Override public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }

    // ---- in-game updates (called from Updater.cpp, off the UI thread) ----

    static volatile int sUpdateState = 0;   // 0 idle, 1 downloading, 2 installer opened, -1 failed

    public static String blobbyHttpGet(String u) {
        try {
            HttpURLConnection c = (HttpURLConnection) new URL(u).openConnection();
            c.setConnectTimeout(10000);
            c.setReadTimeout(10000);
            if (c.getResponseCode() != 200) return null;
            InputStream in = c.getInputStream();
            ByteArrayOutputStream b = new ByteArrayOutputStream();
            byte[] buf = new byte[4096];
            int n;
            while ((n = in.read(buf)) > 0 && b.size() < 65536) b.write(buf, 0, n);
            in.close();
            return b.toString("UTF-8");
        } catch (Exception e) {
            return null;
        }
    }

    public static int blobbyUpdateState() { return sUpdateState; }

    public static void blobbyInstallApk(String u) {
        final Context ctx = getContext();
        sUpdateState = 1;
        try {
            final DownloadManager dm = (DownloadManager) ctx.getSystemService(Context.DOWNLOAD_SERVICE);
            DownloadManager.Request r = new DownloadManager.Request(Uri.parse(u));
            r.setTitle("Blobby Volley update");
            r.setMimeType("application/vnd.android.package-archive");
            r.setDestinationInExternalFilesDir(ctx, Environment.DIRECTORY_DOWNLOADS, "blobby-update-" + System.currentTimeMillis() + ".apk");
            final long id = dm.enqueue(r);
            BroadcastReceiver done = new BroadcastReceiver() {
                @Override public void onReceive(Context c, Intent i) {
                    if (i.getLongExtra(DownloadManager.EXTRA_DOWNLOAD_ID, -1) != id) return;
                    try { c.unregisterReceiver(this); } catch (Exception e) { }
                    try {
                        Uri file = dm.getUriForDownloadedFile(id);
                        if (file == null) { sUpdateState = -1; return; }
                        Intent inst = new Intent(Intent.ACTION_VIEW);
                        inst.setDataAndType(file, "application/vnd.android.package-archive");
                        inst.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_GRANT_READ_URI_PERMISSION);
                        c.startActivity(inst);
                        sUpdateState = 2;
                    } catch (Exception e) {
                        sUpdateState = -1;
                    }
                }
            };
            IntentFilter f = new IntentFilter(DownloadManager.ACTION_DOWNLOAD_COMPLETE);
            if (Build.VERSION.SDK_INT >= 33) ctx.registerReceiver(done, f, Context.RECEIVER_EXPORTED);
            else ctx.registerReceiver(done, f);
        } catch (Exception e) {
            sUpdateState = -1;
        }
    }
}
