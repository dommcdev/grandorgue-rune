/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

/*
 * The C interface of the GrandOrgue engine, used by the Rune interface.
 *
 * The engine runs on a thread of its own, which owns the configuration, the
 * sound and MIDI systems and the loaded organ, and processes MIDI. Requests
 * and events are JSON (UTF-8). A request is an object {"cmd": "...", ...};
 * see GOBridgeCommands.cpp for the commands and their answers.
 *
 * The functions may be called from any thread. Strings the engine returns
 * are owned by the caller and freed with go_free().
 */

#ifndef GO_ENGINE_H
#define GO_ENGINE_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#ifdef GO_ENGINE_BUILD
#define GO_ENGINE_API __declspec(dllexport)
#else
#define GO_ENGINE_API __declspec(dllimport)
#endif
#else
#define GO_ENGINE_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct GOEngine GOEngine;

/**
 * Called on an engine thread whenever events are waiting; the interface
 * should call go_take_events() soon (not from inside this callback).
 */
typedef void (*go_wake_fn)(void *userData);

/**
 * Starts the engine: reads the configuration, opens audio and MIDI and
 * registers organ packages.
 * @param optionsJson {"instance": "", "config": ""}, both optional; NULL for
 *   the defaults
 * @param wake the wake callback
 * @param userData passed to wake
 * @return the engine, or NULL if it could not start
 */
GO_ENGINE_API GOEngine *go_engine_create(
  const char *optionsJson, go_wake_fn wake, void *userData);

/** Saves nothing, closes the organ and audio, and stops the engine thread. */
GO_ENGINE_API void go_engine_destroy(GOEngine *engine);

/**
 * Runs a request on the engine thread and waits for its answer. While the
 * engine is busy loading an organ it answers {"busy": true} at once, unless
 * the request has "wait": true.
 * @return the answer as JSON; {"error": "..."} on failure
 */
GO_ENGINE_API char *go_call(GOEngine *engine, const char *requestJson);

/** Queues a request without waiting; its answer is discarded. */
GO_ENGINE_API void go_post(GOEngine *engine, const char *requestJson);

/** @return the events since the last call, as a JSON array */
GO_ENGINE_API char *go_take_events(GOEngine *engine);

/** Answers a question event ({"type": "question", "id": n, ...}). */
GO_ENGINE_API void go_answer(GOEngine *engine, uint32_t questionId, int answer);

/** Asks the current organ load or cache update to stop. */
GO_ENGINE_API void go_cancel(GOEngine *engine);

/**
 * Reads the audio meters without waiting for the engine thread.
 * @param out receives the polyphony use (0..1) followed by the peak level of
 *   each output channel (1.0 = full scale); levels reset when read
 * @param capacity the size of out
 * @param outResetGeneration receives a number that changes when the meters
 *   restart, so the interface can clear its clip indicators; may be NULL
 * @return how many values were written (0 when no organ plays)
 */
GO_ENGINE_API size_t go_meters(
  GOEngine *engine, float *out, size_t capacity, uint32_t *outResetGeneration);

/**
 * Copies a panel image's pixels: straight-alpha RGBA8, rows top first.
 * @return the pixels (free with go_free), or NULL for an unknown image
 */
GO_ENGINE_API uint8_t *go_image(
  GOEngine *engine, uint32_t imageId, uint32_t *outWidth, uint32_t *outHeight);

/**
 * @return how many MIDI events have arrived since the engine started, read
 *   without waiting for the engine thread (for an activity light)
 */
GO_ENGINE_API uint32_t go_midi_activity(GOEngine *engine);

/** Frees a string or buffer the engine returned. */
GO_ENGINE_API void go_free(void *ptr);

#ifdef __cplusplus
}
#endif

#endif /* GO_ENGINE_H */
