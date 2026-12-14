/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2023 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSTDPATH_H
#define GOSTDPATH_H

#include <wx/string.h>

class GOStdPath {
public:
  static void InitLocaleDir();
  static wxString GetBaseDir();
  static wxString GetResourceDir();
  /** Where the settings file lives: ~/.config/grandorgue-rune on Linux */
  static wxString GetConfigDir();
  static wxString GetDocumentDir();
  /** Where the program keeps its data: ~/.local/share/grandorgue-rune on Linux
   */
  static wxString GetGrandOrgueDir();
  static wxString GetGrandOrgueSubDir(const wxString &subdir);
  /** Where what can be made again goes: ~/.cache/grandorgue-rune on Linux */
  static wxString GetCacheDir();
  /** The organs folder suggested before the user chooses one: ~/Organs */
  static wxString GetDefaultOrganDir();
};

#endif
