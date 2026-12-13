/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

/*
 * The MIDI settings of the organ's objects (what the wx MIDI event dialog
 * edited): what each object receives, sends and which key it answers to.
 *
 *   midiObjects    -> {"objects": [{id, type, name, path, configured}]}
 *   midiObject     {id} -> {id, name, type, receiver?, sender?, shortcut?,
 *                           divisionSender?, inputs, outputs}
 *   setMidiObject  {id, receiver?: {events}, sender?: {events},
 *                   shortcut?: {key, minus}, divisionSender?: {events}}
 *   midiLearn      {id, events, index, advanced} -> events of type
 *                  "midiLearn": {"instruction"} then {"events": [...]}
 *   midiLearnStop
 *   midiToInitial  {id}
 *   shortcutKeys   -> {"keys": [{name, value}]}
 */

#include <wx/intl.h>

#include "config/GOConfig.h"
#include "config/GOMidiDeviceConfig.h"
#include "midi/GOMidiMap.h"
#include "midi/elements/GOMidiReceiver.h"
#include "midi/elements/GOMidiSender.h"
#include "midi/elements/GOMidiShortcutReceiver.h"
#include "midi/events/GOMidiSenderEventPatternList.h"
#include "midi/objects/GOMidiObject.h"
#include "midi/objects/GOMidiPlayingObject.h"

#include "GOBridge.h"
#include "GOBridgeMidiLearn.h"
#include "GOKeyConvert.h"
#include "GOOrganController.h"

static wxString from_utf8(const std::string &str) {
  return wxString::FromUTF8(str.c_str());
}

static std::string to_utf8(const wxString &str) {
  return std::string(str.utf8_str());
}

namespace {

struct TypeName {
  int value;
  const char *label;
};

/* The receive event types the wx dialog offered, by receiver type */
json receive_types(GOMidiReceiverType rt) {
  const bool isManual = rt == MIDI_RECV_MANUAL;
  const bool isEnclosure = rt == MIDI_RECV_ENCLOSURE;
  const bool isToggleable = !isManual && !isEnclosure;
  std::vector<TypeName> list = {{MIDI_M_NONE, "(none)"}};
  auto add = [&](bool cond, std::initializer_list<TypeName> items) {
    if (cond)
      list.insert(list.end(), items);
  };

  add(!isEnclosure, {{MIDI_M_NOTE, "9x Note"}});
  add(
    isToggleable,
    {{MIDI_M_NOTE_ON, "9x Note On Toggle"},
     {MIDI_M_NOTE_OFF, "9x Note Off Toggle"},
     {MIDI_M_NOTE_ON_OFF, "9x Note On/Off Toggle"},
     {MIDI_M_NOTE_FIXED_ON, "9x Note Fixed On"},
     {MIDI_M_NOTE_FIXED_OFF, "9x Note Fixed Off"}});
  add(!isManual, {{MIDI_M_CTRL_CHANGE, "Bx Controller"}});
  add(
    isToggleable,
    {{MIDI_M_CTRL_CHANGE_ON, "Bx Controller On Toggle"},
     {MIDI_M_CTRL_CHANGE_OFF, "Bx Controller Off Toggle"},
     {MIDI_M_CTRL_CHANGE_ON_OFF, "Bx Controller On/Off Toggle"},
     {MIDI_M_PGM_CHANGE, "Cx Program Change"}});
  add(
    isManual,
    {{MIDI_M_NOTE_NO_VELOCITY, "9x Note without Velocity"},
     {MIDI_M_NOTE_SHORT_OCTAVE, "9x Note short octave at low key"},
     {MIDI_M_NOTE_NORMAL, "9x Note without map"}});
  add(
    !isManual,
    {{MIDI_M_RPN, "RPN"},
     {MIDI_M_NRPN, "NRPN"},
     {MIDI_M_PGM_RANGE, "Cx Program Change Range"}});
  add(
    isToggleable,
    {{MIDI_M_RPN_ON, "RPN On Toggle"},
     {MIDI_M_RPN_OFF, "RPN Off Toggle"},
     {MIDI_M_RPN_ON_OFF, "RPN On/Off Toggle"},
     {MIDI_M_NRPN_ON, "NRPN On Toggle"},
     {MIDI_M_NRPN_OFF, "NRPN Off Toggle"},
     {MIDI_M_NRPN_ON_OFF, "NRPN On/Off Toggle"},
     {MIDI_M_RPN_RANGE, "RPN Range"},
     {MIDI_M_NRPN_RANGE, "NRPN Range"},
     {MIDI_M_CTRL_BIT, "Ctrl Change Bitfield"},
     {MIDI_M_CTRL_CHANGE_FIXED, "Bx Ctrl Change Fixed Value"},
     {MIDI_M_CTRL_CHANGE_FIXED_ON, "Bx Ctrl Change Fixed On Value Toggle"},
     {MIDI_M_CTRL_CHANGE_FIXED_OFF, "Bx Ctrl Change Fixed Off Value Toggle"},
     {MIDI_M_CTRL_CHANGE_FIXED_ON_OFF,
      "Bx Ctrl Change Fixed On/Off Value Toggle"},
     {MIDI_M_SYSEX_JOHANNUS_9, "Sys Ex Johannus 9 bytes"},
     {MIDI_M_SYSEX_JOHANNUS_11, "Sys Ex Johannus 11 bytes"},
     {MIDI_M_SYSEX_VISCOUNT, "Sys Ex Viscount"},
     {MIDI_M_SYSEX_VISCOUNT_TOGGLE, "Sys Ex Viscount Toggle"},
     {MIDI_M_SYSEX_RODGERS_STOP_CHANGE, "Sys Ex Rodgers Stop Change"},
     {MIDI_M_SYSEX_AHLBORN_GALANTI, "Sys Ex Ahlborn-Galanti"},
     {MIDI_M_SYSEX_AHLBORN_GALANTI_TOGGLE, "Sys Ex Ahlborn-Galanti Toggle"}});

  json result = json::array();

  for (const TypeName &t : list)
    result.push_back({{"value", t.value}, {"label", t.label}});
  return result;
}

/* Which fields a receive type uses, their limits and labels */
json receive_type_info(
  const GOMidiReceiver &r, GOMidiReceiverMessageType type) {
  const bool isManual = r.GetType() == MIDI_RECV_MANUAL;
  std::string lowLabel = "Lower limit";
  std::string highLabel = "Upper limit";
  std::string keyLabel = "Data";

  if (isManual) {
    lowLabel = "Lowest velocity";
    highLabel = "Highest velocity";
    keyLabel = "Transpose";
  } else {
    switch (type) {
    case MIDI_M_CTRL_BIT:
      lowLabel = "Bit number";
      break;
    case MIDI_M_CTRL_CHANGE_FIXED:
    case MIDI_M_CTRL_CHANGE_FIXED_OFF:
    case MIDI_M_SYSEX_VISCOUNT:
    case MIDI_M_SYSEX_AHLBORN_GALANTI:
    case MIDI_M_SYSEX_AHLBORN_GALANTI_TOGGLE:
      lowLabel = "Off value";
      break;
    case MIDI_M_PGM_RANGE:
      lowLabel = "Lower PGM number";
      break;
    case MIDI_M_RPN_RANGE:
      lowLabel = "Off RPN number";
      break;
    case MIDI_M_NRPN_RANGE:
      lowLabel = "Off NRPN number";
      break;
    case MIDI_M_SYSEX_VISCOUNT_TOGGLE:
      lowLabel = "Value";
      break;
    case MIDI_M_SYSEX_JOHANNUS_11:
      lowLabel = "Lower bank";
      break;
    case MIDI_M_SYSEX_RODGERS_STOP_CHANGE:
      lowLabel = "Stop number";
      break;
    default:
      break;
    }
    switch (type) {
    case MIDI_M_CTRL_CHANGE_FIXED:
    case MIDI_M_CTRL_CHANGE_FIXED_ON:
    case MIDI_M_SYSEX_VISCOUNT:
    case MIDI_M_SYSEX_AHLBORN_GALANTI:
    case MIDI_M_SYSEX_AHLBORN_GALANTI_TOGGLE:
      highLabel = "On value";
      break;
    case MIDI_M_PGM_RANGE:
      highLabel = "Upper PGM number";
      break;
    case MIDI_M_RPN_RANGE:
      highLabel = "On RPN number";
      break;
    case MIDI_M_NRPN_RANGE:
      highLabel = "On NRPN number";
      break;
    case MIDI_M_SYSEX_JOHANNUS_11:
      highLabel = "Upper bank";
      break;
    default:
      break;
    }
    switch (type) {
    case MIDI_M_CTRL_CHANGE:
    case MIDI_M_CTRL_BIT:
    case MIDI_M_CTRL_CHANGE_ON:
    case MIDI_M_CTRL_CHANGE_OFF:
    case MIDI_M_CTRL_CHANGE_ON_OFF:
    case MIDI_M_CTRL_CHANGE_FIXED:
    case MIDI_M_CTRL_CHANGE_FIXED_ON:
    case MIDI_M_CTRL_CHANGE_FIXED_OFF:
    case MIDI_M_CTRL_CHANGE_FIXED_ON_OFF:
      keyLabel = "Controller number";
      break;
    case MIDI_M_RPN:
    case MIDI_M_NRPN:
    case MIDI_M_RPN_ON:
    case MIDI_M_RPN_OFF:
    case MIDI_M_RPN_ON_OFF:
    case MIDI_M_NRPN_ON:
    case MIDI_M_NRPN_OFF:
    case MIDI_M_NRPN_ON_OFF:
      keyLabel = "Parameter number";
      break;
    case MIDI_M_RPN_RANGE:
    case MIDI_M_NRPN_RANGE:
      keyLabel = "Value";
      break;
    case MIDI_M_SYSEX_RODGERS_STOP_CHANGE:
      keyLabel = "Device number";
      break;
    case MIDI_M_NOTE:
    case MIDI_M_NOTE_ON:
    case MIDI_M_NOTE_OFF:
    case MIDI_M_NOTE_ON_OFF:
    case MIDI_M_NOTE_FIXED_ON:
    case MIDI_M_NOTE_FIXED_OFF:
      keyLabel = "Note";
      break;
    default:
      break;
    }
  }
  return {
    {"channel", GOMidiReceiver::hasChannel(type)},
    {"key", GOMidiReceiver::hasKey(type)},
    {"keyMin", isManual ? -35 : 0},
    {"keyMax", isManual ? 35 : (int)GOMidiReceiver::keyLimit(type)},
    {"keyLabel", keyLabel},
    {"lowKey", r.HasLowKey(type)},
    {"highKey", r.HasHighKey(type)},
    {"low", GOMidiReceiver::hasLowerLimit(type)},
    {"lowMax", GOMidiReceiver::lowerValueLimit(type)},
    {"lowLabel", lowLabel},
    {"high", GOMidiReceiver::hasUpperLimit(type)},
    {"highMax", GOMidiReceiver::upperValueLimit(type)},
    {"highLabel", highLabel},
    {"debounce", r.HasDebounce(type)},
  };
}

json send_types(GOMidiSenderType st) {
  const bool isButton = st == MIDI_SEND_BUTTON;
  const bool isManual = st == MIDI_SEND_MANUAL;
  const bool isEnclosure = st == MIDI_SEND_ENCLOSURE;
  std::vector<TypeName> list = {{MIDI_S_NONE, "(none)"}};
  auto add = [&](bool cond, std::initializer_list<TypeName> items) {
    if (cond)
      list.insert(list.end(), items);
  };

  add(isManual || isButton, {{MIDI_S_NOTE, "9x Note"}});
  add(isManual, {{MIDI_S_NOTE_NO_VELOCITY, "9x Note without Velocity"}});
  add(
    isButton,
    {{MIDI_S_NOTE_ON, "9x Note On"}, {MIDI_S_NOTE_OFF, "9x Note Off"}});
  add(isEnclosure || isButton, {{MIDI_S_CTRL, "Bx Controller"}});
  add(
    isButton,
    {{MIDI_S_CTRL_ON, "Bx Controller On"},
     {MIDI_S_CTRL_OFF, "Bx Controller Off"},
     {MIDI_S_PGM_ON, "Cx Program Change On"},
     {MIDI_S_PGM_OFF, "Cx Program Change Off"}});
  add(
    isEnclosure || isButton,
    {{MIDI_S_RPN, "RPN"},
     {MIDI_S_NRPN, "NRPN"},
     {MIDI_S_PGM_RANGE, "Cx Program Change Range"}});
  add(
    isButton,
    {{MIDI_S_RPN_ON, "RPN On"},
     {MIDI_S_RPN_OFF, "RPN Off"},
     {MIDI_S_NRPN_ON, "NRPN On"},
     {MIDI_S_NRPN_OFF, "NRPN Off"},
     {MIDI_S_RPN_RANGE, "RPN Range"},
     {MIDI_S_NRPN_RANGE, "NRPN Range"}});
  add(
    !isManual,
    {{MIDI_S_HW_LCD, "SYSEX Hauptwerk 32 Byte LCD Value"},
     {MIDI_S_HW_STRING, "SYSEX Hauptwerk 16 Byte String Value"}});
  add(
    true,
    {{MIDI_S_HW_NAME_LCD, "SYSEX Hauptwerk 32 Byte LCD Name"},
     {MIDI_S_HW_NAME_STRING, "SYSEX Hauptwerk 16 Byte String Name"}});
  add(isButton, {{MIDI_S_RODGERS_STOP_CHANGE, "SYSEX Rodgers Stop Change"}});

  json result = json::array();

  for (const TypeName &t : list)
    result.push_back({{"value", t.value}, {"label", t.label}});
  return result;
}

json send_type_info(const GOMidiSender &s, GOMidiSenderMessageType type) {
  std::string lowLabel = "Off value";
  std::string highLabel = "On value";
  std::string keyLabel = "CTRL/PGM";

  if (type == MIDI_S_HW_LCD || type == MIDI_S_HW_NAME_LCD)
    lowLabel = "Colour";
  else if (type == MIDI_S_PGM_RANGE)
    lowLabel = "Lower PGM number";
  else if (type == MIDI_S_RPN_RANGE)
    lowLabel = "Off RPN number";
  else if (type == MIDI_S_NRPN_RANGE)
    lowLabel = "Off NRPN number";
  else if (type == MIDI_S_RODGERS_STOP_CHANGE)
    lowLabel = "Stop number";
  if (type == MIDI_S_PGM_RANGE)
    highLabel = "Upper PGM number";
  else if (type == MIDI_S_RPN_RANGE)
    highLabel = "On RPN number";
  else if (type == MIDI_S_NRPN_RANGE)
    highLabel = "On NRPN number";
  switch (type) {
  case MIDI_S_NOTE_ON:
  case MIDI_S_NOTE_OFF:
  case MIDI_S_NOTE:
    keyLabel = "Note";
    break;
  case MIDI_S_CTRL_ON:
  case MIDI_S_CTRL_OFF:
  case MIDI_S_CTRL:
    keyLabel = "Controller number";
    break;
  case MIDI_S_RPN:
  case MIDI_S_NRPN:
  case MIDI_S_RPN_ON:
  case MIDI_S_RPN_OFF:
  case MIDI_S_NRPN_ON:
  case MIDI_S_NRPN_OFF:
    keyLabel = "Parameter number";
    break;
  case MIDI_S_HW_NAME_STRING:
  case MIDI_S_HW_NAME_LCD:
  case MIDI_S_HW_STRING:
  case MIDI_S_HW_LCD:
    keyLabel = "ID";
    break;
  case MIDI_S_RPN_RANGE:
  case MIDI_S_NRPN_RANGE:
    keyLabel = "Value";
    break;
  case MIDI_S_RODGERS_STOP_CHANGE:
    keyLabel = "Device number";
    break;
  default:
    break;
  }
  return {
    {"channel", GOMidiSender::hasChannel(type)},
    {"key", s.HasKey(type)},
    {"keyMin", 0},
    {"keyMax", GOMidiSender::keyLimit(type)},
    {"keyLabel", keyLabel},
    {"noteOff", GOMidiSender::isNote(type)},
    {"low", GOMidiSender::hasLowValue(type)},
    {"lowMax", GOMidiSender::lowValueLimit(type)},
    {"lowLabel", lowLabel},
    {"high", GOMidiSender::hasHighValue(type)},
    {"highMax", GOMidiSender::highValueLimit(type)},
    {"highLabel", highLabel},
    {"start", GOMidiSender::hasStart(type)},
    {"startMax", GOMidiSender::startLimit(type)},
    {"length", GOMidiSender::hasLength(type)},
    {"lengthMax", GOMidiSender::lengthLimit(type)},
  };
}

json receive_pattern_json(const GOMidiReceiverEventPattern &e) {
  return {
    {"deviceId", e.deviceId},
    {"type", (int)e.type},
    {"channel", e.channel},
    {"key", e.key},
    {"lowKey", e.low_key},
    {"highKey", e.high_key},
    {"lowValue", e.low_value},
    {"highValue", e.high_value},
    {"debounce", e.debounce_time},
  };
}

GOMidiReceiverEventPattern receive_pattern_from(const json &j) {
  GOMidiReceiverEventPattern e;

  e.deviceId = j.value("deviceId", 0);
  e.type = (GOMidiReceiverMessageType)j.value("type", 0);
  e.channel = j.value("channel", -1);
  e.key = j.value("key", 0);
  e.low_key = j.value("lowKey", 0);
  e.high_key = j.value("highKey", 127);
  e.low_value = j.value("lowValue", 0);
  e.high_value = j.value("highValue", 127);
  e.debounce_time = j.value("debounce", 0u);
  return e;
}

json send_pattern_json(const GOMidiSenderEventPattern &e) {
  return {
    {"deviceId", e.deviceId},
    {"type", (int)e.type},
    {"channel", e.channel},
    {"key", e.key},
    {"lowValue", e.low_value},
    {"highValue", e.high_value},
    {"start", e.start},
    {"length", e.length},
    {"noteOff", e.useNoteOff},
  };
}

GOMidiSenderEventPattern send_pattern_from(const json &j) {
  GOMidiSenderEventPattern e;

  e.deviceId = j.value("deviceId", 0);
  e.type = (GOMidiSenderMessageType)j.value("type", 0);
  e.channel = j.value("channel", 1);
  e.key = j.value("key", 1);
  e.low_value = j.value("lowValue", 0);
  e.high_value = j.value("highValue", 127);
  e.start = j.value("start", 0u);
  e.length = j.value("length", 0u);
  e.useNoteOff = j.value("noteOff", true);
  return e;
}

/* The devices a pattern may name, as GOMidiEventDeviceChoice listed them */
json device_list(
  GOConfig &config,
  GOMidiDeviceConfigList &devices,
  const GOMidiBasePatternList *pPatterns) {
  const GOMidiMap &map = config.GetMidiMap();
  const GOPortsConfig &ports = config.GetMidiPortsConfig();
  json list = json::array({{{"id", 0}, {"name", "Any device"}}});
  std::set<unsigned> ids;

  for (GOMidiDeviceConfig *pConf : devices)
    if (
      ports.IsEnabled(pConf->GetPortName(), pConf->GetApiName())
      && pConf->m_IsEnabled) {
      const unsigned id = map.GetDeviceIdByLogicalName(pConf->GetLogicalName());

      if (id && ids.insert(id).second)
        list.push_back(
          {{"id", id}, {"name", to_utf8(pConf->GetLogicalName())}});
    }
  if (pPatterns)
    for (unsigned n = pPatterns->GetEventCount(), i = 0; i < n; i++) {
      const unsigned id = pPatterns->GetBasePattern(i).deviceId;

      if (id && ids.insert(id).second)
        list.push_back(
          {{"id", id},
           {"name", to_utf8(map.GetDeviceLogicalNameById(id))},
           {"missing", true}});
    }
  return list;
}

json receiver_json(GOConfig &config, const GOMidiReceiver &r) {
  json events = json::array();
  json types = receive_types(r.GetType());
  json info = json::object();

  for (unsigned n = r.GetEventCount(), i = 0; i < n; i++)
    events.push_back(receive_pattern_json(r.GetEvent(i)));
  for (const json &t : types)
    info[std::to_string(t["value"].get<int>())]
      = receive_type_info(r, (GOMidiReceiverMessageType)t["value"].get<int>());
  return {
    {"receiverType", (int)r.GetType()},
    {"events", events},
    {"types", types},
    {"typeInfo", info},
    {"devices", device_list(config, config.m_MidiIn, &r)},
  };
}

json sender_json(GOConfig &config, const GOMidiSender &s) {
  json events = json::array();
  json types = send_types(s.GetType());
  json info = json::object();

  for (unsigned n = s.GetEventCount(), i = 0; i < n; i++)
    events.push_back(send_pattern_json(s.GetEvent(i)));
  for (const json &t : types)
    info[std::to_string(t["value"].get<int>())]
      = send_type_info(s, (GOMidiSenderMessageType)t["value"].get<int>());
  return {
    {"senderType", (int)s.GetType()},
    {"events", events},
    {"types", types},
    {"typeInfo", info},
    {"devices", device_list(config, config.m_MidiOut, &s)},
  };
}

GOMidiReceiverEventPatternList receive_list_from(
  GOMidiReceiverType type, const json &events) {
  GOMidiReceiverEventPatternList list(type);

  for (const json &e : events)
    list.GetEvent(list.AddNewEvent()) = receive_pattern_from(e);
  return list;
}

GOMidiSenderEventPatternList send_list_from(
  GOMidiSenderType type, const json &events) {
  GOMidiSenderEventPatternList list(type);

  for (const json &e : events)
    list.GetEvent(list.AddNewEvent()) = send_pattern_from(e);
  return list;
}

bool is_configured(GOMidiObject &object) {
  GOMidiReceiver *pR = object.GetMidiReceiver();
  GOMidiSender *pS = object.GetMidiSender();
  GOMidiShortcutReceiver *pK = object.GetMidiShortcutReceiver();

  return (pR && pR->IsMidiConfigured()) || (pS && pS->IsMidiConfigured())
    || (pK && pK->IsMidiConfigured());
}

} // namespace

json go_bridge_midi_command(
  GOBridge &bridge, const std::string &cmd, const json &request, bool &found) {
  GOConfig &config = bridge.GetConfig();
  GOOrganController *pOrgan = bridge.GetController();
  json answer = {{"ok", true}};
  const int id = request.value("id", -1);
  GOMidiObject *pObject = bridge.GetMidiObject(id);

  found = true;
  if (cmd == "shortcutKeys") {
    json keys = json::array();

    for (const auto &key : GOKeyConvert::SHORTCUTS.m_entries)
      keys.push_back(
        {{"name", to_utf8(wxGetTranslation(key.name))}, {"value", key.value}});
    answer = {{"keys", keys}};
  } else if (cmd == "midiObjects") {
    json objects = json::array();

    if (pOrgan) {
      const auto &list = pOrgan->GetMidiObjects();

      for (unsigned n = list.size(), i = 0; i < n; i++) {
        GOMidiObject &o = *list[i];

        objects.push_back(
          {{"id", i},
           {"type", to_utf8(o.GetMidiTypeName())},
           {"name", to_utf8(o.GetName())},
           {"path", to_utf8(o.GetContextTitle())},
           {"configured", is_configured(o)}});
      }
    }
    answer = {{"objects", objects}};
  } else if (cmd == "midiObject") {
    if (!pObject)
      answer = {{"error", "unknown MIDI object"}};
    else {
      const bool isReadOnly = pObject->IsReadOnly();

      answer = {
        {"id", id},
        {"name", to_utf8(pObject->GetName())},
        {"type", to_utf8(pObject->GetMidiTypeName())},
        {"path", to_utf8(pObject->GetContextTitle())},
      };
      if (pObject->GetMidiReceiver() && !isReadOnly)
        answer["receiver"] = receiver_json(config, *pObject->GetMidiReceiver());
      if (pObject->GetMidiSender())
        answer["sender"] = sender_json(config, *pObject->GetMidiSender());
      if (pObject->GetDivisionSender())
        answer["divisionSender"]
          = sender_json(config, *pObject->GetDivisionSender());
      if (pObject->GetMidiShortcutReceiver() && !isReadOnly) {
        GOMidiShortcutReceiver &k = *pObject->GetMidiShortcutReceiver();

        answer["shortcut"] = {
          {"key", k.GetShortcut()},
          {"minus", k.GetMinusKey()},
          {"hasMinus", k.GetType() == KEY_RECV_ENCLOSURE},
        };
      }
    }
  } else if (cmd == "setMidiObject") {
    if (!pObject)
      answer = {{"error", "unknown MIDI object"}};
    else {
      bool isChanged = false;
      GOMidiReceiver *pR = pObject->GetMidiReceiver();
      GOMidiSender *pS = pObject->GetMidiSender();
      GOMidiSender *pD = pObject->GetDivisionSender();
      GOMidiShortcutReceiver *pK = pObject->GetMidiShortcutReceiver();

      if (pR && request.contains("receiver"))
        isChanged |= pR->RenewFrom(
          receive_list_from(pR->GetType(), request["receiver"]["events"]));
      if (pS && request.contains("sender"))
        isChanged |= pS->RenewFrom(
          send_list_from(pS->GetType(), request["sender"]["events"]));
      if (pD && request.contains("divisionSender"))
        isChanged |= pD->RenewFrom(
          send_list_from(pD->GetType(), request["divisionSender"]["events"]));
      if (pK && request.contains("shortcut")) {
        GOMidiShortcutPattern k(pK->GetType());

        k.SetShortcut(request["shortcut"].value("key", 0u));
        k.SetMinusKey(request["shortcut"].value("minus", 0u));
        isChanged |= pK->RenewFrom(k);
      }
      if (isChanged && pOrgan)
        pOrgan->SetOrganModified();
      answer = {{"changed", isChanged}};
    }
  } else if (cmd == "midiLearn") {
    GOMidiReceiver *pR = pObject ? pObject->GetMidiReceiver() : nullptr;

    if (!pR)
      answer = {{"error", "this object receives no MIDI"}};
    else {
      const unsigned index = request.value("index", 0u);
      auto oLearn = std::make_unique<GOMidiLearn>(
        *pR,
        receive_list_from(
          pR->GetType(), request.value("events", json::array())),
        index,
        request.value("advanced", false),
        [&bridge, id](const wxString &instruction) {
          bridge.Emit(
            {{"type", "midiLearn"},
             {"id", id},
             {"instruction", to_utf8(instruction)}});
        },
        [&bridge, id](const GOMidiReceiverEventPatternList &result) {
          json events = json::array();

          for (unsigned n = result.GetEventCount(), i = 0; i < n; i++)
            events.push_back(receive_pattern_json(result.GetEvent(i)));
          bridge.Emit({{"type", "midiLearn"}, {"id", id}, {"events", events}});
          // the learner is finished; drop it once this call has returned
          bridge.RunAsync([&bridge] {
            if (bridge.GetMidiLearn() && !bridge.GetMidiLearn()->IsListening())
              bridge.SetMidiLearn(nullptr);
          });
        });

      oLearn->Start();
      bridge.SetMidiLearn(std::move(oLearn));
    }
  } else if (cmd == "midiLearnStop")
    bridge.SetMidiLearn(nullptr);
  else if (cmd == "midiToInitial") {
    if (pObject) {
      config.AssignToInitial(*pObject);
      config.Flush();
    }
    answer = pObject ? answer : json{{"error", "unknown MIDI object"}};
  } else
    found = false;
  return answer;
}
