/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "go_engine.h"

#include <cstdlib>
#include <cstring>

#include "GOBridge.h"

struct GOEngine {
  GOBridge bridge;

  GOEngine(json options, go_wake_fn wake, void *userData)
    : bridge(std::move(options), wake, userData) {}
};

static char *dup_string(const std::string &str) {
  char *result = static_cast<char *>(malloc(str.size() + 1));

  if (result)
    memcpy(result, str.c_str(), str.size() + 1);
  return result;
}

static json parse(const char *text) {
  json result;

  try {
    result = text && *text ? json::parse(text) : json::object();
  } catch (const std::exception &e) {
    result = {{"cmd", ""}, {"parseError", e.what()}};
  }
  return result;
}

extern "C" {

GOEngine *go_engine_create(
  const char *optionsJson, go_wake_fn wake, void *userData) {
  GOEngine *engine = new GOEngine(parse(optionsJson), wake, userData);

  if (!engine->bridge.Start()) {
    delete engine;
    engine = nullptr;
  }
  return engine;
}

void go_engine_destroy(GOEngine *engine) {
  if (engine) {
    engine->bridge.Stop();
    delete engine;
  }
}

char *go_call(GOEngine *engine, const char *requestJson) {
  const json request = parse(requestJson);
  json answer;

  if (request.contains("parseError"))
    answer = {{"error", request["parseError"]}};
  else
    answer = engine->bridge.Call(request);
  return dup_string(
    answer.dump(-1, ' ', false, json::error_handler_t::replace));
}

void go_post(GOEngine *engine, const char *requestJson) {
  engine->bridge.Post(parse(requestJson));
}

char *go_take_events(GOEngine *engine) {
  return dup_string(engine->bridge.TakeEvents().dump(
    -1, ' ', false, json::error_handler_t::replace));
}

void go_answer(GOEngine *engine, uint32_t questionId, int answer) {
  engine->bridge.Answer(questionId, answer);
}

void go_cancel(GOEngine *engine) { engine->bridge.Cancel(); }

size_t go_meters(
  GOEngine *engine, float *out, size_t capacity, uint32_t *outResetGeneration) {
  return engine->bridge.Meters(out, capacity, outResetGeneration);
}

uint8_t *go_image(
  GOEngine *engine, uint32_t imageId, uint32_t *outWidth, uint32_t *outHeight) {
  uint32_t w = 0;
  uint32_t h = 0;
  std::vector<uint8_t> pixels = engine->bridge.Image(imageId, w, h);
  uint8_t *result = nullptr;

  if (!pixels.empty()) {
    result = static_cast<uint8_t *>(malloc(pixels.size()));
    if (result)
      memcpy(result, pixels.data(), pixels.size());
  }
  if (outWidth)
    *outWidth = w;
  if (outHeight)
    *outHeight = h;
  return result;
}

uint32_t go_midi_activity(GOEngine *engine) {
  return engine->bridge.GetMidiEventCount();
}

void go_free(void *ptr) { free(ptr); }
}
