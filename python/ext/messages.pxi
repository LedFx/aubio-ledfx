# What aubio logs during a call: kept until the call is over, then given as Python
# warnings and errors. A warning can run any Python code, which can call aubio
# again or let another thread in, so none is given in the middle of a call.
#
#     begin()
#     err = aubio_onset_set_silence(o, silence)
#     refused(err, "onset.set_silence()")
#
# made() is for a constructor, and done() for a call that returns nothing. Nothing else
# may stand between begin() and these three but the end of a critical section: an
# exception there would leave this thread recording.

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
        return  # nobody would tell it
    # without the newline at its end
    length = min(strcspn(message, b"\n"), <size_t>MESSAGE_SIZE - 1)
    if level == AUBIO_LOG_ERR:
        text = logged.error
        logged.failed = True
    else:
        # logged.last is only there if logged.first is
        if (logged.first is not NULL and strlen(logged.last.text) == length
                and memcmp(logged.last.text, message, length) == 0):
            return  # the same again, as for the next value of an array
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
        tell(kind, False)
    return 0


cdef inline int refused(uint_t err, str called) except -1:
    """done() for a setter, which also returned err: ValueError if it isn't 0, with
    the reason that aubio logged. Some functions log it as a warning: the last one
    is the error then, and not a warning too."""
    logged.recording = False
    if logged.failed or logged.first is not NULL:
        tell(ValueError, err != 0)
    if err:
        raise ValueError(f"{called} failed")
    return 0


cdef inline int made(bint there, str name) except -1:
    """done() for new_aubio_X(), which gives NULL when it can't make the object. It logs
    why, unless there is no memory."""
    logged.recording = False
    if logged.failed or logged.first is not NULL:
        tell(RuntimeError, not there)
    if not there:
        raise MemoryError(f"not enough memory for an aubio.{name}")
    return 0


cdef str as_str(const char *message):
    """Not every message is UTF-8: some hold what the caller gave, cut anywhere."""
    return message[:strlen(message)].decode("utf-8", "replace")


cdef int tell(kind, bint warning_is_reason) except -1:
    cdef kept_warning *kept = logged.first
    cdef kept_warning *warning
    cdef kept_warning *reason = NULL
    error = None
    # The record is empty before a warning runs Python code.
    logged.first = NULL
    try:
        if logged.failed:
            logged.failed = False
            error = as_str(logged.error)
        elif warning_is_reason:
            reason = logged.last
            error = "AUBIO ERROR: " + as_str(reason.text).removeprefix("AUBIO WARNING: ")
        while kept is not reason:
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
