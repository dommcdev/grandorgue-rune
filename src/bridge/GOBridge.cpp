/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOBridge.h"

#include <chrono>
#include <cstdio>
#include <future>

#include <wx/app.h>
#include <wx/filename.h>
#include <wx/init.h>
#include <wx/intl.h>
#include <wx/log.h>
#include <wx/thread.h>

#include "archive/GOArchiveManager.h"
#include "combinations/model/GOCombinationElement.h"
#include "config/GOConfig.h"
#include "files/GOStdFileName.h"
#include "gui/GOGuiOrgan.h"
#include "gui/panels/GOGUIPanel.h"
#include "loader/cache/GOCacheCleaner.h"
#include "midi/GOMidiSystem.h"
#include "midi/events/GOMidiEvent.h"
#include "midi/objects/GOMidiObject.h"
#include "midi/objects/GOMidiPlayingObject.h"
#include "sound/GOSoundSystem.h"

#include "GOBridgeMidiLearn.h"
#include "GOOrgan.h"
#include "GOOrganController.h"
#include "GOStdPath.h"
#include "config/GORegisteredOrgan.h"
#include "go_path.h"

/* The engine thread's wx application: a console one, as nothing is drawn. */
class GOBridgeApp : public wxAppConsole {
public:
  bool OnInit() override { return true; }
};

/* Forwards wx log messages to the interface, and to stderr. */
class GOBridgeLog : public wxLog {
private:
  GOBridge &r_bridge;

protected:
  void DoLogTextAtLevel(wxLogLevel level, const wxString &msg) override {
    const wxString levelName = level <= wxLOG_Error ? wxT("error")
      : level == wxLOG_Warning                      ? wxT("warning")
      : level <= wxLOG_Info                         ? wxT("info")
                                                    : wxT("debug");

    fprintf(
      stderr,
      "[engine %s] %s\n",
      (const char *)levelName.utf8_str(),
      (const char *)msg.utf8_str());
    if (level <= wxLOG_Info)
      r_bridge.Log(levelName, msg);
  }

public:
  explicit GOBridgeLog(GOBridge &bridge) : r_bridge(bridge) {}
};

static wxString from_utf8(const std::string &str) {
  return wxString::FromUTF8(str.c_str());
}

static std::string to_utf8(const wxString &str) {
  return std::string(str.utf8_str());
}

static int64_t now_ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
           std::chrono::steady_clock::now().time_since_epoch())
    .count();
}

GOBridge::GOBridge(json options, WakeFunction fWake, void *pWakeData)
  : m_options(std::move(options)), f_wake(fWake), p_WakeData(pWakeData) {}

GOBridge::~GOBridge() { Stop(); }

bool GOBridge::Start() {
  std::promise<bool> started;
  std::future<bool> isStarted = started.get_future();

  m_thread = std::thread([this, &started] { ThreadMain(started); });

  const bool isOk = isStarted.get();

  if (!isOk && m_thread.joinable())
    m_thread.join();
  return isOk;
}

void GOBridge::ThreadMain(std::promise<bool> &started) {
  wxApp::SetInstance(new GOBridgeApp());

  int argc = 0;
  char **argv = nullptr;
  bool isOk = wxEntryStart(argc, argv);

  if (isOk) {
    wxTheApp->SetAppName(wxT("GrandOrgue"));
    wxTheApp->SetClassName(wxT("GrandOrgue"));
    wxTheApp->SetVendorName(wxT("Our Organ"));
    // Running from here on: Init() already queues work (notifications) for
    // the event loop it is about to start
    m_IsRunning = true;
    isOk = wxTheApp->CallOnInit() && Init();
  }
  m_IsRunning = isOk;
  started.set_value(isOk);
  if (isOk) {
    wxTheApp->OnRun();
    Shutdown();
    wxTheApp->OnExit();
  }
  if (wxTheApp)
    wxEntryCleanup();
}

bool GOBridge::Init() {
  delete wxLog::SetActiveTarget(new GOBridgeLog(*this));
  wxLog::SetLogLevel(wxLOG_Info);

  const std::string instance = m_options.value("instance", std::string());
  const std::string configFile = m_options.value("config", std::string());

  m_IsGuiOnly = m_options.value("guiOnly", false);
  // Before the configuration loads: it sets wxStandardPaths' XDG file layout
  GOStdPath::InitLocaleDir();
  mo_config = std::make_unique<GOConfig>(
    instance.empty() ? std::string() : "-" + instance, configFile);
  mo_config->Load();

  mo_SoundSystem = std::make_unique<GOSoundSystem>(*mo_config);
  mo_SoundSystem->SetCloseListener(this);
  mo_MidiSystem = std::make_unique<GOMidiSystem>(*mo_config);
  mo_organ = std::make_unique<GOGuiOrgan>(*mo_config, *mo_MidiSystem);
  mo_organ->SetOnControlChanged(
    [this](GOGUIPanel &panel, GOGUIControl &control) {
      OnControlChanged(panel, control);
    });
  GOUiNotifier::Set(this);

  m_MidiListener.Register(mo_MidiSystem.get());

  // As GOAppWindow::Init: open audio and MIDI, noting what needs attention.
  // Audio errors are kept (m_SoundError, in the state) rather than shown in a
  // message box each time the audio reopens: the interface shows them in the
  // audio settings and the status bar for as long as the audio stays closed
  mo_SoundSystem->SetLogSoundErrorMessages(false);

  const bool isSoundOk = EnsureSoundMidiOpen();

  if (!isSoundOk)
    m_StartupReasons.push_back(
      {{"page", "audio"}, {"message", to_utf8(m_SoundError)}});
  else if (
    !mo_MidiSystem->HasActiveDevice() && mo_config->IsToCheckMidiOnStart())
    m_StartupReasons.push_back(
      {{"page", "midi"},
       {"message", to_utf8(_("No active MIDI input devices"))}});

  RegisterOrganPackages();
  mo_config->RemoveInvalidTmpOrgans();

  m_MidiListener.SetCallback(this);

  GOCacheCleaner cleaner(*mo_config);

  cleaner.Cleanup();
  return true;
}

void GOBridge::RegisterOrganPackages() {
  GOArchiveManager manager(*mo_config, mo_config->OrganCachePath());
  const wxString organPath = mo_config->OrganPath();
  const wxString packagePath = mo_config->OrganPackagePath();
  const wxString dirs[] = {
    mo_config->GetPackageDirectory(),
    organPath,
    packagePath != organPath ? packagePath : wxString(),
  };

  for (const wxString &dir : dirs)
    if (!dir.IsEmpty() && wxFileName::DirExists(dir))
      manager.RegisterPackageDirectory(dir);
  mo_config->AddOrgansFromArchives();
}

void GOBridge::Shutdown() {
  m_MidiListener.SetCallback(nullptr);
  mo_MidiLearn.reset();
  CloseOrgan();
  EnsureSoundMidiClosed();
  GOUiNotifier::Set(nullptr);
  mo_organ.reset();
  m_MidiListener.Unregister();
  mo_MidiSystem.reset();
  mo_SoundSystem.reset();
  if (mo_config)
    mo_config->Flush();
  mo_config.reset();
  delete wxLog::SetActiveTarget(nullptr);
}

void GOBridge::Stop() {
  if (m_IsRunning.exchange(false)) {
    m_IsCancelled = true;
    // wake any question the engine waits on, then end its event loop
    {
      std::lock_guard<std::mutex> lock(m_QuestionsLock);

      for (uint32_t id = 1; id <= m_LastQuestionId; id++)
        m_answers.emplace(id, -1);
    }
    m_QuestionAnswered.notify_all();
    wxTheApp->CallAfter([] { wxTheApp->ExitMainLoop(); });
  }
  if (m_thread.joinable())
    m_thread.join();
}

bool GOBridge::IsEngineThread() const {
  return std::this_thread::get_id() == m_thread.get_id();
}

void GOBridge::RunSync(const std::function<void()> &fn) {
  if (IsEngineThread())
    fn();
  else if (m_IsRunning) {
    std::promise<void> done;
    std::future<void> isDone = done.get_future();

    wxTheApp->CallAfter([&fn, &done] {
      try {
        fn();
      } catch (...) {
        done.set_exception(std::current_exception());
        return;
      }
      done.set_value();
    });
    isDone.get();
  }
}

void GOBridge::RunAsync(std::function<void()> fn) {
  if (m_IsRunning)
    wxTheApp->CallAfter(std::move(fn));
}

json GOBridge::Call(const json &request) {
  json answer;

  if (m_IsBusy && !request.value("wait", false))
    answer = {{"busy", true}};
  else if (!m_IsRunning)
    answer = {{"error", "the engine is not running"}};
  else
    RunSync([this, &request, &answer] { answer = Dispatch(request); });
  return answer;
}

void GOBridge::Post(json request) {
  RunAsync([this, request = std::move(request)] {
    json answer = Dispatch(request);

    if (answer.is_object() && answer.contains("error"))
      Log(wxT("error"), from_utf8(answer["error"].get<std::string>()));
  });
}

void GOBridge::Emit(json event) {
  bool isFirst;
  {
    std::lock_guard<std::mutex> lock(m_EventsLock);

    isFirst = m_events.empty();
    m_events.push_back(std::move(event));
  }
  if (isFirst && f_wake)
    f_wake(p_WakeData);
}

json GOBridge::TakeEvents() {
  json events = json::array();
  std::lock_guard<std::mutex> lock(m_EventsLock);

  std::swap(events, m_events);
  return events;
}

void GOBridge::Log(const wxString &level, const wxString &message) {
  Emit(
    {{"type", "log"},
     {"level", to_utf8(level)},
     {"message", to_utf8(message)},
     {"time", (int64_t)wxGetUTCTimeMillis().GetValue()}});
}

void GOBridge::MarkStateDirty() {
  m_IsStateDirty = true;
  ScheduleFlush();
}

void GOBridge::ScheduleFlush() {
  if (!m_IsFlushScheduled) {
    m_IsFlushScheduled = true;
    RunAsync([this] { Flush(); });
  }
}

/* Implemented in GOBridgePanels.cpp */
json go_panel_controls_json(
  GOGUIPanel &panel, const std::set<GOGUIControl *> &controls);

void GOBridge::Flush() {
  m_IsFlushScheduled = false;
  if (!m_DirtyControls.empty() && mo_organ) {
    for (auto &[panelI, controls] : m_DirtyControls)
      if (panelI < mo_organ->GetPanelCount()) {
        GOGUIPanel &panel = *mo_organ->GetPanel(panelI);
        json event = go_panel_controls_json(panel, controls);

        event["type"] = "panel";
        event["panel"] = panelI;
        Emit(std::move(event));
      }
    m_DirtyControls.clear();
  }
  if (m_IsStopsDirty) {
    m_IsStopsDirty = false;
    Emit({{"type", "stops"}});
  }
  if (m_IsStateDirty) {
    m_IsStateDirty = false;

    json state = BuildState();

    state["type"] = "state";
    Emit(std::move(state));
  }
}

void GOBridge::ControlChanged(GOControl *pControl) {
  if (!m_IsStopsDirty && dynamic_cast<GOCombinationElement *>(pControl)) {
    m_IsStopsDirty = true;
    ScheduleFlush();
  }
}

void GOBridge::OnControlChanged(GOGUIPanel &panel, GOGUIControl &control) {
  if (mo_organ)
    for (unsigned n = mo_organ->GetPanelCount(), i = 0; i < n; i++)
      if (mo_organ->GetPanel(i) == &panel) {
        m_DirtyControls[i].insert(&control);
        ScheduleFlush();
        break;
      }
}

/* --- answers from the interface --- */

void GOBridge::Answer(uint32_t questionId, int answer) {
  {
    std::lock_guard<std::mutex> lock(m_QuestionsLock);

    m_answers[questionId] = answer;
  }
  m_QuestionAnswered.notify_all();
}

/* --- GOUiNotifier --- */

static const char *style_name(long style) {
  return (style & wxICON_ERROR) ? "error"
    : (style & wxICON_WARNING)  ? "warning"
                                : "info";
}

void GOBridge::ShowMessage(
  long style, const wxString &title, const wxString &text) {
  Emit(
    {{"type", "message"},
     {"style", style_name(style)},
     {"title", to_utf8(title)},
     {"text", to_utf8(text)}});
}

void GOBridge::AskRenameFile(
  const wxString &file, const wxString &directory, const wxString &filter) {
  Emit(
    {{"type", "renameFile"},
     {"file", to_utf8(file)},
     {"directory", to_utf8(directory)},
     {"filter", to_utf8(filter)}});
}

bool GOBridge::AskYesNo(
  const wxString &title, const wxString &text, bool defaultAnswer) {
  uint32_t id;
  {
    std::lock_guard<std::mutex> lock(m_QuestionsLock);

    id = ++m_LastQuestionId;
  }
  Emit(
    {{"type", "question"},
     {"id", id},
     {"title", to_utf8(title)},
     {"text", to_utf8(text)},
     {"default", defaultAnswer}});

  std::unique_lock<std::mutex> lock(m_QuestionsLock);

  m_QuestionAnswered.wait(lock, [this, id] { return m_answers.count(id) > 0; });

  const int answer = m_answers[id];

  m_answers.erase(id);
  return answer < 0 ? defaultAnswer : answer != 0;
}

void GOBridge::OnSetterPositionChanged(int position) { MarkStateDirty(); }

void GOBridge::OnTransposeChanged(int transpose) { MarkStateDirty(); }

void GOBridge::OnSetterActiveChanged(bool isActive) { MarkStateDirty(); }

void GOBridge::OnRequestPanic() {
  RunAsync([this] { Panic(); });
}

void GOBridge::OnRequestExit() { Emit({{"type", "exitRequested"}}); }

/* --- sound, MIDI and the organ's lifecycle (as GOAppWindow did) --- */

void GOBridge::OnBeforeSoundClose() { EnsureOrganStopped(); }

bool GOBridge::EnsureSoundMidiOpen() {
  const bool wasOpen = mo_SoundSystem->IsOpen();
  const bool isOpen = mo_SoundSystem->AssureSoundIsOpen();

  if (!wasOpen && isOpen)
    mo_MidiSystem->Open();
  m_SoundError = isOpen ? wxString() : mo_SoundSystem->getLastErrorMessage();
  MarkStateDirty();
  return isOpen;
}

void GOBridge::EnsureSoundMidiClosed() {
  if (mo_SoundSystem)
    mo_SoundSystem->AssureSoundIsClosed();
  MarkStateDirty();
}

void GOBridge::EnsureOrganStartedIfReady() {
  if (
    p_controller && mo_SoundSystem->IsOpen() && !p_controller->IsOrganStarted())
    p_controller->StartOrgan(*mo_SoundSystem, *mo_MidiSystem);
  MarkStateDirty();
}

void GOBridge::EnsureOrganStopped() {
  if (p_controller && p_controller->IsOrganStarted())
    p_controller->StopOrgan(*mo_SoundSystem);
}

void GOBridge::Panic() {
  // EnsureOrganStopped() runs from OnBeforeSoundClose()
  EnsureSoundMidiClosed();
  EnsureSoundMidiOpen();
  EnsureOrganStartedIfReady();
}

void GOBridge::CloseOrgan() {
  if (mo_organ && p_controller) {
    EnsureOrganStopped();
    {
      std::lock_guard<std::mutex> lock(m_MeterLock);

      p_MeterOrgan = nullptr;
    }
    p_controller->SetModificationListener(nullptr);
    p_controller->UnRegisterControlChangedHandler(this);
    p_controller = nullptr;
    m_DirtyControls.clear();
    mo_organ->CloseOrgan();
    Emit({{"type", "organClosed"}});
    MarkStateDirty();
  }
}

void GOBridge::LoadOrgan(const GOOrgan &organ, const wxString &cmb) {
  // stop the old organ and hide it from the meters before it is replaced
  EnsureOrganStopped();
  {
    std::lock_guard<std::mutex> lock(m_MeterLock);

    p_MeterOrgan = nullptr;
  }
  if (p_controller) {
    p_controller->SetModificationListener(nullptr);
    p_controller->UnRegisterControlChangedHandler(this);
  }
  p_controller = nullptr;
  m_DirtyControls.clear();
  m_IsCancelled = false;
  m_IsBusy = true;
  m_ProgressTitle = organ.GetChurchName();
  Emit(
    {{"type", "loadStarted"},
     {"name", to_utf8(organ.GetChurchName())},
     {"path", to_utf8(organ.GetODFPath())}});

  wxString error;

  try {
    error = mo_organ->LoadOrgan(organ, cmb, m_IsGuiOnly, *this);
  } catch (const std::exception &e) {
    error = wxString::FromUTF8(e.what());
    mo_organ->CloseOrgan();
  } catch (const wxString &e) {
    error = e;
    mo_organ->CloseOrgan();
  }
  m_IsBusy = false;

  if (error.IsEmpty()) {
    p_controller = mo_organ->GetOrganController();
    p_controller->SetModificationListener(this);
    p_controller->RegisterControlChangedHandler(this);
    {
      std::lock_guard<std::mutex> lock(m_MeterLock);

      p_MeterOrgan = p_controller;
    }
    EnsureOrganStartedIfReady();
    Emit({{"type", "organLoaded"}});
  } else
    Emit({{"type", "loadFailed"}, {"error", to_utf8(error)}});
  MarkStateDirty();
}

void GOBridge::LoadFile(const wxString &path) {
  wxFileName name(path);

  if (name.GetExt().Lower() == wxT("orgue")) {
    GOArchiveManager manager(*mo_config, mo_config->OrganCachePath());
    const wxString error = manager.InstallPackage(path);

    if (error.IsEmpty()) {
      mo_config->Flush();

      std::vector<const GOOrgan *> organs = mo_config->GetLRUOrganList();

      if (!organs.empty())
        LoadOrgan(*organs[0]);
    } else
      ShowMessage(wxICON_ERROR, _("Install organ package"), error);
  } else
    LoadOrgan(GOOrgan(path));
}

bool GOBridge::UpdateCache() {
  bool isOk = false;

  if (mo_organ && p_controller) {
    m_IsCancelled = false;
    m_IsBusy = true;
    isOk = mo_organ->UpdateCache(mo_config->CompressCache(), *this);
    m_IsBusy = false;
    Emit({{"type", "progressDone"}});
    MarkStateDirty();
  }
  return isOk;
}

/* --- GOProgressMonitor: progress events, at most 20 a second --- */

void GOBridge::Setup(long max, const wxString &title, const wxString &msg) {
  m_ProgressTitle = title;
  m_ProgressMax = max;
  m_LastProgressMs = 0;
  Update(0, msg);
}

void GOBridge::Reset(long max, const wxString &msg) {
  m_ProgressMax = max;
  m_LastProgressMs = 0;
  Update(0, msg);
}

bool GOBridge::Update(unsigned value, const wxString &msg) {
  const int64_t now = now_ms();

  if (now - m_LastProgressMs >= 50) {
    m_LastProgressMs = now;
    Emit(
      {{"type", "progress"},
       {"title", to_utf8(m_ProgressTitle)},
       {"message", to_utf8(msg)},
       {"value", value},
       {"max", m_ProgressMax}});
  }
  return !m_IsCancelled;
}

/* --- GOModificationListener --- */

void GOBridge::OnIsModifiedChanged(bool modified) { MarkStateDirty(); }

/* --- MIDI the organ doesn't handle itself --- */

void GOBridge::SetMidiLearn(std::unique_ptr<GOMidiLearn> oLearn) {
  mo_MidiLearn = std::move(oLearn);
}

json GOBridge::GetMidiActivity() {
  std::map<unsigned, uint32_t> counts;
  json devices = json::object();

  {
    std::lock_guard<std::mutex> lock(m_MidiActivityLock);

    counts = m_MidiDeviceEventCounts;
  }
  for (const auto &[deviceId, nEvents] : counts) {
    const wxString name
      = mo_MidiSystem->GetMidiMap().GetDeviceLogicalNameById(deviceId);

    devices[to_utf8(name)] = nEvents;
  }
  return {{"count", (unsigned)m_MidiEventCount}, {"devices", devices}};
}

void GOBridge::OnMidiEvent(const GOMidiEvent &event) {
  m_MidiEventCount++;
  {
    std::lock_guard<std::mutex> lock(m_MidiActivityLock);

    m_MidiDeviceEventCounts[event.GetDevice()]++;
  }
  if (m_IsMidiMonitor)
    Emit(
      {{"type", "midi"},
       {"text", to_utf8(event.ToString(mo_MidiSystem->GetMidiMap()))}});
  if (mo_MidiLearn)
    mo_MidiLearn->OnMidiEvent(event);
  if (event.IsAllowedToReload())
    for (GOOrgan *pOrgan : mo_config->GetOrganList()) {
      GORegisteredOrgan *pRegistered
        = dynamic_cast<GORegisteredOrgan *>(pOrgan);

      if (
        pRegistered && pRegistered->Match(event)
        && pRegistered->IsUsable(*mo_config)) {
        const GOOrgan organ(*pRegistered);

        RunAsync([this, organ] { LoadOrgan(organ); });
        break;
      }
    }
}

/* --- reads that don't wait for the engine thread --- */

size_t GOBridge::Meters(
  float *out, size_t capacity, uint32_t *outResetGeneration) {
  size_t n = 0;
  {
    std::lock_guard<std::mutex> lock(m_MeterLock);

    if (p_MeterOrgan) {
      const std::vector<float> values = p_MeterOrgan->GetMeterInfo();

      n = std::min(capacity, values.size());
      std::copy(values.begin(), values.begin() + n, out);
    }
  }
  if (outResetGeneration)
    *outResetGeneration
      = mo_SoundSystem ? mo_SoundSystem->GetMeterResetGeneration() : 0;
  return n;
}

std::vector<uint8_t> GOBridge::Image(
  uint32_t id, uint32_t &outWidth, uint32_t &outHeight) {
  std::vector<uint8_t> pixels;

  outWidth = 0;
  outHeight = 0;
  RunSync([&] {
    if (mo_organ && mo_organ->HasImageCache()) {
      const GOImage *pImage = mo_organ->GetImageCache().GetImage(id);

      if (pImage) {
        pixels = pImage->m_Rgba;
        outWidth = pImage->m_Width;
        outHeight = pImage->m_Height;
      }
    }
  });
  return pixels;
}

/* --- MIDI object numbering --- */

int GOBridge::FindMidiObject(const GOMidiObject *pObject) {
  int id = -1;

  if (p_controller) {
    const auto &objects = p_controller->GetMidiObjects();

    for (unsigned n = objects.size(), i = 0; i < n; i++)
      if (static_cast<const GOMidiObject *>(objects[i]) == pObject) {
        id = i;
        break;
      }
  }
  return id;
}

GOMidiObject *GOBridge::GetMidiObject(int id) {
  GOMidiObject *pObject = nullptr;

  if (p_controller && id >= 0) {
    const auto &objects = p_controller->GetMidiObjects();

    if ((unsigned)id < objects.size())
      pObject = objects[id];
  }
  return pObject;
}
