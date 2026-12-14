/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

/*
 * The program settings. Unlike the wx settings dialog, which staged its
 * edits until OK, each change applies at once: the audio restarts when a
 * change needs it, and the answer says when the organ must be reloaded for
 * a change to take effect.
 *
 *   settings          -> {"values": {...}, "audio": {...}, "midi": {...}}
 *   setSettings       {"values": {key: value}} -> {"needReload": bool}
 *   audioDevices      -> {"devices": [...], "ports": [...]} (pauses audio)
 *   setAudio          {"groups", "devices", "ports"} (restarts audio)
 *   setOutputDevice   {"device": full name, "" for the default}
 *   midiDevices       -> {"inputs": [...], "outputs": [...], "ports": [...]}
 *   setMidiDevice     {"input": bool, "physical", "enabled", "shift",
 *                      "outputDevice", "logical", "regex"}
 *   setMidiPorts      {"ports": [...]}
 */

#include <functional>
#include <vector>

#include <wx/intl.h>

#include "config/GOAudioDeviceConfig.h"
#include "config/GOConfig.h"
#include "config/GOMidiDeviceConfig.h"
#include "config/GOPortsConfig.h"
#include "midi/GOMidiSystem.h"
#include "midi/ports/GOMidiPort.h"
#include "midi/ports/GOMidiPortFactory.h"
#include "sound/GOSoundDevInfo.h"
#include "sound/GOSoundSystem.h"
#include "sound/ports/GOSoundPortFactory.h"
#include "temperaments/GOTemperamentList.h"
#include "temperaments/GOTemperamentUser.h"

#include "GOBridge.h"

static wxString from_utf8(const std::string &str) {
  return wxString::FromUTF8(str.c_str());
}

static std::string to_utf8(const wxString &str) {
  return std::string(str.utf8_str());
}

namespace {

/* When a changed setting takes effect */
enum class Effect {
  NOW,    // read when used
  SOUND,  // when the audio (and the organ's sound engine) restarts
  RELOAD, // when the organ is reloaded
};

struct Entry {
  const char *key;
  Effect effect;
  std::function<json(GOConfig &)> get;
  std::function<void(GOConfig &, const json &)> set;
};

template <typename S>
Entry number(const char *key, Effect effect, S GOConfig::*pm) {
  return {
    key,
    effect,
    [pm](GOConfig &c) { return json((c.*pm)()); },
    [pm](GOConfig &c, const json &v) {
      (c.*pm)(v.get<decltype((c.*pm)())>());
    }};
}

template <typename S>
Entry string(const char *key, Effect effect, S GOConfig::*pm) {
  return {
    key,
    effect,
    [pm](GOConfig &c) { return json(to_utf8((c.*pm)())); },
    [pm](GOConfig &c, const json &v) {
      (c.*pm)(from_utf8(v.get<std::string>()));
    }};
}

static const char *const LOAD_TYPES[] = {"none", "last", "first"};
static const char *const MAPPINGS[]
  = {"pedalFirst", "pedalLast", "inputNumber"};

template <typename T, size_t N>
Entry enumeration(
  const char *key,
  Effect effect,
  GOSettingEnum<T> GOConfig::*pm,
  const char *const (&names)[N]) {
  return {
    key,
    effect,
    [pm, &names](GOConfig &c) {
      const unsigned v = (unsigned)(c.*pm)();

      return json(v < N ? names[v] : names[0]);
    },
    [pm, &names](GOConfig &c, const json &v) {
      const std::string name = v.get<std::string>();

      for (unsigned i = 0; i < N; i++)
        if (name == names[i])
          (c.*pm)((T)i);
    }};
}

const std::vector<Entry> &entries() {
  static const std::vector<Entry> list = {
    /* general */
    enumeration(
      "loadLastFile", Effect::NOW, &GOConfig::LoadLastFile, LOAD_TYPES),
    number("volume", Effect::NOW, &GOConfig::Volume),
    number("transpose", Effect::NOW, &GOConfig::Transpose),
    number("preset", Effect::RELOAD, &GOConfig::Preset),
    string("language", Effect::NOW, &GOConfig::LanguageCode),
    /* sound engine */
    number("sampleRate", Effect::SOUND, &GOConfig::SampleRate),
    number("samplesPerBuffer", Effect::SOUND, &GOConfig::SamplesPerBuffer),
    number("jackConnectOutputs", Effect::SOUND, &GOConfig::JackConnectOutputs),
    number("keepScreenAwake", Effect::NOW, &GOConfig::KeepScreenAwake),
    number("interpolation", Effect::SOUND, &GOConfig::m_InterpolationType),
    number("concurrency", Effect::SOUND, &GOConfig::Concurrency),
    number("releaseConcurrency", Effect::SOUND, &GOConfig::ReleaseConcurrency),
    number("polyphonyLimit", Effect::SOUND, &GOConfig::PolyphonyLimit),
    number("managePolyphony", Effect::SOUND, &GOConfig::ManagePolyphony),
    number("scaleRelease", Effect::SOUND, &GOConfig::ScaleRelease),
    number("randomizeSpeaking", Effect::SOUND, &GOConfig::RandomizeSpeaking),
    number("newBasMelBehaviour", Effect::RELOAD, &GOConfig::NewBasMelBehaviour),
    /* recording */
    number("waveFormat", Effect::SOUND, &GOConfig::WaveFormatBytesPerSample),
    number("recordDownmix", Effect::SOUND, &GOConfig::RecordDownmix),
    /* sample loading */
    number("loadConcurrency", Effect::RELOAD, &GOConfig::LoadConcurrency),
    number(
      "losslessCompression", Effect::RELOAD, &GOConfig::LosslessCompression),
    number("loadChannels", Effect::RELOAD, &GOConfig::LoadChannels),
    number("bitsPerSample", Effect::RELOAD, &GOConfig::BitsPerSample),
    number("loopLoad", Effect::RELOAD, &GOConfig::LoopLoad),
    number("attackLoad", Effect::RELOAD, &GOConfig::AttackLoad),
    number("releaseLoad", Effect::RELOAD, &GOConfig::ReleaseLoad),
    number("memoryLimit", Effect::RELOAD, &GOConfig::MemoryLimit),
    number("compressCache", Effect::NOW, &GOConfig::CompressCache),
    number("manageCache", Effect::NOW, &GOConfig::ManageCache),
    number("odfCheck", Effect::RELOAD, &GOConfig::ODFCheck),
    number("odfHw1Check", Effect::RELOAD, &GOConfig::ODFHw1Check),
    /* reverb */
    number("reverbEnabled", Effect::SOUND, &GOConfig::ReverbEnabled),
    number("reverbDirect", Effect::SOUND, &GOConfig::ReverbDirect),
    number("reverbChannel", Effect::SOUND, &GOConfig::ReverbChannel),
    number("reverbStartOffset", Effect::SOUND, &GOConfig::ReverbStartOffset),
    number("reverbLength", Effect::SOUND, &GOConfig::ReverbLen),
    number("reverbDelay", Effect::SOUND, &GOConfig::ReverbDelay),
    number("reverbGain", Effect::SOUND, &GOConfig::ReverbGain),
    string("reverbFile", Effect::SOUND, &GOConfig::ReverbFile),
    /* metronome */
    number("metronomeBpm", Effect::RELOAD, &GOConfig::MetronomeBPM),
    number("metronomeMeasure", Effect::RELOAD, &GOConfig::MetronomeMeasure),
    number("metronomeSound", Effect::RELOAD, &GOConfig::m_MetromomeSound),
    string(
      "metronomeFirstBeat", Effect::RELOAD, &GOConfig::m_MetronomeFirstBeat),
    string("metronomeBeat", Effect::RELOAD, &GOConfig::m_MetronomeBeat),
    /* MIDI */
    number("midiAutoAdd", Effect::NOW, &GOConfig::IsToAutoAddMidi),
    number("midiCheckOnStart", Effect::NOW, &GOConfig::IsToCheckMidiOnStart),
    string(
      "midiRecorderOutput", Effect::SOUND, &GOConfig::MidiRecorderOutputDevice),
    number(
      "askMidiChannelMapping",
      Effect::NOW,
      &GOConfig::IsToAskMidiPlayerChannelMapping),
    enumeration(
      "midiMappingWithInputNumber",
      Effect::NOW,
      &GOConfig::MidiPlayerChannelMappingWithInputNumber,
      MAPPINGS),
    enumeration(
      "midiMappingWithoutInputNumber",
      Effect::NOW,
      &GOConfig::MidiPlayerChannelMappingWithoutInputNumber,
      MAPPINGS),
    /* paths */
    string("organPath", Effect::NOW, &GOConfig::OrganPath),
    string("organPackagePath", Effect::NOW, &GOConfig::OrganPackagePath),
    string("organCachePath", Effect::RELOAD, &GOConfig::OrganCachePath),
    string("organSettingsPath", Effect::RELOAD, &GOConfig::OrganSettingsPath),
    string("combinationsPath", Effect::NOW, &GOConfig::OrganCombinationsPath),
    string("exportImportPath", Effect::NOW, &GOConfig::ExportImportPath),
    string("audioRecorderPath", Effect::NOW, &GOConfig::AudioRecorderPath),
    string("midiRecorderPath", Effect::NOW, &GOConfig::MidiRecorderPath),
    string("midiPlayerPath", Effect::NOW, &GOConfig::MidiPlayerPath),
  };
  return list;
}

json ports_json(const GOPortFactory &factory, const GOPortsConfig &config) {
  json ports = json::array();

  for (const wxString &port : factory.GetPortNames()) {
    json apis = json::array();

    for (const wxString &api : factory.GetPortApiNames(port))
      apis.push_back(
        {{"api", to_utf8(api)},
         {"enabled", config.IsConfigEnabled(port, api)}});
    ports.push_back(
      {{"port", to_utf8(port)},
       {"enabled", config.IsConfigEnabled(port)},
       {"apis", apis}});
  }
  return ports;
}

GOPortsConfig ports_from_json(const json &ports) {
  GOPortsConfig config;

  for (const json &port : ports) {
    const wxString portName = from_utf8(port.value("port", std::string()));

    config.SetConfigEnabled(portName, port.value("enabled", true));
    for (const json &api : port.value("apis", json::array()))
      config.SetConfigEnabled(
        portName,
        from_utf8(api.value("api", std::string())),
        api.value("enabled", true));
  }
  return config;
}

json audio_json(GOConfig &config) {
  json groups = json::array();
  json devices = json::array();

  for (const wxString &group : config.GetAudioGroups())
    groups.push_back(to_utf8(group));
  for (const GOAudioDeviceConfig &device : config.GetAudioDeviceConfig()) {
    json channels = json::array();

    for (const auto &outputs : device.GetChannelOututs()) {
      json channel = json::array();

      for (const auto &output : outputs)
        channel.push_back(
          {{"group", to_utf8(output.GetName())},
           {"left", output.GetLeft()},
           {"right", output.GetRight()}});
      channels.push_back(channel);
    }
    devices.push_back(
      {{"name", to_utf8(device.GetLogicalName())},
       {"regex", to_utf8(device.GetRegEx())},
       {"port", to_utf8(device.GetPortName())},
       {"api", to_utf8(device.GetApiName())},
       {"latency", device.GetDesiredLatency()},
       {"channels", channels}});
  }
  return {
    {"groups", groups},
    {"devices", devices},
    {"ports",
     ports_json(
       GOSoundPortFactory::getInstance(), config.GetSoundPortsConfig())},
  };
}

GOAudioDeviceConfig audio_device_from_json(const json &device) {
  GOAudioDeviceNode node;
  const json channels = device.value("channels", json::array());

  node.SetLogicalName(from_utf8(device.value("name", std::string())));
  node.SetRegEx(from_utf8(device.value("regex", std::string())));
  node.SetPortName(from_utf8(device.value("port", std::string())));
  node.SetApiName(from_utf8(device.value("api", std::string())));
  node.SetDesiredLatenct(device.value("latency", 50u));

  GOAudioDeviceConfig result(node, (uint8_t)channels.size());

  for (unsigned n = channels.size(), channelI = 0; channelI < n; channelI++)
    for (const json &output : channels[channelI]) {
      const wxString group = from_utf8(output.value("group", std::string()));

      result.SetOutputVolume(
        channelI, group, true, output.value("left", -121.0f));
      result.SetOutputVolume(
        channelI, group, false, output.value("right", -121.0f));
    }
  return result;
}

json device_info_json(const GOSoundDevInfo &info) {
  return {
    {"name", to_utf8(info.GetFullName())},
    {"device", to_utf8(info.GetName())},
    {"port", to_utf8(info.GetPortName())},
    {"api", to_utf8(info.GetApiName())},
    {"channels", info.GetChannels()},
    {"isDefault", info.IsDefault()},
    {"logicalName", to_utf8(info.GetDefaultLogicalName())},
    {"regex", to_utf8(info.GetDefaultNameRegex())},
  };
}

/* Restarts audio, MIDI and the organ with the saved configuration. */
void restart_sound(GOBridge &bridge) {
  bridge.EnsureSoundMidiClosed();
  bridge.GetConfig().Flush();
  bridge.EnsureSoundMidiOpen();
  bridge.EnsureOrganStartedIfReady();
}

/*
 * The MIDI devices as the settings show them: each physical port (of the
 * enabled MIDI APIs) matched to its configuration, as
 * GOSettingsMidiDeviceList::RefreshDevices did, then the configured devices
 * that aren't connected.
 */
json midi_devices_json(
  const ptr_vector<GOMidiPort> &ports,
  GOMidiDeviceConfigList &list,
  const GOPortsConfig &portsConfig,
  bool isInput) {
  json devices = json::array();
  std::vector<const GOMidiDeviceConfig *> listed;

  for (GOMidiPort *pPort : ports)
    if (
      pPort->IsToUse()
      && portsConfig.IsEnabled(pPort->GetPortName(), pPort->GetApiName())) {
      GOMidiDeviceConfig *pConf = list.FindByPhysicalName(
        pPort->GetName(), pPort->GetPortName(), pPort->GetApiName());
      json device = {
        {"physical", to_utf8(pPort->GetName())},
        {"port", to_utf8(pPort->GetPortName())},
        {"api", to_utf8(pPort->GetApiName())},
        {"connected", true},
        {"active", pPort->IsActive()},
      };

      if (pConf) {
        listed.push_back(pConf);
        device["logical"] = to_utf8(pConf->GetLogicalName());
        device["regex"] = to_utf8(pConf->GetRegEx());
        device["enabled"] = pConf->m_IsEnabled;
        device["configured"] = true;
        if (isInput) {
          device["shift"] = pConf->m_ChannelShift;
          device["outputDevice"] = to_utf8(pConf->m_OutputDeviceName);
        }
      } else {
        device["logical"] = to_utf8(pPort->GetDefaultLogicalName());
        device["regex"] = to_utf8(pPort->GetDefaultRegEx());
        device["enabled"] = false;
        device["configured"] = false;
        if (isInput) {
          device["shift"] = 0;
          device["outputDevice"] = "";
        }
      }
      devices.push_back(device);
    }
  for (const GOMidiDeviceConfig *pConf : list)
    if (std::find(listed.begin(), listed.end(), pConf) == listed.end()) {
      json device = {
        {"physical", to_utf8(pConf->GetPhysicalName())},
        {"logical", to_utf8(pConf->GetLogicalName())},
        {"regex", to_utf8(pConf->GetRegEx())},
        {"port", to_utf8(pConf->GetPortName())},
        {"api", to_utf8(pConf->GetApiName())},
        {"enabled", pConf->m_IsEnabled},
        {"configured", true},
        {"connected", false},
        {"active", false},
      };

      if (isInput) {
        device["shift"] = pConf->m_ChannelShift;
        device["outputDevice"] = to_utf8(pConf->m_OutputDeviceName);
      }
      devices.push_back(device);
    }
  return devices;
}

json user_temperaments_json(GOConfig &config) {
  json list = json::array();

  for (GOTemperamentUser *pT : config.GetTemperaments().GetUserTemperaments()) {
    json offsets = json::array();

    for (unsigned note = 0; note < 12; note++)
      offsets.push_back(pT->GetNoteOffset(note));
    list.push_back(
      {{"name", to_utf8(pT->GetName())},
       {"title", to_utf8(pT->GetTitle())},
       {"group", to_utf8(pT->GetGroupTitle())},
       {"offsets", offsets}});
  }
  return list;
}

} // namespace

json go_bridge_settings_command(
  GOBridge &bridge, const std::string &cmd, const json &request, bool &found) {
  GOConfig &config = bridge.GetConfig();
  json answer = {{"ok", true}};

  found = true;
  if (cmd == "settings") {
    json values;

    for (const Entry &e : entries())
      values[e.key] = e.get(config);
    answer = {
      {"values", values},
      {"audio", audio_json(config)},
      {"userTemperaments", user_temperaments_json(config)},
      {"cpus", wxThread::GetCPUCount()},
    };
  } else if (cmd == "setSettings") {
    bool isSound = false;
    bool isReload = false;
    const json values = request.value("values", json::object());

    for (const Entry &e : entries())
      if (values.contains(e.key)) {
        const json before = e.get(config);

        e.set(config, values[e.key]);
        if (e.get(config) != before) {
          isSound |= e.effect == Effect::SOUND;
          isReload |= e.effect == Effect::RELOAD;
        }
      }
    if (values.contains("organPath") || values.contains("organPackagePath"))
      bridge.RegisterOrganPackages();
    if (isSound)
      restart_sound(bridge);
    else
      config.Flush();
    bridge.MarkStateDirty();
    answer = {{"needReload", isReload && bridge.GetController() != nullptr}};
  } else if (cmd == "audioDevices") {
    // Probing the devices needs them closed (GOSoundSystem::GetAudioDevices)
    std::vector<GOSoundDevInfo> list
      = bridge.GetSoundSystem().GetAudioDevices(config.GetSoundPortsConfig());
    json devices = json::array();

    for (const GOSoundDevInfo &info : list)
      if (info.IsValid())
        devices.push_back(device_info_json(info));
    bridge.EnsureSoundMidiOpen();
    bridge.EnsureOrganStartedIfReady();
    answer = {{"devices", devices}};
  } else if (cmd == "setAudio") {
    if (request.contains("groups")) {
      std::vector<wxString> groups;

      for (const json &g : request["groups"])
        groups.push_back(from_utf8(g.get<std::string>()));
      config.SetAudioGroups(groups);
    }
    if (request.contains("devices")) {
      std::vector<GOAudioDeviceConfig> devices;

      for (const json &d : request["devices"])
        devices.push_back(audio_device_from_json(d));
      config.SetAudioDeviceConfig(devices);
    }
    if (request.contains("ports"))
      config.SetSoundPortsConfig(ports_from_json(request["ports"]));
    restart_sound(bridge);
    answer = audio_json(config);
  } else if (cmd == "setOutputDevice") {
    // Points the first audio device at another device, keeping its channel
    // routing (adding stereo channels when there are none), as "Change" in the
    // wx audio settings did. An empty name means the system default.
    const wxString name = from_utf8(request.value("device", std::string()));
    std::vector<GOAudioDeviceConfig> &devices = config.GetAudioDeviceConfig();

    if (devices.empty())
      devices.push_back(GOAudioDeviceConfig(config.GetAudioGroups()));

    GOAudioDeviceConfig &device = devices[0];

    if (name.IsEmpty()) {
      device.SetLogicalName(wxEmptyString);
      device.SetRegEx(wxEmptyString);
      device.SetPortName(wxEmptyString);
      device.SetApiName(wxEmptyString);
    } else {
      const json info = request.value("info", json::object());

      device.SetLogicalName(from_utf8(
        info.value("logicalName", request.value("device", std::string()))));
      device.SetRegEx(from_utf8(info.value("regex", std::string())));
      device.SetPortName(from_utf8(info.value("port", std::string())));
      device.SetApiName(from_utf8(info.value("api", std::string())));
      device.SetPhysicalName(name);
    }
    if (request.contains("latency"))
      device.SetDesiredLatenct(request["latency"].get<unsigned>());
    // the device's own format, as a JACK server dictates it
    if (request.contains("sampleRate"))
      config.SampleRate(request["sampleRate"].get<unsigned>());
    if (request.contains("samplesPerBuffer"))
      config.SamplesPerBuffer(request["samplesPerBuffer"].get<unsigned>());
    restart_sound(bridge);
    answer = audio_json(config);
  } else if (cmd == "midiDevices") {
    GOMidiSystem &midi = bridge.GetMidiSystem();
    const GOPortsConfig &ports = config.GetMidiPortsConfig();

    midi.UpdateDevices(ports);
    answer = {
      {"inputs",
       midi_devices_json(midi.GetInDevices(), config.m_MidiIn, ports, true)},
      {"outputs",
       midi_devices_json(midi.GetOutDevices(), config.m_MidiOut, ports, false)},
      {"ports", ports_json(GOMidiPortFactory::getInstance(), ports)},
    };
  } else if (cmd == "setMidiDevice") {
    const bool isInput = request.value("input", true);
    GOMidiDeviceConfigList &list = isInput ? config.m_MidiIn : config.m_MidiOut;
    const wxString physical
      = from_utf8(request.value("physical", std::string()));
    const wxString port = from_utf8(request.value("port", std::string()));
    const wxString api = from_utf8(request.value("api", std::string()));
    GOMidiDeviceConfig *pConf = list.FindByPhysicalName(physical, port, api);

    if (!pConf)
      pConf = list.FindByLogicalName(
        from_utf8(request.value("logical", to_utf8(physical))));
    if (!pConf)
      pConf = list.Append(
        from_utf8(request.value("logical", to_utf8(physical))),
        from_utf8(request.value("regex", std::string())),
        port,
        api,
        request.value("enabled", true),
        physical);
    if (request.contains("enabled"))
      pConf->m_IsEnabled = request["enabled"].get<bool>();
    if (request.contains("regex"))
      pConf->SetRegEx(from_utf8(request["regex"].get<std::string>()));
    if (request.contains("logical"))
      pConf->SetLogicalName(from_utf8(request["logical"].get<std::string>()));
    if (isInput && request.contains("shift"))
      pConf->m_ChannelShift = std::clamp(request["shift"].get<int>(), 0, 15);
    if (isInput && request.contains("outputDevice")) {
      pConf->m_OutputDeviceName
        = from_utf8(request["outputDevice"].get<std::string>());
      pConf->p_OutputDevice
        = config.m_MidiOut.FindByLogicalName(pConf->m_OutputDeviceName);
    }
    restart_sound(bridge);
  } else if (cmd == "forgetMidiDevice") {
    const bool isInput = request.value("input", true);
    GOMidiDeviceConfigList &list = isInput ? config.m_MidiIn : config.m_MidiOut;
    const wxString logical = from_utf8(request.value("logical", std::string()));

    list.RemoveByLogicalNameOutOf(logical, GOMidiDeviceConfig::RefVector());
    restart_sound(bridge);
  } else if (cmd == "setMidiPorts") {
    config.SetMidiPortsConfig(
      ports_from_json(request.value("ports", json::array())));
    restart_sound(bridge);
  } else
    found = false;
  return answer;
}
