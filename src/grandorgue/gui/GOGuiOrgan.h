/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOGUIORGAN_H
#define GOGUIORGAN_H

#include <functional>
#include <optional>
#include <vector>

#include <wx/string.h>

#include "gui/frames/GOMainWindowData.h"
#include "gui/panels/GOGUIMouseState.h"
#include "gui/panels/GOGUIPanelCreator.h"
#include "gui/size/GOSizeKeeper.h"
#include "midi/GOMidiListener.h"
#include "midi/events/GOMidiCallback.h"
#include "threading/GOMutex.h"

#include "GOGuiImageCache.h"
#include "GOOrganController.h"
#include "ptrvector.h"

class GOConfig;
class GOGUIControl;
class GOGUIPanel;
class GOMidiSystem;
class GOOrgan;
class GOProgressMonitor;

/**
 * The loaded organ with its panels: an organ controller plus the panel model
 * (the ODF panels and the built-in ones) the interface draws. Lives on the
 * engine thread, which also delivers MIDI to it.
 */
class GOGuiOrgan : protected GOMidiCallback {
private:
  /** A GOOrganController that loads and saves the panels with the organ:
   * GOSetter saves the organ through GOOrganController::Save() directly, so
   * the panel data must come in through the virtual hooks. */
  class Controller : public GOOrganController {
  private:
    GOGuiOrgan &r_GuiOrgan;

  protected:
    void OnLoad(GOConfigReader &cfg) override { r_GuiOrgan.LoadOrganGui(cfg); }
    void BeforeSave() override { r_GuiOrgan.SyncState(); }
    void OnSave(GOConfigWriter &cfg) override { r_GuiOrgan.SaveOrganGui(cfg); }
    void OnClear() override { r_GuiOrgan.ClearOrganGui(); }

  public:
    Controller(GOConfig &config, GOGuiOrgan &guiOrgan)
      : GOOrganController(config), r_GuiOrgan(guiOrgan) {}
    /** Clears the panels (via OnClear()) before the base destructor frees
     * the model objects they reference. */
    ~Controller() override { Clear(); }
  };

  GOConfig &r_config;
  GOMidiSystem &r_MidiSystem;

  GOMutex m_lock;
  bool m_OrganFileReady;
  GOMidiListener m_listener;
  GOGUIMouseState m_MouseState;

  /** Called when a panel control must be redrawn; set on every panel */
  std::function<void(GOGUIPanel &, GOGUIControl &)> f_OnControlChanged;
  /** Which panels the interface shows, saved as each panel's
   * WindowDisplayed so the same ones open next time */
  std::vector<bool> m_OpenPanels;

  std::optional<Controller> mp_controller;

  bool m_IsOrganGuiLoaded = false;
  std::optional<GOGuiImageCache> mp_ImageCache;
  ptr_vector<GOGUIPanelCreator> m_PanelCreators;
  /** Kept so the organ's .cmb keeps its MainWindow group */
  std::optional<GOMainWindowData> mp_MainWindowData;
  ptr_vector<GOGUIPanel> m_panels;
  /** Kept so the organ's .cmb keeps its Stops group */
  GOSizeKeeper m_StopWindowSizeKeeper;

  void LoadOrganGui(GOConfigReader &cfg);
  void SyncState();
  void SaveOrganGui(GOConfigWriter &cfg);
  void ClearOrganGui();

  void OnMidiEvent(const GOMidiEvent &event) override;

public:
  GOGuiOrgan(GOConfig &config, GOMidiSystem &midi);
  ~GOGuiOrgan();

  GOGUIMouseState &GetMouseState() { return m_MouseState; }
  GOOrganController *GetOrganController() {
    return mp_controller ? &*mp_controller : nullptr;
  }
  GOGuiImageCache &GetImageCache() { return *mp_ImageCache; }
  bool HasImageCache() const { return mp_ImageCache.has_value(); }

  GOGUIPanel *GetPanel(unsigned index) { return m_panels[index]; }
  unsigned GetPanelCount() const { return m_panels.size(); }
  /** Registers a panel a creator built; ownership transfers here */
  void AddPanel(GOGUIPanel *panel) { m_panels.push_back(panel); }

  /** Sets what is called when a panel control must be redrawn */
  void SetOnControlChanged(
    std::function<void(GOGUIPanel &, GOGUIControl &)> fOnControlChanged);
  /** Records which panels are open, for the next save */
  void SetOpenPanels(const std::vector<bool> &openPanels) {
    m_OpenPanels = openPanels;
  }

  /**
   * Loads an organ, replacing the loaded one.
   * @param organ the organ to load
   * @param cmb a .cmb to import, or empty
   * @param isGuiOnly load the panels without the samples
   * @param monitor receives the progress and may cancel
   * @return an empty string on success, otherwise the error; the organ is
   *   closed on error
   */
  wxString LoadOrgan(
    const GOOrgan &organ,
    const wxString &cmb,
    bool isGuiOnly,
    GOProgressMonitor &monitor);

  /** Closes the loaded organ, if any, without saving it. */
  void CloseOrgan();

  bool UpdateCache(bool compress, GOProgressMonitor &monitor);
};

#endif
