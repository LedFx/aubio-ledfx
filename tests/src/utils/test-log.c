#include <aubio.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "aubio_priv.h"

// uintptr_t below: aubio takes the data as void *, logging() only reads it
const char_t *hdr = "CUSTOM HEADER: ";
const char_t *hdr2 = "OTHER HEADER: ";

/* an example of logging function that adds a custom header and prints
 * aubio debug messages on stdout instead of stderr */
static void logging(int level, const char_t *message, void *data) {
  FILE *out;
  // fprintf(stdout, "using custom logging function\n");
  if (level == AUBIO_LOG_ERR) {
    out = stderr;
  } else {
    out = stdout;
  }
  if ((level >= 0) && (data != NULL)) {
    fprintf(out, "%s", (const char_t *)data);
  }
  fprintf(out, "%s", message);
}

/* a logging function that logs again before it reads its own message: with
 * one buffer shared by every aubio_log call, the inner call overwrites the
 * message the outer call is still reading (as two threads logging at once
 * would) */
static int nested_depth = 0;
static int nested_ok = 1;

static void nested_logging(int level, const char_t *message, void *data) {
  (void)level;
  (void)data;
  if (nested_depth == 0) {
    char_t expected[64];
    strncpy(expected, message, sizeof(expected) - 1);
    expected[sizeof(expected) - 1] = '\0';
    nested_depth++;
    AUBIO_MSG("inner message from inside a log function\n");
    nested_depth--;
    if (strcmp(message, expected) != 0) {
      fprintf(stderr, "outer message was overwritten: \"%s\" became \"%s\"\n",
              expected, message);
      nested_ok = 0;
    }
  }
}

int main(void) {
  fprintf(stdout, "### testing normal logging\n");
  AUBIO_ERR("testing normal AUBIO_LOG_ERR\n");
  AUBIO_INF("testing normal AUBIO_LOG_INF\n");
  AUBIO_WRN("testing normal AUBIO_LOG_WRN\n");
  AUBIO_MSG("testing normal AUBIO_LOG_MSG\n");
  AUBIO_DBG("testing normal AUBIO_LOG_DBG\n");

  fprintf(stdout, "### testing with one custom function\n");
  aubio_log_set_function(logging, (void *)(uintptr_t)hdr);
  AUBIO_ERR("testing custom set_function AUBIO_LOG_ERR\n");
  AUBIO_INF("testing custom set_function AUBIO_LOG_INF\n");
  AUBIO_WRN("testing custom set_function AUBIO_LOG_WRN\n");
  AUBIO_MSG("testing custom set_function AUBIO_LOG_MSG\n");
  AUBIO_DBG("testing custom set_function AUBIO_LOG_DBG\n");

  fprintf(stdout, "### testing resetted logging\n");
  aubio_log_reset();
  AUBIO_ERR("testing again normal AUBIO_LOG_ERR\n");
  AUBIO_INF("testing again normal AUBIO_LOG_INF\n");
  AUBIO_WRN("testing again normal AUBIO_LOG_WRN\n");
  AUBIO_MSG("testing again normal AUBIO_LOG_MSG\n");
  AUBIO_DBG("testing again normal AUBIO_LOG_DBG\n");

  fprintf(stdout, "### testing per level customization\n");
  aubio_log_set_level_function(AUBIO_LOG_ERR, logging, (void *)(uintptr_t)hdr2);
  aubio_log_set_level_function(AUBIO_LOG_WRN, logging, NULL);
  aubio_log_set_level_function(AUBIO_LOG_MSG, logging, (void *)(uintptr_t)hdr);
  AUBIO_ERR("testing custom set_level_function AUBIO_LOG_ERR\n");
  AUBIO_INF("testing again normal AUBIO_LOG_INF\n");
  AUBIO_WRN("testing custom set_level_function AUBIO_LOG_WRN with data=NULL\n");
  AUBIO_MSG("testing custom set_level_function AUBIO_LOG_MSG\n");
  AUBIO_DBG("testing again normal AUBIO_LOG_DBG\n");

  fprintf(stdout, "### testing a log function that logs again\n");
  aubio_log_set_level_function(AUBIO_LOG_MSG, nested_logging, NULL);
  AUBIO_MSG("outer message\n");
  aubio_log_reset();
  if (!nested_ok) {
    return 1;
  }

  return 0;
}
