/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOBRIDGE_H
#define GOBRIDGE_H

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>
#include <wx/string.h>

#include "control/GOControlChangedHandler.h"
#include "loader/GOProgressMonitor.h"
#include "midi/GOMidiListener.h"
#include "midi/events/GOMidiCallback.h"
#include "modification/GOModificationListener.h"
#include "sound/interfaces/GOSoundCloseListener.h"

#include "GOEvent.h"

class GOConfig;
class GOGUIControl;
class GOGUIPanel;
class GOGuiOrgan;
class GOMidiLearn;
class GOMidiObject;
class GOMidiSystem;
class GOOrgan;
class GOOrganController;
class GOSoundSystem;

using json = nlohmann::json;

/**
 * Hosts the engine for the Rune interface (see go_engine.h).
 *
 * The engine objects live on one thread that runs a wx console event loop,
 * so MIDI input, timers (metronome, MIDI player, recorders) and the
 * interface's requests run there one at a time, as they ran on the wx GUI
 * thread before. The interface reads what changes through events, which
 * the engine queues and announces with the wake callback.
 */
class GOBridge : private GOUiNotifier,
                 private GOSoundCloseListener,
                 private GOMidiCallback,
                 private GOProgressMonitor,
                 private GOModificationListener,
                 private GOControlChangedHandler {
public:
  using WakeFunction = void (*)(void *);

private:
  /* set before the engine thread starts */
  json m_options;
  WakeFunction f_wake;
  void *p_WakeData;

  std::thread m_thread;
  std::atomic<bool> m_IsRunning{false};

  /* the event queue, filled on any thread and drained by the interface */
  std::mutex m_EventsLock;
  json m_events = json::array();

  /* questions waiting for go_answer() */
  std::mutex m_QuestionsLock;
  std::condition_variable m_QuestionAnswered;
  uint32_t m_LastQuestionId = 0;
  std::map<uint32_t, int> m_answers;

  /* a long operation (organ load, cache update) is running */
  std::atomic<bool> m_IsBusy{false};
  std::atomic<bool> m_IsCancelled{false};

  /* the organ whose meters go_meters() reads; guarded by m_MeterLock */
  std::mutex m_MeterLock;
  GOOrganController *p_MeterOrgan = nullptr;

  /* engine-thread objects */
  std::unique_ptr<GOConfig> mo_config;
  std::unique_ptr<GOSoundSystem> mo_SoundSystem;
  std::unique_ptr<GOMidiSystem> mo_MidiSystem;
  std::unique_ptr<GOGuiOrgan> mo_organ;
  GOOrganController *p_controller = nullptr;
  GOMidiListener m_MidiListener;
  std::unique_ptr<GOMidiLearn> mo_MidiLearn;
  bool m_IsGuiOnly = false;
  bool m_IsMidiMonitor = false;
  std::atomic<uint32_t> m_MidiEventCount{0};
  // MIDI events received per device id, for the activity light of each
  // keyboard in the MIDI settings
  std::mutex m_MidiActivityLock;
  std::map<unsigned, uint32_t> m_MidiDeviceEventCounts;
  wxString m_SoundError;
  json m_StartupReasons = json::array();

  /* coalesced notifications, flushed once per pass of the event loop */
  bool m_IsStateDirty = false;
  bool m_IsStopsDirty = false;
  bool m_IsFlushScheduled = false;
  std::map<unsigned, std::set<GOGUIControl *>> m_DirtyControls;

  /* progress throttling */
  wxString m_ProgressTitle;
  long m_ProgressMax = 0;
  int64_t m_LastProgressMs = 0;

  void ThreadMain(std::promise<bool> &started);
  bool Init();
  void Shutdown();

  /* the interface's requests (GOBridgeCommands.cpp) */
  json Dispatch(const json &request);

  /* GOUiNotifier */
  void ShowMessage(
    long style, const wxString &title, const wxString &text) override;
  void AskRenameFile(
    const wxString &file,
    const wxString &directory,
    const wxString &filter) override;
  bool AskYesNo(
    const wxString &title, const wxString &text, bool defaultAnswer) override;
  void OnSetterPositionChanged(int position) override;
  void OnTransposeChanged(int transpose) override;
  void OnSetterActiveChanged(bool isActive) override;
  void OnRequestPanic() override;
  void OnRequestExit() override;

  /* GOSoundCloseListener */
  void OnBeforeSoundClose() override;

  /* GOMidiCallback: monitor, reload-by-MIDI, learning */
  void OnMidiEvent(const GOMidiEvent &event) override;

  /* GOProgressMonitor */
  void Setup(long max, const wxString &title, const wxString &msg) override;
  void Reset(long max, const wxString &msg) override;
  bool Update(unsigned value, const wxString &msg) override;

  /* GOModificationListener */
  void OnIsModifiedChanged(bool modified) override;

  /* GOControlChangedHandler: notices the stops changing */
  void ControlChanged(GOControl *pControl) override;

  void OnControlChanged(GOGUIPanel &panel, GOGUIControl &control);
  void ScheduleFlush();
  void Flush();

public:
  GOBridge(json options, WakeFunction fWake, void *pWakeData);
  ~GOBridge();

  /** Starts the engine thread and waits until it is ready. */
  bool Start();
  /** Stops the engine thread; the organ is closed without saving. */
  void Stop();

  /** Runs fn on the engine thread and waits for it. */
  void RunSync(const std::function<void()> &fn);
  /** Runs fn on the engine thread later. */
  void RunAsync(std::function<void()> fn);
  bool IsEngineThread() const;

  json Call(const json &request);
  void Post(json request);
  json TakeEvents();
  void Answer(uint32_t questionId, int answer);
  void Cancel() { m_IsCancelled = true; }
  size_t Meters(float *out, size_t capacity, uint32_t *outResetGeneration);
  std::vector<uint8_t> Image(
    uint32_t id, uint32_t &outWidth, uint32_t &outHeight);

  /* for the command handlers, on the engine thread */

  /** Queues an event for the interface and wakes it. Any thread. */
  void Emit(json event);
  /** Marks the overall state changed; a "state" event follows. */
  void MarkStateDirty();
  void Log(const wxString &level, const wxString &message);

  GOConfig &GetConfig() { return *mo_config; }
  GOSoundSystem &GetSoundSystem() { return *mo_SoundSystem; }
  GOMidiSystem &GetMidiSystem() { return *mo_MidiSystem; }
  GOGuiOrgan *GetOrgan() { return mo_organ.get(); }
  GOOrganController *GetController() { return p_controller; }
  GOMidiLearn *GetMidiLearn() { return mo_MidiLearn.get(); }
  void SetMidiLearn(std::unique_ptr<GOMidiLearn> oLearn);
  bool IsMidiMonitor() const { return m_IsMidiMonitor; }
  void SetMidiMonitor(bool isOn) { m_IsMidiMonitor = isOn; }
  uint32_t GetMidiEventCount() const { return m_MidiEventCount; }
  /** {"count": all events, "devices": {logical name: events}} */
  json GetMidiActivity();

  bool EnsureSoundMidiOpen();
  void EnsureSoundMidiClosed();
  void EnsureOrganStartedIfReady();
  void EnsureOrganStopped();
  void Panic();

  /** Loads an organ (or installs and loads an .orgue package). */
  void LoadOrgan(const GOOrgan &organ, const wxString &cmb = wxEmptyString);
  void LoadFile(const wxString &path);
  /** Closes the organ without saving. */
  void CloseOrgan();
  bool UpdateCache();
  /**
   * Adds the organ packages (.orgue) in the program's resources, the organs
   * folder and the packages folder to the organ list. Folders that don't
   * exist are passed over.
   */
  void RegisterOrganPackages();

  /** Builds the overall state the "state" event and command carry. */
  json BuildState();
  /** @return the MIDI object's number in the organ, or -1 */
  int FindMidiObject(const GOMidiObject *pObject);
  /** @return the MIDI object numbered id in the loaded organ, or nullptr */
  GOMidiObject *GetMidiObject(int id);
};

#endif /* GOBRIDGE_H */
