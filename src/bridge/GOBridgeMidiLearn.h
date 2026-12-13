/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOBRIDGEMIDILEARN_H
#define GOBRIDGEMIDILEARN_H

#include <functional>
#include <vector>

#include <wx/timer.h>

#include "midi/events/GOMidiEvent.h"
#include "midi/events/GOMidiReceiverEventPatternList.h"

class GOMidiReceiver;

/**
 * "Listen for event": fills a receive pattern from the MIDI the user plays,
 * as the receive tab of the wx MIDI dialog did.
 *
 * Simple listening takes the first event. Detecting a complex setup takes
 * two rounds, each ending after a second without MIDI (lowest then highest
 * key of a manual, open then closed enclosure, on then off for a button), and
 * pairs them into ranges, toggles and fixed values.
 */
class GOMidiLearn : private wxTimer {
public:
  /** Called with an instruction to show, or with an empty one when done */
  using InstructionFunction = std::function<void(const wxString &)>;
  /** Called once with the patterns after detection */
  using DoneFunction
    = std::function<void(const GOMidiReceiverEventPatternList &)>;

private:
  /** For the type-dependent value limits */
  const GOMidiReceiver &r_receiver;
  GOMidiReceiverType m_ReceiverType;
  GOMidiReceiverEventPatternList m_midi;
  unsigned m_current;
  /** 0 not listening, 1 simple, 2 first round, 3 second round */
  int m_ListenState;
  std::vector<GOMidiEvent> m_OnList;
  std::vector<GOMidiEvent> m_OffList;
  InstructionFunction f_OnInstruction;
  DoneFunction f_OnDone;

  void Notify() override;
  bool SimilarEvent(const GOMidiEvent &e1, const GOMidiEvent &e2);
  void DetectEvent();

public:
  /**
   * @param receiver the receiver being configured
   * @param patterns the patterns as the user is editing them
   * @param current which pattern to fill
   * @param isAdvanced detect a complex setup instead of one event
   */
  GOMidiLearn(
    const GOMidiReceiver &receiver,
    const GOMidiReceiverEventPatternList &patterns,
    unsigned current,
    bool isAdvanced,
    InstructionFunction fOnInstruction,
    DoneFunction fOnDone);
  ~GOMidiLearn();

  /** Starts listening and announces the first instruction. */
  void Start();
  bool IsListening() const { return m_ListenState != 0; }
  void OnMidiEvent(const GOMidiEvent &event);
};

#endif /* GOBRIDGEMIDILEARN_H */
