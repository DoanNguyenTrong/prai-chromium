// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

package org.chromium.content.app;

import android.os.Build;
import android.os.Process;

import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.UsedByReflection;

/**
 * Sandboxed Services inherit from this class. We enforce the privileged/sandboxed distinction by
 * type-checking objects against this parent class.
 */
@UsedByReflection("Subclass names constructed by appending a number to this class's name")
@NullMarked
public class SandboxedProcessService extends ContentChildProcessService {
    @Override
    public void onCreate() {
        // Reject a broken fixed-slot launch before handling IPC or loading the native library.
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q
                && (Build.VERSION.SDK_INT < Build.VERSION_CODES.JELLY_BEAN
                        || Process.myUid() == getApplicationInfo().uid)) {
            throw new SecurityException("Sandboxed child must run under an isolated UID");
        }
        super.onCreate();
    }
}
