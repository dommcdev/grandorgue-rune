/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOGuiOrgan.h"

#include <wx/intl.h>
#include <wx/log.h>

#include "config/GOConfig.h"
#include "gui/panels/GOGUIBankedGeneralsPanel.h"
#include "gui/panels/GOGUICouplerManualsAndVolumePanel.h"
#include "gui/panels/GOGUICouplerPanel.h"
#include "gui/panels/GOGUICrescendoPanel.h"
#include "gui/panels/GOGUIDivisionalsPanel.h"
#include "gui/panels/GOGUIMasterPanel.h"
#include "gui/panels/GOGUIMetronomePanel.h"
#include "gui/panels/GOGUIPanel.h"
#include "gui/panels/GOGUIRecorderPanel.h"
#include "gui/panels/GOGUISequencerPanel.h"
#include "loader/GOProgressMonitor.h"
#include "midi/GOMidiSystem.h"
#include "midi/events/GOMidiEvent.h"
#include "threading/GOMutexLocker.h"

#include "GOOrgan.h"

static const wxString WX_ORGAN = wxT("Organ");

GOGuiOrgan::GOGuiOrgan(GOConfig &config, GOMidiSystem &midi)
  : r_config(config),
    r_MidiSystem(midi),
    m_OrganFileReady(false),
    m_listener() {
  m_listener.Register(&r_MidiSystem);
}

GOGuiOrgan::~GOGuiOrgan() {
  m_listener.SetCallback(NULL);
  CloseOrgan();
}

void GOGuiOrgan::LoadOrganGui(GOConfigReader &cfg) {
  m_IsOrganGuiLoaded = true;
  mp_ImageCache.emplace(mp_controller->GetFileStore());

  unsigned nPanels = cfg.ReadInteger(
    ODFSetting, WX_ORGAN, wxT("NumberOfPanels"), 0, 100, false);

  m_PanelCreators.push_back(
    new GOGUICouplerPanel(*this, mp_controller->GetVirtualCouplers()));
  m_PanelCreators.push_back(new GOGUICouplerManualsAndVolumePanel(*this));
  m_PanelCreators.push_back(new GOGUIMetronomePanel(*this));
  m_PanelCreators.push_back(new GOGUICrescendoPanel(*this));
  m_PanelCreators.push_back(new GOGUIDivisionalsPanel(*this));
  m_PanelCreators.push_back(new GOGUIBankedGeneralsPanel(*this));
  m_PanelCreators.push_back(new GOGUISequencerPanel(*this));
  m_PanelCreators.push_back(new GOGUIMasterPanel(*this));
  m_PanelCreators.push_back(new GOGUIRecorderPanel(*this));

  mp_controller->GetPitchLabel()->Load(
    cfg, wxT("SetterMasterPitch"), _("organ pitch"));
  mp_controller->GetTemperamentLabel()->Load(
    cfg, wxT("SetterMasterTemperament"), _("temperament"));
  mp_MainWindowData.emplace(*mp_controller, wxT("MainWindow"));
  mp_MainWindowData->Load(cfg);

  m_panels.resize(0);
  m_panels.push_back(
    new GOGUIPanel(&*mp_controller, *mp_ImageCache, m_MouseState));
  m_panels[0]->Load(cfg, wxT(""));

  wxString buffer;

  for (unsigned i = 0; i < nPanels; i++) {
    buffer.Printf(wxT("Panel%03d"), i + 1);
    m_panels.push_back(
      new GOGUIPanel(&*mp_controller, *mp_ImageCache, m_MouseState));
    m_panels[i + 1]->Load(cfg, buffer);
  }

  m_StopWindowSizeKeeper.Load(cfg, wxT("Stops"));

  for (GOGUIPanelCreator *pPanelCreator : m_PanelCreators)
    pPanelCreator->CreatePanels(cfg);

  for (GOGUIPanel *pPanel : m_panels) {
    pPanel->Layout();
    pPanel->SetOnControlChanged(f_OnControlChanged);
  }
  m_OpenPanels.clear();
}

void GOGuiOrgan::SyncState() {
  if (!m_OpenPanels.empty())
    for (unsigned n = m_panels.size(), i = 0; i < n; i++)
      m_panels[i]->SetInitialOpenWindow(
        i < m_OpenPanels.size() && m_OpenPanels[i]);
}

void GOGuiOrgan::SaveOrganGui(GOConfigWriter &cfg) {
  m_StopWindowSizeKeeper.Save(cfg);
}

void GOGuiOrgan::ClearOrganGui() {
  if (m_IsOrganGuiLoaded) {
    m_MouseState.clear();
    m_panels.clear();
    m_PanelCreators.clear();
    mp_MainWindowData.reset();
    mp_ImageCache.reset();
    m_IsOrganGuiLoaded = false;
  }
}

void GOGuiOrgan::SetOnControlChanged(
  std::function<void(GOGUIPanel &, GOGUIControl &)> fOnControlChanged) {
  f_OnControlChanged = std::move(fOnControlChanged);
  for (GOGUIPanel *pPanel : m_panels)
    pPanel->SetOnControlChanged(f_OnControlChanged);
}

void GOGuiOrgan::CloseOrgan() {
  m_listener.SetCallback(NULL);
  m_OrganFileReady = false;

  GOMutexLocker locker(m_lock);

  mp_controller.reset();
}

void GOGuiOrgan::OnMidiEvent(const GOMidiEvent &event) {
  GOMutexLocker locker(m_lock);

  if (m_OrganFileReady && mp_controller)
    mp_controller->ProcessMidi(event);
}

wxString GOGuiOrgan::LoadOrgan(
  const GOOrgan &organ,
  const wxString &cmb,
  bool isGuiOnly,
  GOProgressMonitor &monitor) {
  CloseOrgan();
  mp_controller.emplace(r_config, *this);

  wxString error = mp_controller->Load(organ, cmb, isGuiOnly, monitor);

  if (error.IsEmpty()) {
    r_config.AddOrgan(mp_controller->GetOrganInfo());
    r_config.Flush();
    m_OrganFileReady = true;
    m_listener.SetCallback(this);
    if (!cmb.IsEmpty())
      mp_controller->SetOrganModified();
  } else {
    wxLogError(wxT("%s\n"), error.c_str());
    CloseOrgan();
  }
  return error;
}

bool GOGuiOrgan::UpdateCache(bool compress, GOProgressMonitor &monitor) {
  return mp_controller ? mp_controller->UpdateCache(compress, monitor) : false;
}
