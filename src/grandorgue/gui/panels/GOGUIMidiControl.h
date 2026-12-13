/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2025 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOGUIMIDICONTROL_H
#define GOGUIMIDICONTROL_H

#include "GOGUIControl.h"

class GOMidiPlayingObject;

/**
 * A Gui control related with a MIDI object
 */
class GOGUIMidiControl : public GOGUIControl {
private:
  GOMidiPlayingObject *p_MidiObject;

public:
  GOGUIMidiControl(
    GOGUIPanel *pPanel, GOControl *pControl, GOMidiPlayingObject *pMidiObject)
    : GOGUIControl(pPanel, pControl), p_MidiObject(pMidiObject) {}

  /**
   * Asks the interface to configure the MIDI of the object on a right click
   * @param isRightClick is it a right mouse click
   * @return the value of isRightClick
   */
  bool HandleMidiConfig(bool isRightClick);
};

#endif /* GOGUIMIDICONTROL_H */
