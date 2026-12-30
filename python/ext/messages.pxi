# What aubio logs during a call: kept until the call is over, then given as Python
# warnings and errors. A warning can run any Python code, which can call aubio
# again or let another thread in, so none is given in the middle of a call.
#
#     begin()
#     err = aubio_onset_set_silence(o, silence)
#     refused(err, "error running aubio_onset_set_silence")
#
# Nothing else may stand between begin() and done() or refused(), but the end of
# a critical section: an exception there would leave this thread recording.

cdef extern from *:
    """
    #ifdef _MSC_VER
    #define PER_THREAD __declspec(thread)
    #else
    #define PER_THREAD __thread
    #endif

    #define MESSAGE_SIZE 512 /* that of aubio_log's own buffer */

    typedef struct kept_warning {
      struct kept_warning *next;
      char text[MESSAGE_SIZE];
    } kept_warning;

    typedef struct {
      int recording;
      int failed;               /* error holds one: the last */
      char error[MESSAGE_SIZE]; /* not allocated, so an error is never lost */
      kept_warning *first, *last;
    } logged_t;

    static PER_THREAD logged_t logged;
    """
    enum:
        MESSAGE_SIZE
    ctypedef struct kept_warning:
        kept_warning *next
        char *text
    ctypedef struct logged_t:
        bint recording
        bint failed
        char *error
        kept_warning *first
        kept_warning *last
    logged_t logged

cdef extern from "Python.h":
    int PyErr_WarnFormat(object category, Py_ssize_t level, const char *, ...) except -1


cdef void keep_message(int level, const char *message, void *data) noexcept nogil:
    """aubio's log function, for errors and warnings."""
    cdef kept_warning *warning
    cdef char *text
    cdef size_t length
    if not logged.recording:
        PyAubio_LegacyLog(level, message, data)
        return
    if level == AUBIO_LOG_ERR:
        text = logged.error
        logged.failed = True
    else:
        warning = <kept_warning *>malloc(sizeof(kept_warning))
        if warning is NULL:
            return  # the warning is lost
        warning.next = NULL
        if logged.first is NULL:
            logged.first = warning
        else:
            logged.last.next = warning
        logged.last = warning
        text = warning.text
    # without the newline at its end
    length = min(strcspn(message, b"\n"), <size_t>MESSAGE_SIZE - 1)
    memcpy(text, message, length)
    text[length] = 0


cdef void free_warnings(kept_warning *warning) noexcept:
    cdef kept_warning *next
    while warning is not NULL:
        next = warning.next
        free(warning)
        warning = next


cdef inline void begin() noexcept:
    """Record what aubio logs on this thread, from nothing."""
    if logged.first is not NULL:
        free_warnings(logged.first)
        logged.first = NULL
    logged.failed = False
    logged.recording = True


cdef inline int done(kind) except -1:
    """Give the warnings since begin(), and raise the last error as kind."""
    logged.recording = False
    if logged.failed or logged.first is not NULL:
        tell(kind)
    return 0


cdef inline int refused(uint_t err, str text) except -1:
    """done() for a setter, which also returned err: ValueError if it isn't 0,
    with text if aubio didn't say why."""
    done(ValueError)
    if err:
        raise ValueError(text)
    return 0


cdef int tell(kind) except -1:
    cdef kept_warning *kept = logged.first
    cdef kept_warning *warning
    error = None
    # The record is empty before a warning runs Python code.
    logged.first = NULL
    try:
        if logged.failed:
            logged.failed = False
            error = logged.error[:strlen(logged.error)].decode("utf-8", "replace")
        while kept is not NULL:
            try:
                PyErr_WarnFormat(UserWarning, 1, b"%s", kept.text)
            except Exception as e:
                # The filters made it an exception: the last warning to give,
                # and the call's own error comes before it.
                if error is not None:
                    break
                if kind is ValueError:
                    raise ValueError(str(e)) from None
                raise
            warning = kept
            kept = warning.next
            free(warning)
    finally:
        free_warnings(kept)
    if error is not None:
        raise kind(error)
    return 0


aubio_log_set_level_function(AUBIO_LOG_ERR, keep_message, NULL)
aubio_log_set_level_function(AUBIO_LOG_WRN, keep_message, NULL)
