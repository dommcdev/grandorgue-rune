/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTHAUPTWERKLOADING_H
#define GOTESTHAUPTWERKLOADING_H

#include <string>
#include <vector>

#include <wx/string.h>

/**
 * Loads an organ (usually a Hauptwerk organ definition) headlessly through
 * the real loader: GOOrganController::Load() without the GUI, then the
 * samples of all the cache objects with the same workers as
 * GOOrganController::LoadObjects() (which can't be used without a GUI because
 * of its message boxes).
 */
class GOTestHauptwerkLoading {
public:
  /** The result of loading an organ */
  struct Result {
    /** the error returned by GOOrganController::Load(), empty if none */
    wxString loadError;
    unsigned nManuals = 0;
    unsigned nStops = 0;
    unsigned nCouplers = 0;
    unsigned nRanks = 0;
    unsigned nPipes = 0;
    unsigned nSwitches = 0;
    unsigned nTremulants = 0;
    unsigned nEnclosures = 0;
    unsigned nWindchests = 0;
    unsigned nCacheObjects = 0;
    /** the load errors of the cache objects not loaded */
    std::vector<std::string> objectErrors;
    /** the warnings logged while loading */
    std::vector<std::string> warnings;
    /** the errors logged while loading */
    std::vector<std::string> errors;

    /** @return the counts as a text */
    std::string ToString() const;
  };

  /**
   * Loads an organ
   * @param odfPath the path of the organ definition file
   * @param workDir a writable directory for the settings and the cache
   * @param nThreads the number of the additional sample loading threads
   * @param outResult receives the counts and the problems
   */
  static void loadOrgan(
    const wxString &odfPath,
    const wxString &workDir,
    unsigned nThreads,
    Result &outResult);
};

#endif /* GOTESTHAUPTWERKLOADING_H */
