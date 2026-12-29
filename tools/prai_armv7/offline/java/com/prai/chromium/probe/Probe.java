package com.prai.chromium.probe;

import android.app.Service;
import android.content.ComponentName;
import android.content.Intent;
import android.content.ServiceConnection;
import android.os.Handler;
import android.os.IBinder;
import android.os.Parcel;
import android.os.Process;
import android.util.Log;
import java.io.FileOutputStream;
import java.io.IOException;

/** Fixed, adb-only test. No caller-provided data is forwarded to a renderer. */
public final class Probe extends Service {
    static final String TAG = "PrAIChromium", MARKER = "host-only";
    private final Handler handler = new Handler();
    private final Slot first = new Slot(), second = new Slot();
    private boolean started;
    private final Runnable timeout = new Runnable() {
        public void run() { Log.e(TAG, "FAIL timeout"); stopSelf(); }
    };

    private final class Slot implements ServiceConnection {
        boolean bound;
        IBinder remote;
        void bind(Class<?> type) {
            bound = bindService(new Intent(Probe.this, type), this, BIND_AUTO_CREATE);
            if (!bound) throw new IllegalStateException("bind failed");
        }
        void release() {
            if (bound) unbindService(this);
            bound = false;
        }
        @Override public void onServiceConnected(ComponentName name, IBinder binder) {
            remote = binder;
            if (first.remote != null && second.remote != null && !started) {
                started = true;
                new Thread(new Runnable() {
                    public void run() { runChecks(); }
                }, "ChromiumCheck").start();
            }
        }
        @Override public void onServiceDisconnected(ComponentName name) { stopSelf(); }
        int check() throws Exception {
            Parcel data = Parcel.obtain(), reply = Parcel.obtain();
            try {
                data.writeInt(Process.myUid());
                if (!remote.transact(IBinder.FIRST_CALL_TRANSACTION, data, reply, 0))
                    throw new IllegalStateException("rejected worker call");
                int uid = reply.readInt();
                if (uid == Process.myUid() || uid % 100000 < 99000 || reply.readInt() != 1)
                    throw new SecurityException("isolation or native check failed");
                return uid;
            } finally {
                data.recycle();
                reply.recycle();
            }
        }
    }

    private void runChecks() {
        try {
            int a = first.check(), b = second.check();
            if (a == b || !first.remote.pingBinder() || !second.remote.pingBinder()
                    || getFileStreamPath(MARKER).length() != 1) throw new SecurityException();
            Log.i(TAG, "PASS two isolated UIDs, private file denied, INTERNET denied, Chromium GURL");
        } catch (Exception ex) {
            Log.e(TAG, "FAIL " + ex.getClass().getSimpleName());
        } finally {
            stopSelf();
        }
    }

    @Override public int onStartCommand(Intent intent, int flags, int id) {
        if (first.bound) return START_NOT_STICKY;
        try {
            FileOutputStream marker = openFileOutput(MARKER, MODE_PRIVATE);
            try { marker.write(1); } finally { marker.close(); }
            Log.i(TAG, "host begin");
            first.bind(Renderer.class);
            second.bind(RendererTwo.class);
            handler.postDelayed(timeout, 30000);
        } catch (IOException | RuntimeException e) {
            Log.e(TAG, "FAIL host setup");
            stopSelf();
        }
        return START_NOT_STICKY;
    }
    @Override public IBinder onBind(Intent intent) { return null; }
    @Override public void onDestroy() {
        handler.removeCallbacks(timeout);
        first.release();
        second.release();
        deleteFile(MARKER);
        super.onDestroy();
    }
}
