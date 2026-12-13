/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOGUIPANEL_H
#define GOGUIPANEL_H

#include <functional>

#include <wx/gdicmn.h>
#include <wx/string.h>

#include "ptrvector.h"

#include "gui/size/GOSizeKeeper.h"
#include "primitives/GOBitmap.h"

class GOButtonControl;
class GOConfigReader;
class GOConfigWriter;
class GODC;
class GOGuiImageCache;
class GOGUIControl;
class GOGUIDisplayMetrics;
class GOGUILayoutEngine;
class GOGUIMouseState;
class GOMidiObject;
class GOOrganController;

#define GOBitmapPrefix "../GO:"

class GOGUIPanel : public GOSizeKeeper {
private:
  void BasicLoad(
    GOConfigReader &cfg, const wxString &group, bool isOpenByDefault);
  void LoadButton(
    GOConfigReader &cfg,
    GOButtonControl *pButtonControl,
    const wxString &groupPrefix,
    unsigned groupIndex,
    bool isPiston = false);
  void LoadManualButton(
    GOConfigReader &cfg,
    GOButtonControl *pButtonControl,
    const wxString &manualGroup,
    const wxString &groupPrefix,
    unsigned elementIndex,
    bool isPiston = false);

protected:
  GOOrganController *p_OrganController;

  /** The image cache to load/lookup wood and control images through,
   * captured from the enclosing GOGuiOrgan at construction (same as
   * r_MouseState below). */
  GOGuiImageCache &r_ImageCache;
  GOGUIMouseState &r_MouseState;
  ptr_vector<GOGUIControl> m_controls;
  unsigned m_BackgroundControls;
  wxString m_Name;
  wxString m_GroupName;
  GOGUIDisplayMetrics *o_metrics;
  GOGUILayoutEngine *o_layout;
  /** Called when a control's state changes and it must be redrawn */
  std::function<void(GOGUIPanel &, GOGUIControl &)> f_OnControlChanged;
  /** The MIDI object a right click asked to configure, until taken */
  GOMidiObject *p_MidiConfigRequest = nullptr;
  bool m_InitialOpenWindow;

  void LoadControl(GOGUIControl *control, GOConfigReader &cfg, wxString group);
  void LoadBackgroundControl(
    GOGUIControl *control, GOConfigReader &cfg, wxString group);
  void Save(GOConfigWriter &cfg) override;

  GOGUIControl *CreateGUIElement(GOConfigReader &cfg, wxString group);

  void SendMousePress(int x, int y, bool right, GOGUIMouseState &state);

public:
  /**
   * @param organController the organ this panel belongs to
   * @param imageCache the image cache to load wood/control images through,
   *   captured directly instead of via the enclosing GOGuiOrgan
   * @param mouseState the shared mouse-drag/click state to report into,
   *   captured directly instead of via the enclosing GOGuiOrgan
   */
  GOGUIPanel(
    GOOrganController *organController,
    GOGuiImageCache &imageCache,
    GOGUIMouseState &mouseState);
  virtual ~GOGUIPanel();
  void Init(
    GOConfigReader &cfg,
    GOGUIDisplayMetrics *metrics,
    wxString name,
    wxString group,
    wxString group_name = wxT(""));
  void Load(GOConfigReader &cfg, const wxString &group) override;
  void Layout();

  /** Sets what is called when a control must be redrawn after a change. */
  void SetOnControlChanged(
    std::function<void(GOGUIPanel &, GOGUIControl &)> fOnControlChanged) {
    f_OnControlChanged = std::move(fOnControlChanged);
  }
  unsigned GetControlCount() const { return m_controls.size(); }
  GOGUIControl *GetControl(unsigned index) { return m_controls[index]; }
  /** Records that a right click asked to configure the MIDI of pObject */
  void RequestMidiConfig(GOMidiObject *pObject) {
    p_MidiConfigRequest = pObject;
  }
  /** @return the MIDI object a right click asked to configure, and forgets it
   */
  GOMidiObject *TakeMidiConfigRequest();

  GOOrganController *GetOrganFile();
  const wxString &GetName();
  const wxString &GetGroupName();

  void AddEvent(GOGUIControl *control);
  void AddControl(GOGUIControl *control);
  GOGUIDisplayMetrics *GetDisplayMetrics();
  GOGUILayoutEngine *GetLayoutEngine();
  void PrepareDraw(double scale, GOBitmap *background);
  void Draw(GODC &dc);
  const GOImage *GetWoodImage(unsigned woodImageNumber) const;
  const GOImage *LoadImage(const wxString &filename, const wxString &maskname);
  void HandleKey(int key);
  void HandleMousePress(int x, int y, bool right);
  void HandleMouseRelease(bool right);
  void HandleMouseScroll(int x, int y, int amount);
  void Modified();

  unsigned GetWidth();
  unsigned GetHeight();
  bool InitialOpenWindow();
  bool IsKeyboardInputUsed() const;

  void SetInitialOpenWindow(bool open);
};

#endif
