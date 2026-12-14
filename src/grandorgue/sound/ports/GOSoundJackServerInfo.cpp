/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOSoundJackServerInfo.h"

#include <cstdlib>

#if defined(GO_USE_JACK)
#if defined(_WIN32) && !defined(WIN32)
#define WIN32 1
#endif
#include <cstring>

#include <jack/jack.h>
#endif

GOSoundJackServerInfo GOSoundJackServerInfo::query() {
  GOSoundJackServerInfo info;
  const char *pLatency = std::getenv("PIPEWIRE_LATENCY");

  info.environmentLatency = pLatency ? pLatency : "";
#if defined(GO_USE_JACK)
  jack_status_t status;
  jack_client_t *pClient
    = jack_client_open("GrandOrgueProbe", JackNoStartServer, &status, nullptr);

  if (pClient) {
    const char *pVersion = jack_get_version_string();

    info.isAvailable = true;
    info.isPipeWire = pVersion && std::strstr(pVersion, "PipeWire");
    info.sampleRate = jack_get_sample_rate(pClient);
    info.samplesPerBuffer = jack_get_buffer_size(pClient);
    jack_client_close(pClient);
  }
#endif
  return info;
}
