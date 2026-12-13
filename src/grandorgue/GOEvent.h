/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOEVENT_H
#define GOEVENT_H

#include <wx/defs.h>
#include <wx/string.h>

/**
 * What the engine asks of the user interface. The interface installs one
 * with GOUiNotifier::Set(); every method is called on the engine thread.
 * Without one, messages go to the log and questions get their default
 * answers.
 */
class GOUiNotifier {
public:
  virtual ~GOUiNotifier() {}

  /**
   * Shows a message without waiting for it to be read.
   * @param style wxICON_ERROR, wxICON_WARNING or wxICON_INFORMATION, maybe
   *   with wxOK
   */
  virtual void ShowMessage(
    long style, const wxString &title, const wxString &text)
    = 0;

  /**
   * Offers to rename a finished recording. The interface later calls
   * go_finish_recording_rename() with the user's choice.
   */
  virtual void AskRenameFile(
    const wxString &file, const wxString &directory, const wxString &filter)
    = 0;

  /** Asks a yes/no question and waits for the answer. */
  virtual bool AskYesNo(
    const wxString &title, const wxString &text, bool defaultAnswer)
    = 0;

  /** The combination setter moved to another memory position. */
  virtual void OnSetterPositionChanged(int position) {}
  /** The global transpose changed. */
  virtual void OnTransposeChanged(int transpose) {}
  /** The Set (memory capture) state changed. */
  virtual void OnSetterActiveChanged(bool isActive) {}
  /**
   * An organ control asked for a panic (all sound off and audio restart).
   * Must be handled later, not inside this call: the engine is in the middle
   * of processing an event.
   */
  virtual void OnRequestPanic() {}
  /** An organ control asked to quit. Handled later, as OnRequestPanic(). */
  virtual void OnRequestExit() {}

  static void Set(GOUiNotifier *pNotifier);
  /** @return the installed notifier, or nullptr */
  static GOUiNotifier *Get();
};

/** Shows a message through the GOUiNotifier, or logs it without one. */
void GOMessageBox(
  const wxString &text,
  const wxString title,
  long style,
  void *parent = nullptr);

/** Offers to rename a finished recording, or keeps its name without one. */
void GOAskRenameFile(
  const wxString &file, const wxString directory, const wxString &filter);

/** Asks a yes/no question through the GOUiNotifier, or gives the default. */
bool GOAskYesNo(
  const wxString &title, const wxString &text, bool defaultAnswer = true);

#endif
