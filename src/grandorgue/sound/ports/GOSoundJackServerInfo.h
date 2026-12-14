/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDJACKSERVERINFO_H
#define GOSOUNDJACKSERVERINFO_H

#include <string>

/**
 * What a running JACK server (jackd, or PipeWire's JACK) plays at, so the
 * interface can offer the native JACK output and set GrandOrgue's sample
 * rate and samples per buffer to match it. Needs no JACK headers.
 */
struct GOSoundJackServerInfo {
  bool isAvailable = false;
  bool isPipeWire = false;
  unsigned sampleRate = 0;
  unsigned samplesPerBuffer = 0;
  // PIPEWIRE_LATENCY as set where the program was started ("" if not set):
  // it decides what GrandOrgue asks PipeWire for
  std::string environmentLatency;

  /**
   * Asks the running server with a short-lived client; never starts a server.
   * Without JACK support or a running server, isAvailable is false.
   */
  static GOSoundJackServerInfo query();
};

#endif /* GOSOUNDJACKSERVERINFO_H */
