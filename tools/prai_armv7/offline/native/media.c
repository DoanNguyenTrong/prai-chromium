// Android 4.1 has none of these NDK media backends. Keep the real ABI,
// including the exported pointer variables, but never create a fake handle,
// queue work, call a client callback or report a successful media operation.
#include <aaudio/AAudio.h>
#include <android/hardware_buffer.h>
#include <android/input.h>
#include <android/native_window_jni.h>
#include <errno.h>
#include <media/NdkImageReader.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <unistd.h>

#define UNUSED __attribute__((unused))

// The API 16 system exports the generic historical axis getter, even on
// builds where the specific TouchMajor function has a C++-mangled name.
float AMotionEvent_getHistoricalTouchMajor(const AInputEvent *event, size_t pointer,
                                          size_t history) {
    if (!event || pointer >= AMotionEvent_getPointerCount(event) ||
        history >= AMotionEvent_getHistorySize(event)) return 0.0f;
    return AMotionEvent_getHistoricalAxisValue(event, AMOTION_EVENT_AXIS_TOUCH_MAJOR,
                                               pointer, history);
}

jobject ANativeWindow_toSurface(JNIEnv *env UNUSED, ANativeWindow *window UNUSED) {
    return NULL;
}

int AHardwareBuffer_allocate(const AHardwareBuffer_Desc *desc UNUSED,
                             AHardwareBuffer **buffer) {
    if (buffer) *buffer = NULL;
    return -ENOSYS;
}

aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder **builder) {
    if (builder) *builder = NULL;
    return AAUDIO_ERROR_UNAVAILABLE;
}

aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder *builder UNUSED,
                                               AAudioStream **stream) {
    if (stream) *stream = NULL;
    return AAUDIO_ERROR_UNAVAILABLE;
}

aaudio_result_t AAudioStreamBuilder_delete(AAudioStreamBuilder *builder UNUSED) {
    return AAUDIO_ERROR_INVALID_HANDLE;
}

#define AUDIO_SETTER(name, type) \
    void AAudioStreamBuilder_set##name(AAudioStreamBuilder *builder UNUSED, type value UNUSED) {}
AUDIO_SETTER(ChannelCount, int32_t)
AUDIO_SETTER(DeviceId, int32_t)
AUDIO_SETTER(Direction, aaudio_direction_t)
AUDIO_SETTER(Format, aaudio_format_t)
AUDIO_SETTER(FramesPerDataCallback, int32_t)
AUDIO_SETTER(PerformanceMode, aaudio_performance_mode_t)
AUDIO_SETTER(SampleRate, int32_t)
#undef AUDIO_SETTER

void AAudioStreamBuilder_setDataCallback(AAudioStreamBuilder *builder UNUSED,
                                         AAudioStream_dataCallback callback UNUSED,
                                         void *data UNUSED) {}

void AAudioStreamBuilder_setErrorCallback(AAudioStreamBuilder *builder UNUSED,
                                          AAudioStream_errorCallback callback UNUSED,
                                          void *data UNUSED) {}

aaudio_result_t AAudioStream_close(AAudioStream *stream UNUSED) {
    return AAUDIO_ERROR_INVALID_HANDLE;
}

aaudio_result_t AAudioStream_requestStart(AAudioStream *stream UNUSED) {
    return AAUDIO_ERROR_UNAVAILABLE;
}

aaudio_result_t AAudioStream_requestStop(AAudioStream *stream UNUSED) {
    return AAUDIO_ERROR_INVALID_HANDLE;
}

aaudio_result_t AAudioStream_setBufferSizeInFrames(AAudioStream *stream UNUSED,
                                                   int32_t frames UNUSED) {
    return AAUDIO_ERROR_UNAVAILABLE;
}

aaudio_result_t AAudioStream_waitForStateChange(AAudioStream *stream UNUSED,
                                                aaudio_stream_state_t state UNUSED,
                                                aaudio_stream_state_t *next,
                                                int64_t timeout UNUSED) {
    if (next) *next = AAUDIO_STREAM_STATE_UNKNOWN;
    return AAUDIO_ERROR_UNAVAILABLE;
}

// AAudio requires both timestamp outputs to remain untouched on error.
aaudio_result_t AAudioStream_getTimestamp(AAudioStream *stream UNUSED, clockid_t clock UNUSED,
                                          int64_t *position UNUSED, int64_t *time UNUSED) {
    return AAUDIO_ERROR_UNAVAILABLE;
}

int32_t AAudioStream_getDeviceId(AAudioStream *stream UNUSED) { return AAUDIO_UNSPECIFIED; }
aaudio_format_t AAudioStream_getFormat(AAudioStream *stream UNUSED) { return AAUDIO_FORMAT_INVALID; }
int32_t AAudioStream_getFramesPerBurst(AAudioStream *stream UNUSED) { return AAUDIO_UNSPECIFIED; }
int64_t AAudioStream_getFramesRead(AAudioStream *stream UNUSED) { return 0; }
int64_t AAudioStream_getFramesWritten(AAudioStream *stream UNUSED) { return 0; }

media_status_t AImageReader_newWithUsage(int32_t width UNUSED, int32_t height UNUSED,
                                         int32_t format UNUSED, uint64_t usage UNUSED,
                                         int32_t max_images UNUSED, AImageReader **reader) {
    if (reader) *reader = NULL;
    return AMEDIA_ERROR_UNSUPPORTED;
}

media_status_t AImageReader_setImageListener(AImageReader *reader UNUSED,
                                             AImageReader_ImageListener *listener UNUSED) {
    return AMEDIA_ERROR_UNSUPPORTED;
}

media_status_t AImageReader_getWindow(AImageReader *reader UNUSED, ANativeWindow **window) {
    if (window) *window = NULL;
    return AMEDIA_ERROR_UNSUPPORTED;
}

static media_status_t no_image(AImage **image, int *fence) {
    if (image) *image = NULL;
    if (fence) *fence = -1;
    return AMEDIA_ERROR_UNSUPPORTED;
}

media_status_t AImageReader_acquireNextImageAsync(AImageReader *reader UNUSED,
                                                  AImage **image, int *fence) {
    return no_image(image, fence);
}

media_status_t AImageReader_acquireLatestImageAsync(AImageReader *reader UNUSED,
                                                    AImage **image, int *fence) {
    return no_image(image, fence);
}

void AImageReader_delete(AImageReader *reader UNUSED) {}
void AImage_delete(AImage *image UNUSED) {}

void AImage_deleteAsync(AImage *image UNUSED, int fence) {
    // A release fence is transferred to the callee, even with no consumer.
    if (fence >= 0) close(fence);
}

media_status_t AImage_getHardwareBuffer(const AImage *image UNUSED, AHardwareBuffer **buffer) {
    if (buffer) *buffer = NULL;
    return AMEDIA_ERROR_UNSUPPORTED;
}

media_status_t AImage_getCropRect(const AImage *image UNUSED, AImageCropRect *rect) {
    if (rect) *rect = (AImageCropRect){0};
    return AMEDIA_ERROR_UNSUPPORTED;
}

media_status_t AImage_getWidth(const AImage *image UNUSED, int32_t *width) {
    if (width) *width = 0;
    return AMEDIA_ERROR_UNSUPPORTED;
}

media_status_t AImage_getHeight(const AImage *image UNUSED, int32_t *height) {
    if (height) *height = 0;
    return AMEDIA_ERROR_UNSUPPORTED;
}

const char *AMEDIAFORMAT_KEY_BIT_RATE = "bitrate";
const char *AMEDIAFORMAT_KEY_COLOR_FORMAT = "color-format";
const char *AMEDIAFORMAT_KEY_FRAME_RATE = "frame-rate";
const char *AMEDIAFORMAT_KEY_HEIGHT = "height";
const char *AMEDIAFORMAT_KEY_I_FRAME_INTERVAL = "i-frame-interval";
const char *AMEDIAFORMAT_KEY_MIME = "mime";
const char *AMEDIAFORMAT_KEY_STRIDE = "stride";
const char *AMEDIAFORMAT_KEY_WIDTH = "width";

AMediaFormat *AMediaFormat_new(void) { return NULL; }
media_status_t AMediaFormat_delete(AMediaFormat *format UNUSED) {
    return AMEDIA_ERROR_INVALID_OBJECT;
}

bool AMediaFormat_getInt32(AMediaFormat *format UNUSED, const char *name UNUSED,
                           int32_t *value UNUSED) {
    return false;
}

void AMediaFormat_setInt32(AMediaFormat *format UNUSED, const char *name UNUSED,
                           int32_t value UNUSED) {}
void AMediaFormat_setString(AMediaFormat *format UNUSED, const char *name UNUSED,
                            const char *value UNUSED) {}

AMediaCodec *AMediaCodec_createCodecByName(const char *name UNUSED) { return NULL; }

media_status_t AMediaCodec_configure(AMediaCodec *codec UNUSED, const AMediaFormat *format UNUSED,
                                     ANativeWindow *surface UNUSED, AMediaCrypto *crypto UNUSED,
                                     uint32_t flags UNUSED) {
    return AMEDIA_ERROR_UNSUPPORTED;
}

media_status_t AMediaCodec_delete(AMediaCodec *codec UNUSED) {
    return AMEDIA_ERROR_INVALID_OBJECT;
}

media_status_t AMediaCodec_start(AMediaCodec *codec UNUSED) { return AMEDIA_ERROR_UNSUPPORTED; }
media_status_t AMediaCodec_stop(AMediaCodec *codec UNUSED) { return AMEDIA_ERROR_UNSUPPORTED; }

media_status_t AMediaCodec_setParameters(AMediaCodec *codec UNUSED,
                                         const AMediaFormat *params UNUSED) {
    return AMEDIA_ERROR_UNSUPPORTED;
}

uint8_t *AMediaCodec_getInputBuffer(AMediaCodec *codec UNUSED, size_t index UNUSED, size_t *size) {
    if (size) *size = 0;
    return NULL;
}

uint8_t *AMediaCodec_getOutputBuffer(AMediaCodec *codec UNUSED, size_t index UNUSED, size_t *size) {
    if (size) *size = 0;
    return NULL;
}

media_status_t AMediaCodec_queueInputBuffer(AMediaCodec *codec UNUSED, size_t index UNUSED,
                                            off_t offset UNUSED, size_t size UNUSED,
                                            uint64_t time UNUSED, uint32_t flags UNUSED) {
    return AMEDIA_ERROR_UNSUPPORTED;
}

media_status_t AMediaCodec_releaseOutputBuffer(AMediaCodec *codec UNUSED, size_t index UNUSED,
                                               bool render UNUSED) {
    return AMEDIA_ERROR_UNSUPPORTED;
}
