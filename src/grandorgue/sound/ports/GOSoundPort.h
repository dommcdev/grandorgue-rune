/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDPORT_H
#define GOSOUNDPORT_H

#include <wx/string.h>

#include <vector>

#include "config/GOPortsConfig.h"

class GOSoundBufferPlanarMutable;
class GOSoundCallbackConnector;

class GOSoundPort {
protected:
  GOSoundCallbackConnector &r_CallbackConnector;
  unsigned m_Index;
  bool m_IsOpen;
  wxString m_Name;
  unsigned m_Channels;
  unsigned m_SamplesPerBuffer;
  unsigned m_SampleRate;
  unsigned m_Latency;
  int m_ActualLatency;

  void SetActualLatency(double latency);
  bool AudioCallback(GOSoundBufferPlanarMutable &outputBuffer);

public:
  GOSoundPort(
    GOSoundCallbackConnector &callbackConnector, const wxString &name);
  virtual ~GOSoundPort();

  /** The latency the device reports in ms, or -1 when it doesn't say */
  int GetActualLatency() const { return m_ActualLatency; }

  void Init(
    unsigned channels,
    unsigned sample_rate,
    unsigned samples_per_buffer,
    unsigned latency,
    unsigned index);
  virtual void Open() = 0;
  virtual void StartStream() = 0;
  virtual void Close() = 0;

  /**
   * The format a sound server dictates, which the port must play at: its
   * sample rate, and its samples per buffer (0 when the port can ask the
   * server for the configured one). False for ports that take the configured
   * format.
   */
  virtual bool GetDictatedFormat(
    unsigned &outSampleRate, unsigned &outSamplesPerBuffer) {
    return false;
  }
  /** Whether to connect the outputs to the default output, where it applies */
  virtual void SetConnectOutputs(bool isToConnect) {}

  const wxString &GetName();

  wxString getPortState();
};

#endif
