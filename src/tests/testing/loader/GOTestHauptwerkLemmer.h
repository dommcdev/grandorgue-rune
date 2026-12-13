/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTHAUPTWERKLEMMER_H
#define GOTESTHAUPTWERKLEMMER_H

#include <string>

#include "GOTest.h"

/**
 * Loads a real Hauptwerk sample set end to end (the organ definition
 * conversion and the loading of all the samples) if it is installed: the
 * file given by the environment variable GO_TEST_HAUPTWERK_ODF or, by default,
 * the free AVO Lemmer sample set in
 * ~/programs/GrandOrgue/Organs/Hauptwerk/Lemmer. The test is skipped if the
 * file does not exist. The sample sets are not part of the repository.
 */
class GOTestHauptwerkLemmer : public GOTest {
private:
  std::string name = "GOTestHauptwerkLemmer";

  void TestLoadLemmer();

public:
  GOTestHauptwerkLemmer() {}
  void run() override;
  std::string GetName() override { return name; }
};

#endif /* GOTESTHAUPTWERKLEMMER_H */
