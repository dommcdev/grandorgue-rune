/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOStdPath.h"

#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

wxString GOStdPath::GetBaseDir() {
  wxFileName fn(wxStandardPaths::Get().GetExecutablePath());
  fn = fn.GetPath();
  return fn.GetPath();
}

void GOStdPath::InitLocaleDir() {
#ifndef __WXMAC__
  wxLocale::AddCatalogLookupPathPrefix(
    GetBaseDir() + wxFILE_SEP_PATH + wxT("share") + wxFILE_SEP_PATH
    + wxT("locale"));
#endif
#if wxCHECK_VERSION(3, 1, 1)
  wxStandardPaths::Get().UseAppInfo(wxStandardPaths::AppInfo_AppName);
  wxStandardPaths::Get().SetFileLayout(wxStandardPaths::FileLayout_XDG);
#endif
}

wxString GOStdPath::GetResourceDir() {
  wxString dir;

  // A development build of the interface runs from its own target directory,
  // away from the engine's build tree, so it says where the resources are.
  if (!wxGetEnv(wxT("GO_RESOURCE_DIR"), &dir) || dir.IsEmpty()) {
#ifdef __WXMAC__
    dir = wxStandardPaths::Get().GetResourcesDir();
#else
    dir = GetBaseDir() + wxFILE_SEP_PATH + wxT("share") + wxFILE_SEP_PATH
      + wxT("GrandOrgue");
#endif
  }
  return dir;
}

wxString GOStdPath::GetConfigDir() {
  return wxStandardPaths::Get().GetUserConfigDir();
}

wxString GOStdPath::GetDocumentDir() {
  return wxStandardPaths::Get().GetDocumentsDir();
}

wxString GOStdPath::GetGrandOrgueDir() {
  return GetDocumentDir() + wxFileName::GetPathSeparator() + _("GrandOrgue");
}

wxString GOStdPath::GetGrandOrgueSubDir(const wxString &subdir) {
  return GetGrandOrgueDir() + wxFileName::GetPathSeparator() + subdir;
}
