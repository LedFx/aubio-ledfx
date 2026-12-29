/*
  Copyright (C) 2016 Paul Brossier <piem@aubio.org>

  This file is part of aubio.

  aubio is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  aubio is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with aubio.  If not, see <http://www.gnu.org/licenses/>.

*/

#include "aubio_priv.h"
#include "log.h"

/** array of pointers to logging functions, one per level */
static aubio_log_function_t aubio_log_function[AUBIO_LOG_LAST_LEVEL];
/** array of pointers to closure passed to logging functions, one per level */
static void *aubio_log_user_data[AUBIO_LOG_LAST_LEVEL];

// no header declares it, but libaubio has always exported it
void aubio_default_log(sint_t level, const char_t *message, void *data);

/** private function used by default by logging functions */
void aubio_default_log(sint_t level, const char_t *message, void *data UNUSED) {
  FILE *out;
  out = stdout;
  if (level == AUBIO_LOG_ERR || level == AUBIO_LOG_DBG ||
      level == AUBIO_LOG_WRN) {
    out = stderr;
  }
  fprintf(out, "%s", message);
  // fflush(out);
}

uint_t aubio_log(sint_t level, const char_t *fmt, ...) {
  aubio_log_function_t fun = NULL;
  /* one buffer per call, not one shared static buffer: two threads logging
     at once, or a log function that logs again, would overwrite the message
     another call is still reading */
  char buffer[512];

  va_list args;
  va_start(args, fmt);
  vsnprintf(buffer, sizeof(buffer), fmt, args);
  va_end(args);

  if ((level >= 0) && (level < AUBIO_LOG_LAST_LEVEL)) {
    fun = aubio_log_function[level];
    if (fun != NULL) {
      (*fun)(level, buffer, aubio_log_user_data[level]);
    } else {
      aubio_default_log(level, buffer, NULL);
    }
  }
  return AUBIO_FAIL;
}

void aubio_log_reset(void) {
  uint_t i = 0;
  for (i = 0; i < AUBIO_LOG_LAST_LEVEL; i++) {
    aubio_log_set_level_function((sint_t)i, aubio_default_log, NULL);
  }
}

aubio_log_function_t aubio_log_set_level_function(sint_t level,
                                                  aubio_log_function_t fun,
                                                  void *data) {
  aubio_log_function_t old = NULL;
  if ((level >= 0) && (level < AUBIO_LOG_LAST_LEVEL)) {
    old = aubio_log_function[level];
    aubio_log_function[level] = fun;
    aubio_log_user_data[level] = data;
  }
  return old;
}

void aubio_log_set_function(aubio_log_function_t fun, void *data) {
  uint_t i = 0;
  for (i = 0; i < AUBIO_LOG_LAST_LEVEL; i++) {
    aubio_log_set_level_function((sint_t)i, fun, data);
  }
}
