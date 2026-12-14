/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDJACKPORT_H
#define GOSOUNDJACKPORT_H

#include <vector>

#if defined(GO_USE_JACK)
#if defined(_WIN32) && !defined(WIN32)
// workaround of the bug in the old jack that was fixed in
// https://github.com/jackaudio/jack2/commit/49f06118a105f480634d9728ffdd4bfe2310860a
// otherwise it couldnt compiled with mingw
#define WIN32 1
#endif
#include <jack/jack.h>

#include "sound/buffer/GOSoundBufferPlanarManaged.h"
#endif

#include "GOSoundPort.h"
#include "GOSoundPortFactory.h"

class GOSoundJackPort : public GOSoundPort {
public:
  static const wxString PORT_NAME;

  GOSoundJackPort(
    GOSoundCallbackConnector &callbackConnector, const wxString &name);
  ~GOSoundJackPort();

#if defined(GO_USE_JACK)
private:
  jack_client_t *mp_JackClient = nullptr;
  std::vector<jack_port_t *> mp_JackOutPorts;
  // JACK is natively planar (one mono port per channel); this planar buffer
  // of one engine period (samples per buffer) is what
  // GOSoundPort::AudioCallback() fills
  GOSoundBufferPlanarManaged m_GoBuffer;
  // The JACK buffer size matches the engine's when the port opens, but may
  // change while it plays (PipeWire changes its quantum as other clients come
  // and go). The engine renders whole periods into this FIFO and each JACK
  // period takes the frames it needs from its start, so it holds less than
  // one engine period between JACK periods
  GOSoundBufferPlanarManaged m_Fifo;
  unsigned m_NFifoFrames = 0;
  // PipeWire's JACK, which plays at the buffer size the port asks for; a
  // JACK server plays at its own
  bool m_IsPipeWire = false;
  bool m_IsOpen = false;
  bool m_IsStarted = false;

  static void jackLatencyCallback(
    jack_latency_callback_mode_t mode, void *pData);
  static int jackProcessCallback(jack_nframes_t nFrames, void *pData);
  static void jackShutdownCallback(void *pData);

  static wxString getName();

  /**
   * Renders engine periods into the FIFO until it holds at least nFrames.
   * @return false when the engine asked to stop
   */
  bool EnsureFifoFrames(unsigned nFrames);
  /** Drops the first nFrames of the FIFO, moving the rest to its start. */
  void ConsumeFifoFrames(unsigned nFrames);
  /** Connects the outputs to the default output, as the system's ports. */
  void ConnectOutputs();

public:
  void Open();
  void StartStream();
  bool GetDictatedFormat(
    unsigned &outSampleRate, unsigned &outSamplesPerBuffer) override;
#endif /* GO_USE_JACK */
private:
  bool m_IsToConnectOutputs = true;

public:
  void SetConnectOutputs(bool isToConnect) override {
    m_IsToConnectOutputs = isToConnect;
  }

public:
  void Close();

  static const std::vector<wxString> &getApis() {
    return GOSoundPortFactory::c_NoApis;
  }
  static GOSoundPort *create(
    const GOPortsConfig &portsConfig,
    GOSoundCallbackConnector &callbackConnector,
    GODeviceNamePattern &pattern);
  static void addDevices(
    const GOPortsConfig &portsConfig, std::vector<GOSoundDevInfo> &list);
};

#endif /* GOSOUNDJACKPORT_H */
