package org.chromium.base;

/** M138's PrepareClassLoaders hook for the single-APK Dalvik probe. */
public final class JNIUtils {
    private JNIUtils() {}

    // Chromium passes slash-separated JNI names to ClassLoader.loadClass().
    // Normalize them before delegating to the real application class loader.
    private static final ClassLoader BASE = new ClassLoader(JNIUtils.class.getClassLoader()) {
        @Override
        public Class<?> loadClass(String name) throws ClassNotFoundException {
            return getParent().loadClass(name.replace('/', '.'));
        }
    };

    private static ClassLoader getSplitClassLoader(String splitName) {
        if (!"".equals(splitName)) {
            throw new IllegalArgumentException("The probe APK has no split " + splitName);
        }
        return BASE;
    }
}
