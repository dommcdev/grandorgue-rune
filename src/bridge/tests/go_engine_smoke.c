/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

/*
 * A smoke test of the C interface: starts the engine, loads the demo organ
 * shipped with GrandOrgue, reads a panel and its first image, presses a
 * drawstop and checks the change arrives as an event.
 *
 *   go_engine_smoke [organ file]
 *
 * It runs in a scratch HOME under /tmp, so the user's configuration is not
 * touched. Exits 0 on success.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "../go_engine.h"

static void wake(void *userData) { (void)userData; }

static char *call(GOEngine *engine, const char *request) {
  char *answer = go_call(engine, request);

  printf(
    "> %s\n< %.300s%s\n", request, answer, strlen(answer) > 300 ? "..." : "");
  return answer;
}

/* Waits up to seconds for an event containing needle; returns 1 if seen */
static int wait_for(GOEngine *engine, const char *needle, int seconds) {
  int found = 0;

  for (int i = 0; i < seconds * 20 && !found; i++) {
    char *events = go_take_events(engine);

    if (strcmp(events, "[]")) {
      printf("events: %.400s%s\n", events, strlen(events) > 400 ? "..." : "");
      found = strstr(events, needle) != NULL;
    }
    go_free(events);
    if (!found)
      usleep(50000);
  }
  return found;
}

int main(int argc, char **argv) {
  int failures = 0;
  char home[] = "/tmp/go-engine-smoke-XXXXXX";

  // a scratch home, so the engine never writes into the user's configuration
  if (!mkdtemp(home)) {
    perror("mkdtemp");
    return 1;
  }
  setenv("HOME", home, 1);
  unsetenv("XDG_CONFIG_HOME");
  unsetenv("XDG_DATA_HOME");
  unsetenv("XDG_CACHE_HOME");

  GOEngine *engine = go_engine_create("{}", wake, NULL);

  if (!engine) {
    fprintf(stderr, "the engine did not start\n");
    return 1;
  }
  go_free(call(engine, "{\"cmd\":\"state\"}"));

  char *organs = call(engine, "{\"cmd\":\"organs\"}");

  if (!strstr(organs, "demo")) {
    fprintf(stderr, "the demo organ is not in the library\n");
    failures++;
  }
  go_free(organs);

  char request[4096];

  if (argc > 1)
    snprintf(
      request,
      sizeof(request),
      "{\"cmd\":\"openFile\",\"path\":\"%s\"}",
      argv[1]);
  else
    snprintf(request, sizeof(request), "{\"cmd\":\"loadOrgan\",\"index\":0}");
  go_post(engine, request);
  if (!wait_for(engine, "organLoaded", 120)) {
    fprintf(stderr, "the organ did not load\n");
    failures++;
  }

  char *state = call(engine, "{\"cmd\":\"state\"}");

  if (!strstr(state, "\"panels\"")) {
    fprintf(stderr, "no panels in the state\n");
    failures++;
  }
  go_free(state);

  char *panel = go_call(engine, "{\"cmd\":\"panel\",\"panel\":0}");

  printf("panel 0: %zu bytes of JSON\n", strlen(panel));
  if (!strstr(panel, "\"controls\"") || !strstr(panel, "\"i\":")) {
    fprintf(stderr, "panel 0 has no drawing operations\n");
    failures++;
  }
  go_free(panel);

  uint32_t w = 0;
  uint32_t h = 0;
  uint8_t *pixels = go_image(engine, 1, &w, &h);

  printf("image 1: %ux%u\n", w, h);
  if (!pixels || !w || !h) {
    fprintf(stderr, "image 1 has no pixels\n");
    failures++;
  }
  go_free(pixels);

  float meters[16];
  uint32_t generation = 0;
  size_t n = go_meters(engine, meters, 16, &generation);

  printf("meters: %zu values, generation %u\n", n, generation);

  go_free(call(engine, "{\"cmd\":\"midiObjects\"}"));
  go_free(call(engine, "{\"cmd\":\"settings\"}"));
  go_free(call(engine, "{\"cmd\":\"midiDevices\"}"));

  // Press every point of the main panel's left drawstop column until a
  // control changes, which must come back as a "panel" event
  int changed = 0;

  for (int y = 100; y < 600 && !changed; y += 20) {
    snprintf(
      request,
      sizeof(request),
      "{\"cmd\":\"panelMouse\",\"panel\":0,\"x\":80,\"y\":%d,\"action\":"
      "\"down\"}",
      y);
    go_free(go_call(engine, request));
    go_free(go_call(
      engine, "{\"cmd\":\"panelMouse\",\"panel\":0,\"action\":\"up\"}"));
    changed = wait_for(engine, "\"type\":\"panel\"", 1);
  }
  if (!changed) {
    fprintf(stderr, "pressing the panel changed nothing\n");
    failures++;
  }

  go_free(call(engine, "{\"cmd\":\"closeOrgan\"}"));
  go_engine_destroy(engine);

  // the configuration must have been saved in the XDG location
  char configPath[sizeof(home) + 48];

  snprintf(
    configPath,
    sizeof(configPath),
    "%s/.config/grandorgue-rune/grandorgue.conf",
    home);
  FILE *pConfig = fopen(configPath, "rb");

  if (!pConfig) {
    fprintf(stderr, "no configuration was saved at %s\n", configPath);
    failures++;
  } else {
    // in plain text, not gzip
    int first = fgetc(pConfig);

    if (first == 0x1f) {
      fprintf(stderr, "the configuration is compressed\n");
      failures++;
    }
    fclose(pConfig);
  }

  char removeCommand[sizeof(home) + 16];

  snprintf(removeCommand, sizeof(removeCommand), "rm -rf '%s'", home);
  if (system(removeCommand) != 0)
    fprintf(stderr, "could not remove %s\n", home);
  printf(failures ? "FAILED (%d)\n" : "OK\n", failures);
  return failures ? 1 : 0;
}
