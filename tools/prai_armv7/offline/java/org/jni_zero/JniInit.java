package org.jni_zero;

import J.N;
import java.util.Collections;

/** Called by jni_zero::InitVM before JNI_OnLoad can resolve Java-to-native calls. */
public final class JniInit {
    private JniInit() {}

    private static void crashIfMultiplexingMisaligned(long wholeHash, long priorityHash) {
        // This probe uses one pinned monolithic build, with no secondary table.
        // Never accept two unrelated builds just because both use zero for it.
        if (wholeHash != N.WHOLE_HASH || priorityHash != N.PRIORITY_HASH) {
            throw new LinkageError("ContentShell JNI dispatch table mismatch");
        }
    }

    private static Object[] init() {
        // Native code keeps these objects as global references in this order.
        return new Object[] {Collections.emptyList(), Collections.emptyMap()};
    }
}
