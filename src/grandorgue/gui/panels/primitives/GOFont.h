/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOFONT_H
#define GOFONT_H

#include <wx/string.h>

/**
 * A panel font: a face name (empty for the interface's default) and a size
 * in points. One point is 62/39 panel pixels of line height, whatever the
 * screen's DPI, as the wx panels drew it.
 */
class GOFont {
private:
  wxString m_Name;
  unsigned m_Points = 7;

public:
  const wxString &GetName() const { return m_Name; }
  /** Keeps the previous face when name is empty, as wx did. */
  void SetName(const wxString &name);
  unsigned GetPoints() const { return m_Points; }
  void SetPoints(unsigned points) { m_Points = points; }
};

#endif
