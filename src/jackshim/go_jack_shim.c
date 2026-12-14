/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

/*
 * A run-time loader for the JACK client library.
 *
 * RtAudio, RtMidi, PortAudio and GOSoundJackPort call the JACK API directly.
 * Linking them against libjack makes the program fail to start on a system
 * without it, and bundling libjack (as an AppImage would) breaks JACK, because
 * the client library must match the running server (jackd or PipeWire).
 *
 * So the program links this file instead of -ljack. It defines every JACK
 * function those backends call. The first call opens the system's libjack with
 * dlopen() and forwards to it. Without a libjack, jack_client_open() fails as
 * if no server were running, and the backends report JACK as unavailable.
 *
 * The ring buffer functions are implemented here: they never talk to the
 * server, and RtMidi uses them between its own threads.
 */

#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include <jack/jack.h>
#include <jack/midiport.h>
#include <jack/ringbuffer.h>

static void *p_lib = NULL;
static pthread_once_t s_once = PTHREAD_ONCE_INIT;

static void load_lib(void) {
  const char *names[] = {"libjack.so.0", "libjack.so", NULL};

  if (!getenv("GO_DISABLE_JACK"))
    for (int i = 0; names[i] && !p_lib; i++)
      p_lib = dlopen(names[i], RTLD_NOW | RTLD_LOCAL);
}

static void *find_symbol(const char *name) {
  pthread_once(&s_once, load_lib);
  return p_lib ? dlsym(p_lib, name) : NULL;
}

/* Returns 1 when the system's libjack has been loaded. */
int go_jack_shim_is_available(void) {
  return find_symbol("jack_client_open") != NULL;
}

/* Resolves the real function once and caches it in a static pointer. */
#define RESOLVE(type, name)                                                    \
  static type p_##name = NULL;                                                 \
  static int s_##name##_tried = 0;                                             \
  if (!s_##name##_tried) {                                                     \
    p_##name = (type)find_symbol(#name);                                       \
    s_##name##_tried = 1;                                                      \
  }

/* Defines a forwarding function that returns `fallback` without libjack. */
#define FORWARD(ret, name, fallback, params, args)                             \
  ret name params {                                                            \
    typedef ret(*fn_t) params;                                                 \
    RESOLVE(fn_t, name)                                                        \
    return p_##name ? p_##name args : (fallback);                              \
  }

/* Defines a forwarding function without a result. */
#define FORWARD_VOID(name, params, args)                                       \
  void name params {                                                           \
    typedef void(*fn_t) params;                                                \
    RESOLVE(fn_t, name)                                                        \
    if (p_##name)                                                              \
      p_##name args;                                                           \
  }

jack_client_t *jack_client_open(
  const char *client_name, jack_options_t options, jack_status_t *status, ...) {
  typedef jack_client_t *(*fn_t)(
    const char *, jack_options_t, jack_status_t *, ...);
  RESOLVE(fn_t, jack_client_open)
  jack_client_t *client = NULL;

  if (p_jack_client_open) {
    if (options & JackServerName) {
      va_list ap;

      va_start(ap, status);
      const char *serverName = va_arg(ap, const char *);
      va_end(ap);
      client = p_jack_client_open(client_name, options, status, serverName);
    } else
      client = p_jack_client_open(client_name, options, status);
  } else if (status)
    *status = (jack_status_t)(JackFailure | JackServerFailed);
  return client;
}

FORWARD(int, jack_activate, -1, (jack_client_t * c), (c))
FORWARD(int, jack_client_close, -1, (jack_client_t * c), (c))
FORWARD(int, jack_client_name_size, 64, (void), ())
FORWARD(
  int,
  jack_connect,
  -1,
  (jack_client_t * c, const char *src, const char *dst),
  (c, src, dst))
FORWARD(int, jack_deactivate, -1, (jack_client_t * c), (c))
FORWARD(jack_nframes_t, jack_frame_time, 0, (const jack_client_t *c), (c))
FORWARD(jack_nframes_t, jack_get_buffer_size, 0, (jack_client_t * c), (c))
FORWARD(char *, jack_get_client_name, NULL, (jack_client_t * c), (c))
FORWARD(
  const char **,
  jack_get_ports,
  NULL,
  (jack_client_t * c, const char *name, const char *type, unsigned long flags),
  (c, name, type, flags))
FORWARD(jack_nframes_t, jack_get_sample_rate, 0, (jack_client_t * c), (c))
FORWARD(jack_time_t, jack_get_time, 0, (void), ())
FORWARD(const char *, jack_get_version_string, "", (void), ())
FORWARD_VOID(
  jack_on_shutdown,
  (jack_client_t * c, JackShutdownCallback cb, void *arg),
  (c, cb, arg))
FORWARD(
  jack_port_t *,
  jack_port_by_name,
  NULL,
  (jack_client_t * c, const char *name),
  (c, name))
FORWARD(int, jack_port_connected, 0, (const jack_port_t *p), (p))
FORWARD(
  int, jack_port_disconnect, -1, (jack_client_t * c, jack_port_t *p), (c, p))
FORWARD(
  void *,
  jack_port_get_buffer,
  NULL,
  (jack_port_t * p, jack_nframes_t n),
  (p, n))
FORWARD(jack_nframes_t, jack_port_get_latency, 0, (jack_port_t * p), (p))
FORWARD_VOID(
  jack_port_get_latency_range,
  (jack_port_t * p, jack_latency_callback_mode_t mode, jack_latency_range_t *r),
  (p, mode, r))
FORWARD(const char *, jack_port_name, "", (const jack_port_t *p), (p))
FORWARD(int, jack_port_name_size, 256, (void), ())
FORWARD(
  jack_port_t *,
  jack_port_register,
  NULL,
  (jack_client_t * c,
   const char *name,
   const char *type,
   unsigned long flags,
   unsigned long size),
  (c, name, type, flags, size))
FORWARD(
  int,
  jack_port_rename,
  -1,
  (jack_client_t * c, jack_port_t *p, const char *name),
  (c, p, name))
FORWARD(
  int, jack_port_set_name, -1, (jack_port_t * p, const char *name), (p, name))
FORWARD(
  int, jack_port_unregister, -1, (jack_client_t * c, jack_port_t *p), (c, p))
FORWARD(
  int,
  jack_set_client_registration_callback,
  -1,
  (jack_client_t * c, JackClientRegistrationCallback cb, void *arg),
  (c, cb, arg))
FORWARD(
  int, jack_set_buffer_size, -1, (jack_client_t * c, jack_nframes_t n), (c, n))
FORWARD_VOID(jack_set_error_function, (void (*func)(const char *)), (func))
FORWARD(
  int,
  jack_set_latency_callback,
  -1,
  (jack_client_t * c, JackLatencyCallback cb, void *arg),
  (c, cb, arg))
FORWARD(
  int,
  jack_set_process_callback,
  -1,
  (jack_client_t * c, JackProcessCallback cb, void *arg),
  (c, cb, arg))
FORWARD(
  int,
  jack_set_sample_rate_callback,
  -1,
  (jack_client_t * c, JackSampleRateCallback cb, void *arg),
  (c, cb, arg))
FORWARD(
  int,
  jack_set_xrun_callback,
  -1,
  (jack_client_t * c, JackXRunCallback cb, void *arg),
  (c, cb, arg))
FORWARD(uint32_t, jack_midi_get_event_count, 0, (void *buf), (buf))
FORWARD(
  int,
  jack_midi_event_get,
  -1,
  (jack_midi_event_t * e, void *buf, uint32_t i),
  (e, buf, i))
FORWARD_VOID(jack_midi_clear_buffer, (void *buf), (buf))
FORWARD(
  jack_midi_data_t *,
  jack_midi_event_reserve,
  NULL,
  (void *buf, jack_nframes_t t, size_t size),
  (buf, t, size))

void jack_free(void *ptr) {
  typedef void (*fn_t)(void *);
  RESOLVE(fn_t, jack_free)
  if (p_jack_free)
    p_jack_free(ptr);
  else
    free(ptr);
}

/* A single-reader single-writer ring buffer, compatible with JACK's. */

jack_ringbuffer_t *jack_ringbuffer_create(size_t sz) {
  jack_ringbuffer_t *rb = calloc(1, sizeof(jack_ringbuffer_t));
  unsigned bits = 1;

  if (rb) {
    while (((size_t)1 << bits) < sz)
      bits++;
    rb->size = (size_t)1 << bits;
    rb->size_mask = rb->size - 1;
    rb->buf = malloc(rb->size);
    if (!rb->buf) {
      free(rb);
      rb = NULL;
    }
  }
  return rb;
}

void jack_ringbuffer_free(jack_ringbuffer_t *rb) {
  if (rb) {
    free(rb->buf);
    free(rb);
  }
}

static size_t load(const size_t *p) {
  return __atomic_load_n(p, __ATOMIC_ACQUIRE);
}

static void store(size_t *p, size_t v) {
  __atomic_store_n(p, v, __ATOMIC_RELEASE);
}

size_t jack_ringbuffer_read_space(const jack_ringbuffer_t *rb) {
  size_t w = load(&rb->write_ptr);
  size_t r = load(&rb->read_ptr);

  return (w - r) & rb->size_mask;
}

size_t jack_ringbuffer_write_space(const jack_ringbuffer_t *rb) {
  size_t w = load(&rb->write_ptr);
  size_t r = load(&rb->read_ptr);

  return (r - w - 1) & rb->size_mask;
}

/* Copies up to cnt readable bytes into dest without consuming them. */
static size_t copy_out(const jack_ringbuffer_t *rb, char *dest, size_t cnt) {
  size_t avail = jack_ringbuffer_read_space(rb);
  size_t n = cnt < avail ? cnt : avail;
  size_t start = rb->read_ptr & rb->size_mask;
  size_t first = rb->size - start;

  if (n <= first)
    memcpy(dest, rb->buf + start, n);
  else {
    memcpy(dest, rb->buf + start, first);
    memcpy(dest + first, rb->buf, n - first);
  }
  return n;
}

size_t jack_ringbuffer_peek(jack_ringbuffer_t *rb, char *dest, size_t cnt) {
  return copy_out(rb, dest, cnt);
}

size_t jack_ringbuffer_read(jack_ringbuffer_t *rb, char *dest, size_t cnt) {
  size_t n = copy_out(rb, dest, cnt);

  store(&rb->read_ptr, (rb->read_ptr + n) & rb->size_mask);
  return n;
}

void jack_ringbuffer_read_advance(jack_ringbuffer_t *rb, size_t cnt) {
  store(&rb->read_ptr, (rb->read_ptr + cnt) & rb->size_mask);
}

size_t jack_ringbuffer_write(
  jack_ringbuffer_t *rb, const char *src, size_t cnt) {
  size_t avail = jack_ringbuffer_write_space(rb);
  size_t n = cnt < avail ? cnt : avail;
  size_t start = rb->write_ptr & rb->size_mask;
  size_t first = rb->size - start;

  if (n <= first)
    memcpy(rb->buf + start, src, n);
  else {
    memcpy(rb->buf + start, src, first);
    memcpy(rb->buf, src + first, n - first);
  }
  store(&rb->write_ptr, (rb->write_ptr + n) & rb->size_mask);
  return n;
}
