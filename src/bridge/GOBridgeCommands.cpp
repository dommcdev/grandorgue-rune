/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

/*
 * The interface's requests. Each command is {"cmd": name, ...arguments} and
 * answers a JSON object; failures answer {"error": message}. They run on the
 * engine thread (GOBridge::Dispatch).
 */

#include <functional>
#include <unordered_map>

#include <wx/filename.h>
#include <wx/intl.h>

#include "archive/GOArchiveManager.h"
#include "combinations/GOSetter.h"
#include "config/GOConfig.h"
#include "control/GOLabelControl.h"
#include "gui/GOGuiOrgan.h"
#include "gui/panels/GOGUIControl.h"
#include "gui/panels/GOGUIPanel.h"
#include "midi/GOMidiSystem.h"
#include "midi/elements/GOMidiReceiver.h"
#include "midi/ports/GOMidiPort.h"
#include "sound/GOSoundSystem.h"
#include "sound/ports/GOSoundJackServerInfo.h"
#include "temperaments/GOTemperament.h"
#include "temperaments/GOTemperamentList.h"

#include "GOBridge.h"
#include "GOMemoryPool.h"
#include "GOOrgan.h"
#include "GOOrganController.h"
#include "config/GORegisteredOrgan.h"
#include "go_path.h"

static wxString from_utf8(const std::string &str) {
  return wxString::FromUTF8(str.c_str());
}

static std::string to_utf8(const wxString &str) {
  return std::string(str.utf8_str());
}

static wxString str_arg(const json &request, const char *name) {
  return from_utf8(request.value(name, std::string()));
}

/* Implemented in GOBridgePanels.cpp, GOBridgeSettings.cpp, GOBridgeMidi.cpp */
json go_panel_json(GOGUIPanel &panel, unsigned panelI);
json go_bridge_settings_command(
  GOBridge &bridge, const std::string &cmd, const json &request, bool &found);
json go_bridge_midi_command(
  GOBridge &bridge, const std::string &cmd, const json &request, bool &found);
json go_bridge_stops_command(
  GOBridge &bridge, const std::string &cmd, const json &request, bool &found);

json GOBridge::BuildState() {
  GOConfig &config = *mo_config;
  json state;

  const std::vector<GOAudioDeviceConfig> &audioDevices
    = config.GetAudioDeviceConfig();
  json activeInputs = json::array();

  for (const GOMidiPort *pPort : mo_MidiSystem->GetInDevices())
    if (pPort->IsActive())
      activeInputs.push_back(to_utf8(pPort->GetName()));
  state["sound"] = {
    {"open", mo_SoundSystem->IsOpen()},
    {"error", to_utf8(m_SoundError)},
    {"device",
     audioDevices.empty() ? std::string()
                          : to_utf8(audioDevices[0].GetLogicalName())},
    {"sampleRate", config.SampleRate()},
    {"samplesPerBuffer", config.SamplesPerBuffer()},
    {"latencyMs", mo_SoundSystem->GetActualLatency()},
    {"channels", config.GetTotalAudioChannels()},
  };
  state["midi"] = {
    {"hasActiveInput", !activeInputs.empty()},
    {"activeInputs", activeInputs},
    {"monitor", m_IsMidiMonitor},
  };
  state["transpose"] = config.Transpose();
  state["polyphonyLimit"] = config.PolyphonyLimit();
  state["startupReasons"] = m_StartupReasons;
  state["firstRun"] = !config.IsConfigFileFound();
  state["busy"] = m_IsBusy.load();

  if (p_controller) {
    GOOrganController &organ = *p_controller;
    GOSetter *pSetter = organ.GetSetter();
    json panels = json::array();

    for (unsigned n = mo_organ->GetPanelCount(), i = 0; i < n; i++) {
      GOGUIPanel *pPanel = mo_organ->GetPanel(i);

      panels.push_back(
        {{"name", to_utf8(pPanel->GetName())},
         {"group", to_utf8(pPanel->GetGroupName())},
         {"width", pPanel->GetWidth()},
         {"height", pPanel->GetHeight()},
         {"open", pPanel->InitialOpenWindow()},
         {"keyboard", pPanel->IsKeyboardInputUsed()}});
    }
    state["organ"] = {
      {"name", to_utf8(organ.GetOrganName())},
      {"path", to_utf8(organ.GetODFFilename())},
      {"modified", organ.IsOrganModified()},
      {"started", organ.IsOrganStarted()},
      {"cacheable", organ.IsCacheable()},
      {"cachePresent", organ.CachePresent()},
      {"customized", organ.IsCustomized()},
      {"volume", organ.GetGain()},
      {"releaseTail", organ.GetReleaseTail()},
      {"temperament", to_utf8(organ.GetTemperament())},
      {"temperamentTitle", to_utf8(organ.GetTemperamentLabel()->GetContent())},
      {"pitch", to_utf8(organ.GetPitchLabel()->GetContent())},
      {"setterPosition", pSetter ? (int)pSetter->GetPosition() : 0},
      {"setterActive", pSetter ? pSetter->GetState().isSetActive : false},
      {"panels", panels},
    };
  } else
    state["organ"] = nullptr;
  return state;
}

static json organ_json(GOConfig &config, const GOOrgan &organ, int index) {
  const GORegisteredOrgan *pRegistered
    = dynamic_cast<const GORegisteredOrgan *>(&organ);
  json result = {
    {"index", index},
    {"name", to_utf8(organ.GetChurchName())},
    {"title", to_utf8(organ.GetUITitle())},
    {"builder", to_utf8(organ.GetOrganBuilder())},
    {"recording", to_utf8(organ.GetRecordingDetail())},
    {"odf", to_utf8(organ.GetODFPath())},
    {"path", to_utf8(organ.GetPath())},
    {"archive", to_utf8(organ.GetArchivePath())},
    {"archiveId", to_utf8(organ.GetArchiveID())},
    {"lastUse", organ.GetLastUse()},
    {"usable", organ.IsUsable(config)},
    {"hash", to_utf8(organ.GetOrganHash())},
  };

  result["midi"] = pRegistered
    && const_cast<GORegisteredOrgan *>(pRegistered)
         ->GetMIDIReceiver()
         .GetEventCount()
      > 0;
  return result;
}

/* The organ a request names: {"index": n} in the library, or {"path": odf} */
static std::optional<GOOrgan> requested_organ(
  GOConfig &config, const json &request) {
  std::optional<GOOrgan> organ;

  if (request.contains("index")) {
    const int index = request["index"].get<int>();
    auto &list = config.GetOrganList();

    if (index >= 0 && (unsigned)index < list.size())
      organ.emplace(*list[index]);
  } else if (request.contains("path"))
    organ.emplace(str_arg(request, "path"));
  return organ;
}

json GOBridge::Dispatch(const json &request) {
  using Handler = std::function<json(const json &)>;
  GOConfig &config = *mo_config;
  GOOrganController *pOrgan = p_controller;
  const std::string cmd = request.value("cmd", std::string());
  static const json OK = {{"ok", true}};
  json noOrgan = {{"error", "no organ is loaded"}};

  const std::unordered_map<std::string, Handler> handlers = {
    {"state", [&](const json &) { return BuildState(); }},

    /* --- the organ library --- */
    {"organs",
     [&](const json &) {
       json list = json::array();
       auto &organs = config.GetOrganList();

       for (unsigned n = organs.size(), i = 0; i < n; i++)
         list.push_back(organ_json(config, *organs[i], i));
       return json{{"organs", list}};
     }},
    {"loadOrgan",
     [&](const json &r) {
       std::optional<GOOrgan> organ = requested_organ(config, r);

       if (organ)
         LoadOrgan(*organ, str_arg(r, "cmb"));
       return organ ? OK : json{{"error", "unknown organ"}};
     }},
    {"openFile",
     [&](const json &r) {
       LoadFile(str_arg(r, "path"));
       return OK;
     }},
    {"loadInitial",
     [&](const json &) {
       // As GOAppWindow::Init, once the interface is ready for it
       std::optional<GOOrgan> organ;

       switch (config.LoadLastFile()) {
       case GOInitialLoadType::LOAD_LAST_USED: {
         std::vector<const GOOrgan *> lru = config.GetLRUOrganList();

         if (!lru.empty())
           organ.emplace(*lru[0]);
       } break;
       case GOInitialLoadType::LOAD_FIRST:
         if (config.GetOrganList().size())
           organ.emplace(*config.GetOrganList()[0]);
         break;
       case GOInitialLoadType::LOAD_NONE:
         break;
       }
       if (organ && organ->IsUsable(config))
         LoadOrgan(*organ);
       return json{{"loading", organ.has_value()}};
     }},
    {"moveOrgan",
     [&](const json &r) {
       // reorders the library (favourites order)
       auto &organs = config.GetOrganList();
       const int from = r.value("from", -1);
       const int to = r.value("to", -1);
       const int n = organs.size();

       if (from >= 0 && from < n && to >= 0 && to < n && from != to) {
         GOOrgan *pOrgan = organs[from];

         organs[from] = nullptr;
         organs.erase(from);
         organs.insert(to, pOrgan);
         config.Flush();
       }
       return OK;
     }},
    {"removeOrgan",
     [&](const json &r) {
       auto &organs = config.GetOrganList();
       const int index = r.value("index", -1);

       if (index >= 0 && (unsigned)index < organs.size()) {
         organs.erase(index);
         config.Flush();
       }
       return OK;
     }},
    {"installPackage",
     [&](const json &r) {
       GOArchiveManager manager(config, config.OrganCachePath());
       const wxString error = manager.InstallPackage(str_arg(r, "path"));

       if (error.IsEmpty())
         config.Flush();
       return error.IsEmpty() ? OK : json{{"error", to_utf8(error)}};
     }},

    /* --- the loaded organ --- */
    {"closeOrgan",
     [&](const json &r) {
       if (pOrgan && r.value("save", false))
         pOrgan->Save();
       CloseOrgan();
       return OK;
     }},
    {"saveOrgan",
     [&](const json &) {
       return !pOrgan ? noOrgan
         : pOrgan->Save()
         ? OK
         : json{{"error", to_utf8(_("Failed to save the organ settings"))}};
     }},
    {"reloadOrgan",
     [&](const json &r) {
       if (pOrgan) {
         const GOOrgan organ = pOrgan->GetOrganInfo();

         if (r.value("save", false))
           pOrgan->Save();
         LoadOrgan(organ);
       }
       return pOrgan ? OK : noOrgan;
     }},
    {"resetOrgan",
     [&](const json &) {
       // "Reset to defaults": forget the saved settings and reload
       if (pOrgan) {
         const GOOrgan organ = pOrgan->GetOrganInfo();

         pOrgan->DeleteSettings();
         LoadOrgan(organ);
       }
       return pOrgan ? OK : noOrgan;
     }},
    {"updateCache",
     [&](const json &) {
       return !pOrgan ? noOrgan
         : UpdateCache()
         ? OK
         : json{{"error", to_utf8(_("Creating the cache failed"))}};
     }},
    {"deleteCache",
     [&](const json &) {
       if (pOrgan)
         pOrgan->DeleteCache();
       MarkStateDirty();
       return pOrgan ? OK : noOrgan;
     }},
    {"properties",
     [&](const json &) {
       if (!pOrgan)
         return noOrgan;

       GOMemoryPool &pool = pOrgan->GetMemoryPool();

       return json{
         {"name", to_utf8(pOrgan->GetOrganName())},
         {"address", to_utf8(pOrgan->GetChurchAddress())},
         {"builder", to_utf8(pOrgan->GetOrganBuilder())},
         {"buildDate", to_utf8(pOrgan->GetOrganBuildDate())},
         {"recording", to_utf8(pOrgan->GetRecordingDetails())},
         {"comments", to_utf8(pOrgan->GetOrganComments())},
         {"infoFile", to_utf8(pOrgan->GetInfoFilename())},
         {"odf", to_utf8(pOrgan->GetODFFilename())},
         {"pathInfo", to_utf8(pOrgan->GetOrganPathInfo())},
         {"settingsFile", to_utf8(pOrgan->GetSettingFilename())},
         {"cacheFile", to_utf8(pOrgan->GetCacheFilename())},
         {"memoryAllocated", (double)pool.GetAllocSize()},
         {"memoryMapped", (double)pool.GetMappedSize()},
         {"memoryPool", (double)pool.GetPoolSize()},
         {"memoryLimit", (double)pool.GetMemoryLimit()},
       };
     }},
    {"importCombinations",
     [&](const json &r) {
       if (pOrgan)
         pOrgan->LoadCombination(str_arg(r, "path"));
       return pOrgan ? OK : noOrgan;
     }},
    {"exportCombinations",
     [&](const json &r) {
       if (!pOrgan)
         return noOrgan;

       wxString path = str_arg(r, "path");

       if (wxFileName(path).GetExt().IsEmpty())
         path += wxT(".yaml");

       const wxString error = pOrgan->ExportCombination(path);

       return error.IsEmpty() ? json{{"path", to_utf8(path)}}
                              : json{{"error", to_utf8(error)}};
     }},
    {"importSettings",
     [&](const json &r) {
       if (pOrgan)
         LoadOrgan(pOrgan->GetOrganInfo(), str_arg(r, "path"));
       return pOrgan ? OK : noOrgan;
     }},
    {"exportSettings",
     [&](const json &r) {
       if (!pOrgan)
         return noOrgan;

       wxString path = str_arg(r, "path");

       if (wxFileName(path).GetExt().IsEmpty())
         path += wxT(".cmb");
       return pOrgan->Save(path)
         ? json{{"path", to_utf8(path)}}
         : json{{"error", to_utf8(_("Failed to export the settings"))}};
     }},
    {"combinationsDir",
     [&](const json &) {
       return json{
         {"combinations",
          to_utf8(pOrgan ? pOrgan->GetCombinationsDir() : wxString())},
         {"settings", to_utf8(config.ExportImportPath())},
         {"organs", to_utf8(config.OrganPath())},
         {"midiPlayer", to_utf8(config.MidiPlayerPath())},
         {"packages", to_utf8(config.OrganPackagePath())},
       };
     }},
    {"loadMidiFile",
     [&](const json &r) {
       if (pOrgan) {
         const std::string mapping = r.value("mapping", std::string());

         pOrgan->LoadMIDIFile(
           str_arg(r, "path"),
           [&mapping](bool isInputNumberUsable, auto defaultMapping)
             -> std::optional<GOConfig::MidiFileChannelMapping> {
             std::optional<GOConfig::MidiFileChannelMapping> result
               = defaultMapping;

             if (mapping == "pedalFirst")
               result = GOConfig::MIDI_PLAY_CHANNELS_PEDAL_FIRST;
             else if (mapping == "pedalLast")
               result = GOConfig::MIDI_PLAY_CHANNELS_PEDAL_LAST;
             else if (mapping == "inputNumber" && isInputNumberUsable)
               result = GOConfig::MIDI_PLAY_CHANNELS_USE_INPUT_NUMBER;
             return result;
           });
       }
       return pOrgan ? OK : noOrgan;
     }},

    /* --- what the toolbar sets --- */
    {"setVolume",
     [&](const json &r) {
       if (pOrgan)
         pOrgan->SetGain(r.value("value", -15));
       MarkStateDirty();
       return pOrgan ? OK : noOrgan;
     }},
    {"setTranspose",
     [&](const json &r) {
       const int value = std::clamp(r.value("value", 0), -11, 11);

       config.Transpose(value);
       if (pOrgan)
         pOrgan->GetSetter()->SetTranspose(value);
       MarkStateDirty();
       return OK;
     }},
    {"setPolyphony",
     [&](const json &r) {
       const unsigned value = std::clamp(r.value("value", 2048), 1, 100000);

       config.PolyphonyLimit(value);
       if (pOrgan)
         pOrgan->SetHardPolyphony(value);
       MarkStateDirty();
       return OK;
     }},
    {"setReleaseTail",
     [&](const json &r) {
       if (pOrgan)
         pOrgan->SetReleaseTail(std::clamp(r.value("value", 0), 0, 3000));
       MarkStateDirty();
       return pOrgan ? OK : noOrgan;
     }},
    {"temperaments",
     [&](const json &) {
       GOTemperamentList &list = config.GetTemperaments();
       json result = json::array();

       for (unsigned n = list.GetTemperamentCount(), i = 0; i < n; i++) {
         const GOTemperament &t = list.GetTemperament(i);

         result.push_back(
           {{"name", to_utf8(t.GetName())},
            {"title", to_utf8(t.GetTitle())},
            {"group", to_utf8(t.GetGroupTitle())}});
       }
       return json{{"temperaments", result}};
     }},
    {"setTemperament",
     [&](const json &r) {
       if (pOrgan)
         pOrgan->SetTemperament(str_arg(r, "name"));
       MarkStateDirty();
       return pOrgan ? OK : noOrgan;
     }},
    {"setSetterActive",
     [&](const json &r) {
       if (pOrgan)
         pOrgan->GetSetter()->SetterActive(r.value("value", false));
       MarkStateDirty();
       return pOrgan ? OK : noOrgan;
     }},
    {"toggleSetter",
     [&](const json &) {
       if (pOrgan)
         pOrgan->GetSetter()->ToggleSetter();
       MarkStateDirty();
       return pOrgan ? OK : noOrgan;
     }},
    {"setSetterPosition",
     [&](const json &r) {
       if (pOrgan)
         pOrgan->GetSetter()->SetPosition(r.value("value", 0));
       MarkStateDirty();
       return pOrgan ? OK : noOrgan;
     }},
    {"panic",
     [&](const json &) {
       Panic();
       return OK;
     }},
    {"allNotesOff",
     [&](const json &) {
       if (pOrgan)
         pOrgan->AllNotesOff();
       return OK;
     }},
    {"soundState",
     [&](const json &) {
       return json{{"text", to_utf8(mo_SoundSystem->getState())}};
     }},
    {"midiMonitor",
     [&](const json &r) {
       m_IsMidiMonitor = r.value("value", !m_IsMidiMonitor);
       MarkStateDirty();
       return OK;
     }},
    {"midiActivity", [&](const json &) { return GetMidiActivity(); }},
    {"jackServer",
     [&](const json &) {
       const GOSoundJackServerInfo info = GOSoundJackServerInfo::query();

       return json{
         {"available", info.isAvailable},
         {"pipeWire", info.isPipeWire},
         {"sampleRate", info.sampleRate},
         {"samplesPerBuffer", info.samplesPerBuffer},
         {"environmentLatency", info.environmentLatency}};
     }},

    /* --- the panels --- */
    {"panel",
     [&](const json &r) {
       const unsigned panelI = r.value("panel", 0u);

       return panelI < (mo_organ ? mo_organ->GetPanelCount() : 0)
         ? go_panel_json(*mo_organ->GetPanel(panelI), panelI)
         : json{{"error", "unknown panel"}};
     }},
    {"panelMouse",
     [&](const json &r) {
       // As GOGUIPanelWidget: a press (or a drag onto another control)
       // presses; a release ends the drag. A right press asks for the MIDI
       // settings of the control under it.
       const unsigned panelI = r.value("panel", 0u);
       json result = OK;

       if (mo_organ && panelI < mo_organ->GetPanelCount()) {
         GOGUIPanel &panel = *mo_organ->GetPanel(panelI);
         const std::string action = r.value("action", std::string("down"));
         const bool isRight = r.value("right", false);
         const int x = r.value("x", 0);
         const int y = r.value("y", 0);

         if (action == "up")
           panel.HandleMouseRelease(isRight);
         else {
           if (action == "down" && !isRight)
             panel.HandleMouseRelease(false);
           panel.HandleMousePress(x, y, isRight);
         }

         GOMidiObject *pObject = panel.TakeMidiConfigRequest();

         if (pObject)
           result = {
             {"midiObject", FindMidiObject(pObject)},
             {"name", to_utf8(pObject->GetName())},
           };
       }
       return result;
     }},
    {"panelWheel",
     [&](const json &r) {
       const unsigned panelI = r.value("panel", 0u);

       if (mo_organ && panelI < mo_organ->GetPanelCount())
         mo_organ->GetPanel(panelI)->HandleMouseScroll(
           r.value("x", 0), r.value("y", 0), r.value("amount", 0));
       return OK;
     }},
    {"panelKey",
     [&](const json &r) {
       // key: a Windows virtual key code (GOKeyConvert); 259/260 are the
       // shift-up/down signals that drive the Set button
       if (mo_organ && mo_organ->GetPanelCount())
         mo_organ->GetPanel(0)->HandleKey(r.value("key", 0));
       return OK;
     }},
    {"setOpenPanels",
     [&](const json &r) {
       std::vector<bool> open;

       for (const json &v : r.value("open", json::array()))
         open.push_back(v.get<bool>());
       if (mo_organ)
         mo_organ->SetOpenPanels(open);
       return OK;
     }},

    {"finishRename",
     [&](const json &r) {
       // the user's answer to a renameFile event: keep, rename or delete
       const wxString file = str_arg(r, "file");
       const wxString target = str_arg(r, "target");

       if (r.value("delete", false))
         wxRemoveFile(file);
       else if (!target.IsEmpty() && target != file)
         go_rename_file(file, target);
       go_sync_directory(wxFileName(file).GetPath());
       return OK;
     }},
  };

  json answer;
  auto it = handlers.find(cmd);

  try {
    if (it != handlers.end())
      answer = it->second(request);
    else {
      bool isFound = false;

      answer = go_bridge_settings_command(*this, cmd, request, isFound);
      if (!isFound)
        answer = go_bridge_midi_command(*this, cmd, request, isFound);
      if (!isFound)
        answer = go_bridge_stops_command(*this, cmd, request, isFound);
      if (!isFound)
        answer = {{"error", "unknown command: " + cmd}};
    }
  } catch (const wxString &e) {
    answer = {{"error", to_utf8(e)}};
  } catch (const std::exception &e) {
    answer = {{"error", e.what()}};
  }
  return answer;
}
