/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GO_GUI_UTILS_H
#define GO_GUI_UTILS_H

#include "GOLogicalColour.h"

/*
 * The panels draw through the Rune interface, which takes GOLogicalColour
 * directly. This keeps the wx-era call sites unchanged.
 */
inline const GOLogicalColour &logicalToWxColour(const GOLogicalColour &colour) {
  return colour;
}

#endif /* GO_GUI_UTILS_H */
