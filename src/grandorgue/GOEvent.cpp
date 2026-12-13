/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOEvent.h"

#include <atomic>

#include <wx/log.h>

static std::atomic<GOUiNotifier *> p_notifier{nullptr};

void GOUiNotifier::Set(GOUiNotifier *pNotifier) { p_notifier = pNotifier; }

GOUiNotifier *GOUiNotifier::Get() { return p_notifier.load(); }

void GOMessageBox(
  const wxString &text, const wxString title, long style, void *parent) {
  GOUiNotifier *pNotifier = GOUiNotifier::Get();

  if (pNotifier)
    pNotifier->ShowMessage(style, title, text);
  else if (style & wxICON_ERROR)
    wxLogError(wxT("%s: %s"), title, text);
  else
    wxLogWarning(wxT("%s: %s"), title, text);
}

void GOAskRenameFile(
  const wxString &file, const wxString directory, const wxString &filter) {
  GOUiNotifier *pNotifier = GOUiNotifier::Get();

  if (pNotifier)
    pNotifier->AskRenameFile(file, directory, filter);
}

bool GOAskYesNo(
  const wxString &title, const wxString &text, bool defaultAnswer) {
  GOUiNotifier *pNotifier = GOUiNotifier::Get();

  return pNotifier ? pNotifier->AskYesNo(title, text, defaultAnswer)
                   : defaultAnswer;
}
