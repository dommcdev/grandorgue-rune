/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestHauptwerkLemmer.h"

#include <cstdlib>
#include <filesystem>
#include <iostream>

#include <wx/filefn.h>
#include <wx/filename.h>
#include <wx/utils.h>

#include "GOTestHauptwerkLoading.h"
#include "GOTestScope.h"

static const char *const ENV_ODF = "GO_TEST_HAUPTWERK_ODF";

void GOTestHauptwerkLemmer::run() { GO_RUN_TEST(TestLoadLemmer()) }

void GOTestHauptwerkLemmer::TestLoadLemmer() {
  const char *envOdfPath = std::getenv(ENV_ODF);
  const wxString odfPath = envOdfPath ? wxString::FromUTF8(envOdfPath)
                                      : wxGetHomeDir()
      + wxT("/programs/GrandOrgue/Organs/Hauptwerk/Lemmer/OrganDefinitions/"
            "Lemmer far.Organ_Hauptwerk_xml");

  if (!wxFileExists(odfPath))
    std::cout << GetName() << ": skipped, " << odfPath.ToStdString()
              << " does not exist (set " << ENV_ODF << ")\n";
  else {
    std::string workDirTemplate = "./GOTestHauptwerkLemmerXXXXXX";
    const wxString workDir = wxString::FromUTF8(mkdtemp(&workDirTemplate[0]));
    GOTestHauptwerkLoading::Result result;

    GOTestHauptwerkLoading::loadOrgan(odfPath, workDir, 8, result);
    std::filesystem::remove_all(workDir.ToStdString());
    std::cout << GetName() << ": " << odfPath.ToStdString() << ": "
              << result.ToString() << "\n";
    for (const std::string &warning : result.warnings)
      std::cout << "  warning: " << warning << "\n";
    for (const std::string &error : result.errors)
      std::cout << "  error: " << error << "\n";
    for (const std::string &error : result.objectErrors)
      std::cout << "  object load error: " << error << "\n";

    GOAssert(
      result.loadError.IsEmpty(),
      "Loading the organ failed: " + result.loadError.ToStdString(wxConvUTF8));
    GOAssert(result.errors.empty(), "Errors were logged while loading");
    GOAssert(result.objectErrors.empty(), "Some objects could not be loaded");
    GOAssert(result.nManuals > 0, "No manual was loaded");
    GOAssert(result.nStops > 0, "No stop was loaded");
    GOAssert(result.nRanks > 0, "No rank was loaded");
    GOAssert(result.nPipes > 0, "No pipe was loaded");
  }
}
