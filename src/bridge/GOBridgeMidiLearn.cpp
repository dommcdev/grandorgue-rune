/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOBridgeMidiLearn.h"

#include <algorithm>

#include <wx/intl.h>

#include "midi/elements/GOMidiReceiver.h"
#include "midi/events/GORodgers.h"

GOMidiLearn::GOMidiLearn(
  const GOMidiReceiver &receiver,
  const GOMidiReceiverEventPatternList &patterns,
  unsigned current,
  bool isAdvanced,
  InstructionFunction fOnInstruction,
  DoneFunction fOnDone)
  : r_receiver(receiver),
    m_ReceiverType(patterns.GetType()),
    m_midi(patterns),
    m_current(current),
    m_ListenState(isAdvanced ? 2 : 1),
    f_OnInstruction(std::move(fOnInstruction)),
    f_OnDone(std::move(fOnDone)) {
  if (!m_midi.GetEventCount())
    m_midi.AddNewEvent();
  if (m_current >= m_midi.GetEventCount())
    m_current = 0;
}

GOMidiLearn::~GOMidiLearn() { wxTimer::Stop(); }

void GOMidiLearn::Start() {
  wxString label;

  if (m_ListenState == 1)
    label = _("Please press the MIDI element");
  else
    switch (m_ReceiverType) {
    case MIDI_RECV_MANUAL:
      label = _("Please press the lowest key with minimal velocity");
      break;

    case MIDI_RECV_ENCLOSURE:
      label = _("Please fully open the enclosure");
      break;

    default:
      label = _("Please toggle it (to on state, if possible)");
    }
  f_OnInstruction(label);
}

void GOMidiLearn::Notify() {
  if (m_ListenState == 2) {
    wxString label;

    switch (m_ReceiverType) {
    case MIDI_RECV_MANUAL:
      label = _("Please press the highest key with minimal velocity");
      break;

    case MIDI_RECV_ENCLOSURE:
      label = _("Please fully close the enclosure");
      break;

    default:
      label = _("Please toggle it again (to off state, if possible)");
    }
    f_OnInstruction(label);
    m_ListenState = 3;
  } else if (m_ListenState == 3)
    DetectEvent();
}

void GOMidiLearn::OnMidiEvent(const GOMidiEvent &event) {
  bool isUsable;

  switch (event.GetMidiType()) {
  case GOMidiEvent::MIDI_NOTE:
  case GOMidiEvent::MIDI_CTRL_CHANGE:
  case GOMidiEvent::MIDI_PGM_CHANGE:
  case GOMidiEvent::MIDI_RPN:
  case GOMidiEvent::MIDI_NRPN:
  case GOMidiEvent::MIDI_SYSEX_JOHANNUS_9:
  case GOMidiEvent::MIDI_SYSEX_JOHANNUS_11:
  case GOMidiEvent::MIDI_SYSEX_VISCOUNT:
  case GOMidiEvent::MIDI_SYSEX_RODGERS_STOP_CHANGE:
  case GOMidiEvent::MIDI_SYSEX_AHLBORN_GALANTI:
    isUsable = true;
    break;

  default:
    isUsable = false;
  }

  if (isUsable) {
    if (m_ListenState == 1) {
      m_OnList.push_back(event);
      DetectEvent();
    } else if (m_ListenState == 2) {
      wxTimer::Stop();
      wxTimer::Start(1000, true);
      m_OnList.push_back(event);
    } else if (m_ListenState == 3) {
      m_OffList.push_back(event);
      wxTimer::Stop();
      wxTimer::Start(1000, true);
    }
  }
}

bool GOMidiLearn::SimilarEvent(
  const GOMidiEvent &e1, const GOMidiEvent &e2) {
  if (e1.GetDevice() != e2.GetDevice())
    return false;
  if (e1.GetMidiType() != e2.GetMidiType())
    return false;
  if (e1.GetChannel() != e2.GetChannel())
    return false;

  if (e1.GetMidiType() == GOMidiEvent::MIDI_PGM_CHANGE)
    return true;
  if (e1.GetMidiType() == GOMidiEvent::MIDI_SYSEX_VISCOUNT)
    return true;
  if (e1.GetMidiType() == GOMidiEvent::MIDI_SYSEX_AHLBORN_GALANTI)
    return true;
  if (e1.GetKey() == e2.GetKey()) {
    if (e1.GetMidiType() != GOMidiEvent::MIDI_NOTE)
      return true;
  }
  return false;
}

void GOMidiLearn::DetectEvent() {
  // We will fill the event pattern here
  GOMidiReceiverEventPattern &e = m_midi.GetEvent(m_current);
  // whether we has already filled the event
  bool hasFilled = false;

  if (m_ListenState == 3) {
    for (unsigned i = 0; i < m_OnList.size(); i++) {
      if (i + 1 < m_OnList.size()) {
        if (SimilarEvent(m_OnList[i], m_OnList[i + 1]))
          continue;
      }

      GOMidiEvent on = m_OnList[i];

      for (unsigned j = 0; j < m_OffList.size(); j++) {
        if (j + 1 < m_OffList.size()) {
          if (SimilarEvent(m_OffList[j], m_OffList[j + 1])) {
            if (m_OffList[j].GetMidiType() != GOMidiEvent::MIDI_NOTE)
              continue;
          }
        }

        GOMidiEvent off = m_OffList[j];

        if (on.GetDevice() != off.GetDevice())
          continue;
        if (on.GetChannel() != off.GetChannel())
          continue;
        if (on.GetMidiType() != off.GetMidiType())
          continue;

        const GOMidiEvent::MidiType eventMidiType = on.GetMidiType();
        bool is_range = false;

        if (m_ReceiverType == MIDI_RECV_MANUAL) {
          if (eventMidiType != GOMidiEvent::MIDI_NOTE)
            continue;
          e.type = MIDI_M_NOTE;
          e.deviceId = on.GetDevice();
          e.channel = on.GetChannel();
          e.low_key = on.GetKey();
          e.high_key = off.GetKey();
          e.low_value = std::min(on.GetValue(), off.GetValue());
          e.high_value = 127;
          e.debounce_time = 0;
          if ((on.GetKey() % 12) == 4) {
            e.type = MIDI_M_NOTE_SHORT_OCTAVE;
            e.low_key -= 4;
          }
          hasFilled = true;
        } else if (
          (m_ReceiverType == MIDI_RECV_BUTTON
           || m_ReceiverType == MIDI_RECV_DRAWSTOP)
          && (eventMidiType == GOMidiEvent::MIDI_CTRL_CHANGE || eventMidiType == GOMidiEvent::MIDI_NOTE)
          && on.GetKey() != off.GetKey() && on.GetValue() == off.GetValue()) {
          const GOMidiReceiverMessageType onType
            = (eventMidiType == GOMidiEvent::MIDI_CTRL_CHANGE)
            ? MIDI_M_CTRL_CHANGE_FIXED_ON
            : MIDI_M_NOTE_FIXED_ON;
          const GOMidiReceiverMessageType offType
            = (eventMidiType == GOMidiEvent::MIDI_CTRL_CHANGE)
            ? MIDI_M_CTRL_CHANGE_FIXED_OFF
            : MIDI_M_NOTE_FIXED_OFF;
          GOMidiReceiverEventPattern ep;

          // different keys for On and Off
          ep.deviceId = on.GetDevice();
          ep.channel = on.GetChannel();
          ep.low_value = on.GetValue();
          ep.high_value = on.GetValue();
          ep.debounce_time = 0;
          e = ep;
          e.type = onType;
          e.key = on.GetKey();

          GOMidiReceiverEventPattern *pOffEvent = nullptr;

          // find among existing events
          for (unsigned lk = m_midi.GetEventCount(), k = 0; k < lk; k++)
            if (k != m_current) {
              GOMidiReceiverEventPattern &eK = m_midi.GetEvent(k);

              if (
                eK.channel == e.channel && eK.deviceId == e.deviceId
                && (eK.type == onType || eK.type == offType)) {
                pOffEvent = &eK;
                break;
              }
            }

          // Add a new event it has not been found
          if (!pOffEvent)
            pOffEvent = &m_midi.GetEvent(m_midi.AddNewEvent());
          *pOffEvent = ep;
          pOffEvent->type = offType;
          pOffEvent->key = off.GetKey();
          hasFilled = true;
        } else {
          if (
            on.GetValue() == off.GetValue() && on.GetKey() != off.GetKey()
            && (eventMidiType == GOMidiEvent::MIDI_RPN || eventMidiType == GOMidiEvent::MIDI_NRPN || eventMidiType == GOMidiEvent::MIDI_CTRL_CHANGE)) {
            if (m_ReceiverType == MIDI_RECV_ENCLOSURE)
              is_range = false;
            else
              is_range = true;
          } else if (eventMidiType == GOMidiEvent::MIDI_PGM_CHANGE) {
            is_range = true;
          }
          if (on.GetKey() != off.GetKey() && !is_range)
            continue;
          if (m_ReceiverType == MIDI_RECV_ENCLOSURE) {
            unsigned low = off.GetValue();
            unsigned high = on.GetValue();
            int key = on.GetKey();
            switch (eventMidiType) {
            case GOMidiEvent::MIDI_CTRL_CHANGE:
              e.type = MIDI_M_CTRL_CHANGE;
              break;
            case GOMidiEvent::MIDI_RPN:
              e.type = MIDI_M_RPN;
              break;
            case GOMidiEvent::MIDI_NRPN:
              e.type = MIDI_M_NRPN;
              break;
            case GOMidiEvent::MIDI_PGM_CHANGE:
              e.type = MIDI_M_PGM_RANGE;
              low = off.GetKey();
              high = on.GetKey();
              key = -1;
              break;
            default:
              continue;
            }
            e.deviceId = on.GetDevice();
            e.channel = on.GetChannel();
            e.key = key;
            e.low_key = 0;
            e.high_key = 0;
            e.high_value = high;
            e.low_value = low;
            hasFilled = true;
          } else {
            unsigned low = 0;
            unsigned high = 1;
            int key = on.GetKey();
            switch (eventMidiType) {
            case GOMidiEvent::MIDI_NOTE:
              e.type = MIDI_M_NOTE;
              if (on.GetValue() > 0 && off.GetValue() > 0)
                e.type = MIDI_M_NOTE_ON;
              if (on.GetValue() == 0 && off.GetValue() == 0)
                e.type = MIDI_M_NOTE_OFF;
              break;
            case GOMidiEvent::MIDI_CTRL_CHANGE:
              e.type = MIDI_M_CTRL_CHANGE;
              if (on.GetValue() == off.GetValue())
                e.type = on.GetValue() > 0 ? MIDI_M_CTRL_CHANGE_ON
                                           : MIDI_M_CTRL_CHANGE_OFF;
              for (unsigned k = 0; k < 7; k++)
                if (on.GetValue() == off.GetValue() + (1 << k)) {
                  e.type = MIDI_M_CTRL_BIT;
                  low = k;
                }
              if (
                off.GetValue() != 0 && (on.GetValue() & 64)
                && (on.GetValue() & 63) == off.GetValue()) {
                if (e.type != MIDI_M_CTRL_BIT || on.GetKey() >= 60) {
                  high = on.GetValue();
                  low = off.GetValue();
                  e.type = MIDI_M_CTRL_CHANGE_FIXED;
                }
              }
              break;
            case GOMidiEvent::MIDI_PGM_CHANGE:
              if (on.GetKey() == off.GetKey())
                e.type = MIDI_M_PGM_CHANGE;
              else {
                e.type = MIDI_M_PGM_RANGE;
                low = off.GetKey();
                high = on.GetKey();
                key = -1;
              }
              break;
            case GOMidiEvent::MIDI_RPN:
              if (is_range) {
                e.type = MIDI_M_RPN_RANGE;
                key = on.GetValue();
                low = off.GetKey();
                high = on.GetKey();
                break;
              }
              e.type = MIDI_M_RPN;
              if (on.GetValue() == off.GetValue())
                e.type = on.GetValue() > 0 ? MIDI_M_RPN_ON : MIDI_M_RPN_OFF;
              break;
            case GOMidiEvent::MIDI_NRPN:
              if (is_range) {
                e.type = MIDI_M_NRPN_RANGE;
                key = on.GetValue();
                low = off.GetKey();
                high = on.GetKey();
                break;
              }
              e.type = MIDI_M_NRPN;
              if (on.GetValue() == off.GetValue())
                e.type = on.GetValue() > 0 ? MIDI_M_NRPN_ON : MIDI_M_NRPN_OFF;
              break;
            case GOMidiEvent::MIDI_SYSEX_JOHANNUS_9:
              e.type = MIDI_M_SYSEX_JOHANNUS_9;
              break;
            case GOMidiEvent::MIDI_SYSEX_JOHANNUS_11:
              e.type = MIDI_M_SYSEX_JOHANNUS_11;
              low = off.GetValue();
              high = on.GetValue();
              break;
            case GOMidiEvent::MIDI_SYSEX_VISCOUNT:
              if (on.GetValue() == off.GetValue()) {
                low = off.GetValue();
                e.type = MIDI_M_SYSEX_VISCOUNT_TOGGLE;
              } else {
                low = off.GetValue();
                high = on.GetValue();
                e.type = MIDI_M_SYSEX_VISCOUNT;
              }
              break;
            case GOMidiEvent::MIDI_SYSEX_RODGERS_STOP_CHANGE:
              for (unsigned i = 0; i < r_receiver.lowerValueLimit(
                                     MIDI_M_SYSEX_RODGERS_STOP_CHANGE);
                   i++) {
                if (
                  GORodgersGetBit(i, off.GetKey(), off.GetData())
                    == MIDI_BIT_STATE::MIDI_BIT_CLEAR
                  && GORodgersGetBit(i, on.GetKey(), on.GetData())
                    == MIDI_BIT_STATE::MIDI_BIT_SET) {
                  key = on.GetChannel();
                  low = i;
                  e.type = MIDI_M_SYSEX_RODGERS_STOP_CHANGE;
                }
              }
              break;
            case GOMidiEvent::MIDI_SYSEX_AHLBORN_GALANTI:
              low = off.GetValue();
              high = on.GetValue();
              e.type = MIDI_M_SYSEX_AHLBORN_GALANTI;
              break;

            default:
              continue;
            }
            e.deviceId = on.GetDevice();
            e.channel = on.GetChannel();
            e.key = key;
            e.low_key = 0;
            e.high_key = 0;
            e.low_value = low;
            e.high_value = high;
            e.debounce_time = 0;
            hasFilled = true;
          }
        }
        if (hasFilled)
          break;
      }
      if (hasFilled)
        break;
    }
  }

  if (!hasFilled && !m_OnList.empty()) {
    // could not detect complex midi setup. Detect a simple one
    GOMidiEvent &event = m_OnList[0];
    unsigned low_value = m_ReceiverType == MIDI_RECV_MANUAL ? 1 : 0;
    unsigned high_value = (m_ReceiverType == MIDI_RECV_MANUAL
                           || m_ReceiverType == MIDI_RECV_ENCLOSURE)
      ? 127
      : 1;
    switch (event.GetMidiType()) {
    case GOMidiEvent::MIDI_NOTE:
      e.type = MIDI_M_NOTE;
      break;
    case GOMidiEvent::MIDI_CTRL_CHANGE:
      e.type = MIDI_M_CTRL_CHANGE;
      break;
    case GOMidiEvent::MIDI_PGM_CHANGE:
      e.type = MIDI_M_PGM_CHANGE;
      break;
    case GOMidiEvent::MIDI_RPN:
      e.type = MIDI_M_RPN;
      break;
    case GOMidiEvent::MIDI_NRPN:
      e.type = MIDI_M_NRPN;
      break;
    case GOMidiEvent::MIDI_SYSEX_JOHANNUS_9:
      e.type = MIDI_M_SYSEX_JOHANNUS_9;
      break;
    case GOMidiEvent::MIDI_SYSEX_JOHANNUS_11:
      e.type = MIDI_M_SYSEX_JOHANNUS_11;
      low_value = event.GetValue(); // Bank number
      high_value = low_value;
      break;
    case GOMidiEvent::MIDI_SYSEX_VISCOUNT:
      e.type = MIDI_M_SYSEX_VISCOUNT_TOGGLE;
      low_value = event.GetValue();
      break;
    case GOMidiEvent::MIDI_SYSEX_AHLBORN_GALANTI:
      e.type = MIDI_M_SYSEX_AHLBORN_GALANTI;
      if (((event.GetValue() >> 7) & 0x0f) < 8) {
        high_value = event.GetValue();
        low_value = high_value + (6 << 7);
      } else {
        low_value = event.GetValue();
        high_value = low_value - (6 << 7);
      }
      break;

    default:
      e.type = MIDI_M_NONE;
    }
    e.deviceId = event.GetDevice();
    e.channel = event.GetChannel();
    if (m_ReceiverType != MIDI_RECV_MANUAL)
      e.key = event.GetKey();
    e.low_key = 0;
    e.high_key = 127;
    e.low_value = low_value;
    e.high_value = high_value;
    e.debounce_time = 0;
  }

  m_ListenState = 0;
  wxTimer::Stop();
  f_OnInstruction(wxEmptyString);
  f_OnDone(m_midi);
}
