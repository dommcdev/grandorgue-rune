/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestHauptwerkLoading.h"

#include <cstdlib>
#include <sstream>

#include <wx/log.h>

#include "config/GOConfig.h"
#include "loader/GOCacheObjectDistributor.h"
#include "loader/GOLoadThread.h"
#include "loader/GOLoadWorker.h"
#include "loader/GOProgressMonitor.h"
#include "model/GOCacheObject.h"
#include "model/GOManual.h"
#include "model/GORank.h"

#include "GOOrgan.h"
#include "GOOrganController.h"
#include "ptrvector.h"

namespace {

class SilentProgressMonitor : public GOProgressMonitor {
public:
  void Setup(long max, const wxString &title, const wxString &msg) override {}
  void Reset(long max, const wxString &msg) override {}
  bool Update(unsigned value, const wxString &msg) override { return true; }
};

/** Collects the warnings and the errors logged while loading */
class CollectingLog : public wxLog {
private:
  std::vector<std::string> &r_warnings;
  std::vector<std::string> &r_errors;

protected:
  void DoLogTextAtLevel(wxLogLevel level, const wxString &msg) override {
    if (level <= wxLOG_Error)
      r_errors.push_back(msg.ToStdString(wxConvUTF8));
    else if (level == wxLOG_Warning)
      r_warnings.push_back(msg.ToStdString(wxConvUTF8));
  }

public:
  CollectingLog(
    std::vector<std::string> &warnings, std::vector<std::string> &errors)
    : r_warnings(warnings), r_errors(errors) {}
};

/** Gives access to the protected ResolveReferences() */
class TestController : public GOOrganController {
public:
  explicit TestController(GOConfig &config) : GOOrganController(config) {}

  using GOEventDistributor::ResolveReferences;
};

} // namespace

std::string GOTestHauptwerkLoading::Result::ToString() const {
  std::ostringstream str;

  str << nManuals << " manuals, " << nStops << " stops, " << nCouplers
      << " couplers, " << nRanks << " ranks, " << nPipes << " pipes, "
      << nSwitches << " switches, " << nTremulants << " tremulants, "
      << nEnclosures << " enclosures, " << nWindchests << " windchests, "
      << nCacheObjects << " cache objects, " << objectErrors.size()
      << " object load errors, " << warnings.size() << " logged warnings, "
      << errors.size() << " logged errors";
  return str.str();
}

void GOTestHauptwerkLoading::loadOrgan(
  const wxString &odfPath,
  const wxString &workDir,
  unsigned nThreads,
  Result &outResult) {
  // a non-existing config file: Load() initialises the defaults, among them
  // the initial MIDI objects needed by the manuals and the enclosures
  GOConfig config(
    "GOTestHauptwerkLoading",
    (workDir + wxT("/GOTestHauptwerkLoading.conf")).ToStdString());
  CollectingLog log(outResult.warnings, outResult.errors);
  wxLog *const pOldLog = wxLog::SetActiveTarget(&log);
  SilentProgressMonitor monitor;

  outResult = Result();
  {
    // GOConfig::Load() creates the default GrandOrgue directories in the
    // documents directory: keep them in the work directory
    const char *home = std::getenv("HOME");
    const std::string savedHome = home ? home : "";

    setenv("HOME", workDir.ToStdString().c_str(), 1);
    config.Load();
    if (home)
      setenv("HOME", savedHome.c_str(), 1);
    else
      unsetenv("HOME");
  }
  config.OrganSettingsPath(workDir);
  config.OrganCachePath(workDir);
  {
    TestController controller(config);

    // GUI only: the panels are not loaded without the GUI, and the samples
    // are loaded below without the message boxes of LoadObjects()
    outResult.loadError
      = controller.Load(GOOrgan(odfPath), wxEmptyString, true, monitor);
    if (outResult.loadError.IsEmpty()) {
      controller.ResolveReferences();

      const GOFileStore &fileStore = controller.GetFileStore();
      GOMemoryPool &pool = controller.GetMemoryPool();
      GOCacheObjectDistributor distributor(controller.GetCacheObjects());
      GOLoadWorker worker(fileStore, pool, distributor);
      ptr_vector<GOLoadThread> threads;
      GOCacheObject *pObj = nullptr;

      for (unsigned threadI = 0; threadI < nThreads; threadI++)
        threads.push_back(new GOLoadThread(fileStore, pool, distributor));
      for (GOLoadThread *pThread : threads)
        pThread->Run();
      while (worker.LoadNextObject(pObj))
        ;
      worker.WereExceptions();
      for (GOLoadThread *pThread : threads)
        pThread->CheckExceptions();

      for (GOCacheObject *pCacheObj : controller.GetCacheObjects()) {
        outResult.nCacheObjects++;
        if (!pCacheObj->IsReady())
          outResult.objectErrors.push_back(
            (pCacheObj->GetLoadTitle() + wxT(": ") + pCacheObj->GetLoadError())
              .ToStdString(wxConvUTF8));
      }

      for (unsigned n = controller.GetODFManualCount(),
                    manualI = controller.GetFirstManualIndex();
           manualI < n;
           manualI++) {
        GOManual *pManual = controller.GetManual(manualI);

        outResult.nManuals++;
        outResult.nStops += pManual->GetStopCount();
        outResult.nCouplers += pManual->GetODFCouplerCount();
      }
      outResult.nRanks = controller.GetODFRankCount();
      for (unsigned rankI = 0; rankI < outResult.nRanks; rankI++)
        outResult.nPipes += controller.GetRank(rankI)->GetPipeCount();
      outResult.nSwitches = controller.GetSwitchCount();
      outResult.nTremulants = controller.GetTremulantCount();
      outResult.nEnclosures = controller.GetODFEnclosureCount();
      outResult.nWindchests = controller.GetWindchestCount();
    }
    controller.Clear();
  }
  wxLog::SetActiveTarget(pOldLog);
}
