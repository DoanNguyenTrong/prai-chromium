package com.prai.chromium.probe;

import android.app.Service;
import android.content.Intent;
import android.os.Binder;
import android.os.IBinder;
import android.os.Parcel;
import android.os.Process;
import android.util.Log;
import J.N;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import android.content.pm.PackageManager;

public class Renderer extends Service {
    private static final String TAG = Probe.TAG;
    private boolean check() {
        try {
            if (checkPermission(android.Manifest.permission.INTERNET, Process.myPid(), Process.myUid())
                    != PackageManager.PERMISSION_DENIED) return false;
            File marker = new File(getApplicationInfo().dataDir, "files/" + Probe.MARKER);
            try {
                new FileInputStream(marker).close();
                return false;
            } catch (FileNotFoundException expected) {
                // The caller independently checks that the marker still exists.
            }
            Log.i(TAG, "isolated bridge");
            System.loadLibrary("prjb");
            Log.i(TAG, "loading M138");
            System.loadLibrary("content_shell_content_view");
            Log.i(TAG, "JNI_OnLoad complete");
            // M138 GEN_JNI.org_chromium_net_GURLUtils_getOrigin. No network access.
            return "https://example.org/".equals(N.OO(14, "https://Example.ORG:443/book?chapter=1"))
                && "http://example.org:8080/".equals(N.OO(14, "http://example.org:8080/test#link"))
                && "".equals(N.OO(14, "invalid"));
        } catch (Throwable ex) {
            Log.e(TAG, "worker " + ex);
            return false;
        }
    }
    @Override public IBinder onBind(Intent ignored) {
        return new Binder() {
            @Override public boolean onTransact(int code, Parcel in, Parcel out, int flags) {
                if (code != FIRST_CALL_TRANSACTION) return false;
                int uid = Process.myUid(), host = Binder.getCallingUid();
                if (in.readInt() != host || uid == host || uid % 100000 < 99000
                        || getApplicationInfo().uid != host) return false;
                out.writeInt(uid);
                out.writeInt(check() ? 1 : 0);
                return true;
            }
        };
    }
}
