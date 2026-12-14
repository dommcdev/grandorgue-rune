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

#if defined(__WXMSW__) || defined(__WXMAC__)

wxString GOStdPath::GetConfigDir() {
  return wxStandardPaths::Get().GetUserConfigDir();
}

wxString GOStdPath::GetGrandOrgueDir() {
  return GetDocumentDir() + wxFileName::GetPathSeparator() + _("GrandOrgue");
}

wxString GOStdPath::GetCacheDir() { return GetGrandOrgueSubDir(wxT("Cache")); }

wxString GOStdPath::GetDefaultOrganDir() {
  return GetGrandOrgueSubDir(_("Organs"));
}

#else

/* The program's folder within an XDG base directory: the variable when set
 * to an absolute path, else ~/fallback */
static wxString xdg_dir(const wxString &variable, const wxString &fallback) {
  wxString base;

  if (!wxGetEnv(variable, &base) || !wxIsAbsolutePath(base))
    base = wxGetHomeDir() + wxFILE_SEP_PATH + fallback;
  return base + wxFILE_SEP_PATH + wxT("grandorgue-rune");
}

wxString GOStdPath::GetConfigDir() {
  return xdg_dir(wxT("XDG_CONFIG_HOME"), wxT(".config"));
}

wxString GOStdPath::GetGrandOrgueDir() {
  return xdg_dir(wxT("XDG_DATA_HOME"), wxT(".local/share"));
}

wxString GOStdPath::GetCacheDir() {
  return xdg_dir(wxT("XDG_CACHE_HOME"), wxT(".cache"));
}

wxString GOStdPath::GetDefaultOrganDir() {
  return wxGetHomeDir() + wxFILE_SEP_PATH + wxT("Organs");
}

#endif

wxString GOStdPath::GetDocumentDir() {
  return wxStandardPaths::Get().GetDocumentsDir();
}

wxString GOStdPath::GetGrandOrgueSubDir(const wxString &subdir) {
  return GetGrandOrgueDir() + wxFileName::GetPathSeparator() + subdir;
}
