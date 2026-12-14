/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

// wx should be included before windows.h (from jack.h), otherwise it cannot be
// compiled with mingw
#include "GOSoundJackPort.h"

#include <cstring>

#include <wx/log.h>

#include "config/GODeviceNamePattern.h"
#include "sound/buffer/GOSoundBufferMutableMono.h"

const wxString GOSoundJackPort::PORT_NAME = wxT("Jack");

GOSoundJackPort::GOSoundJackPort(
  GOSoundCallbackConnector &callbackConnector, const wxString &name)
  : GOSoundPort(callbackConnector, name) {}

GOSoundJackPort::~GOSoundJackPort() { Close(); }

#if defined(GO_USE_JACK)

#define MAX_CHANNELS_COUNT 64
// The longest JACK period the port plays (JACK's own limit); longer ones are
// silent
#define MAX_JACK_FRAMES 8192

static const jack_options_t JACK_OPTIONS = JackNullOption;
static const char *CLIENT_NAME = "GrandOrgueAudio";
static const wxString DEVICE_NAME = "Native Output";

void GOSoundJackPort::jackLatencyCallback(
  jack_latency_callback_mode_t mode, void *pData) {
  if (mode == JackPlaybackLatency) {
    GOSoundJackPort *const pPort = (GOSoundJackPort *)pData;

    if (pPort->m_Channels) {
      jack_latency_range_t range;

      jack_port_get_latency_range(
        pPort->mp_JackOutPorts[0], JackPlaybackLatency, &range);
      pPort->SetActualLatency(range.min / (double)pPort->m_SampleRate);
      wxLogDebug("JACK actual latency set to %d ms", pPort->m_ActualLatency);
    }
  }
}

bool GOSoundJackPort::EnsureFifoFrames(unsigned nFrames) {
  const unsigned nPeriodFrames = m_GoBuffer.GetNFrames();
  bool isContinue = true;

  while (isContinue && m_NFifoFrames < nFrames) {
    isContinue = AudioCallback(m_GoBuffer);
    for (unsigned channelI = 0; channelI < m_Channels; ++channelI)
      m_Fifo.GetChannelBuffer(channelI)
        .GetSubBuffer(m_NFifoFrames, nPeriodFrames)
        .CopyFrom(m_GoBuffer.GetChannelBuffer(channelI));
    m_NFifoFrames += nPeriodFrames;
  }
  return isContinue;
}

void GOSoundJackPort::ConsumeFifoFrames(unsigned nFrames) {
  const unsigned nLeftFrames = m_NFifoFrames - nFrames;

  if (nLeftFrames)
    for (unsigned channelI = 0; channelI < m_Channels; ++channelI) {
      float *pData = m_Fifo.GetChannelBuffer(channelI).GetData();

      std::memmove(pData, pData + nFrames, nLeftFrames * sizeof(*pData));
    }
  m_NFifoFrames = nLeftFrames;
}

int GOSoundJackPort::jackProcessCallback(jack_nframes_t nFrames, void *pData) {
  GOSoundJackPort *const pPort = (GOSoundJackPort *)pData;
  const bool isPlaying = pPort->m_IsStarted && nFrames <= MAX_JACK_FRAMES;
  const bool isContinue = isPlaying ? pPort->EnsureFifoFrames(nFrames) : true;
  const unsigned nChannels = pPort->m_Channels;

  for (unsigned channelI = 0; channelI < nChannels; ++channelI) {
    jack_default_audio_sample_t *pOut
      = (jack_default_audio_sample_t *)jack_port_get_buffer(
        pPort->mp_JackOutPorts[channelI], nFrames);
    GOSoundBufferMutableMono monoBuffer(pOut, nFrames);

    if (isPlaying)
      // both the FIFO's channel and the JACK port buffer are contiguous, so
      // this is a straight per-channel copy
      monoBuffer.CopyFrom(
        pPort->m_Fifo.GetChannelBuffer(channelI).GetSubBuffer(0, nFrames));
    else
      // wipe the jack buffer
      monoBuffer.FillWithSilence();
  }
  if (isPlaying)
    pPort->ConsumeFifoFrames(nFrames);
  return isContinue ? 0 : 1;
}

void GOSoundJackPort::jackShutdownCallback(void *pData) {
  // GOSoundJackPort * const pPort = (GOSoundJackPort *) pData;
}

void GOSoundJackPort::Open() {
  Close();

  wxLogDebug("Connecting to a jack server");

  jack_status_t jack_status;

  mp_JackClient
    = jack_client_open(CLIENT_NAME, JACK_OPTIONS, &jack_status, nullptr);

  if (!mp_JackClient) {
    if (jack_status & JackServerFailed)
      throw wxString::Format("Unable to connect to a JACK server");
    throw wxString::Format(
      "jack_client_open() failed, status = 0x%2.0x", jack_status);
  }
  if (jack_status & JackServerStarted)
    wxLogDebug("JACK server started");
  if (jack_status & JackNameNotUnique)
    wxLogDebug(
      "Unique name `%s' assigned", jack_get_client_name(mp_JackClient));

  const jack_nframes_t sampleRate = jack_get_sample_rate(mp_JackClient);
  const char *pVersion = jack_get_version_string();

  if (sampleRate != m_SampleRate)
    throw wxString::Format(
      "Device %s wants a different sample rate: %d.\nPlease adjust the "
      "GrandOrgue audio settings.",
      m_Name,
      sampleRate);
  // A buffer size other than the engine's is bridged by m_Fifo
  m_IsPipeWire = pVersion && std::strstr(pVersion, "PipeWire");
  wxLogDebug(
    "JACK %s: %u frames a period, the engine renders %u",
    pVersion ? pVersion : "",
    (unsigned)jack_get_buffer_size(mp_JackClient),
    m_SamplesPerBuffer);

  char portName[32];

  if (m_Channels) {
    mp_JackOutPorts.clear();
    for (unsigned channelI = 0; channelI < m_Channels; ++channelI) {
      snprintf(portName, sizeof(portName), "out_%d", channelI);

      jack_port_t *pJackOutPort = jack_port_register(
        mp_JackClient, portName, JACK_DEFAULT_AUDIO_TYPE, JackPortIsOutput, 0);

      if (!pJackOutPort)
        throw wxString::Format("No more JACK ports available");
      mp_JackOutPorts.push_back(pJackOutPort);
    }
  }
  wxLogDebug("Created %d output ports", m_Channels);

  jack_set_latency_callback(mp_JackClient, &jackLatencyCallback, this);
  jack_set_process_callback(mp_JackClient, &jackProcessCallback, this);
  jack_on_shutdown(mp_JackClient, &jackShutdownCallback, this);

  m_GoBuffer.Resize(m_Channels, m_SamplesPerBuffer);
  // a JACK period, plus what is left of the last engine period
  m_Fifo.Resize(m_Channels, MAX_JACK_FRAMES + m_SamplesPerBuffer);
  m_NFifoFrames = 0;

  m_IsOpen = true;
}

void GOSoundJackPort::StartStream() {
  if (!mp_JackClient || !m_IsOpen)
    throw wxString::Format("Audio device %s not open", m_Name);
  m_IsStarted = true;
  if (jack_activate(mp_JackClient))
    throw wxString::Format("Cannot activate the JACK client");
  // PipeWire runs its graph at the quantum its clients ask for, so ask for
  // the configured buffer size. A JACK server keeps the buffer size it was
  // started with: that is the user's choice for every client, and m_Fifo
  // bridges it
  if (m_IsPipeWire && jack_get_buffer_size(mp_JackClient) != m_SamplesPerBuffer)
    jack_set_buffer_size(mp_JackClient, m_SamplesPerBuffer);
}

wxString GOSoundJackPort::getName() {
  return GOSoundPortFactory::getInstance().ComposeDeviceName(
    PORT_NAME, wxEmptyString, "Native Output");
}
#endif /* GO_USE_JACK */

void GOSoundJackPort::Close() {
#if defined(GO_USE_JACK)
  m_IsStarted = false;
  m_IsOpen = false;
  if (mp_JackClient) {
    jack_deactivate(mp_JackClient);
    wxLogDebug("Disconnecting from the jack server");
    jack_client_close(mp_JackClient);
    mp_JackClient = nullptr;
  }
  mp_JackOutPorts.clear();
#endif
}

static const wxString OLD_STYLE_NAME = wxT("Jack Output");

GOSoundPort *GOSoundJackPort::create(
  const GOPortsConfig &portsConfig,
  GOSoundCallbackConnector &callbackConnector,
  GODeviceNamePattern &pattern) {
  GOSoundPort *pPort = nullptr;
#if defined(GO_USE_JACK)
  const wxString devName = getName();

  if (
    portsConfig.IsEnabled(PORT_NAME)
    && (
      pattern.DoesMatch(devName)
      || pattern.DoesMatch(devName + GOPortFactory::c_NameDelim)
      || pattern.DoesMatch(OLD_STYLE_NAME))) {
    pattern.SetPhysicalName(devName);
    pPort = new GOSoundJackPort(callbackConnector, devName);
  }
#endif
  return pPort;
}

void GOSoundJackPort::addDevices(
  const GOPortsConfig &portsConfig, std::vector<GOSoundDevInfo> &result) {
#if defined(GO_USE_JACK)
  if (portsConfig.IsEnabled(PORT_NAME))
    result.emplace_back(
      PORT_NAME, wxEmptyString, DEVICE_NAME, MAX_CHANNELS_COUNT, false);
#endif
}
