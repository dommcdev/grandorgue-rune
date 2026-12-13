/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTHAUPTWERKCONVERTER_H
#define GOTESTHAUPTWERKCONVERTER_H

#include <string>

#include <wx/string.h>

#include "GOTest.h"

/**
 * Tests of GOHauptwerkConverter with a small synthetic Hauptwerk sample set
 * written to a temporary directory: one keyboard per division, a stop with a
 * rank of a few pipes, a coupler, a switch linkage and an enclosure, in the
 * expanded and in the compact Hauptwerk formats.
 */
class GOTestHauptwerkConverter : public GOTest {
private:
  std::string name = "GOTestHauptwerkConverter";
  std::string m_DirTemplate;
  wxString m_dir;

  /** Writes the sample and image files of the synthetic sample set */
  void WriteSampleSetFiles();
  /** @return the path of an organ definition file of the sample set */
  wxString GetOdfPath(const wxString &name) const;

  void TestOdfPath();
  void TestExpandedFormat();
  void TestCompactFormatIsEquivalent();
  void TestCompactFormatDefaults();
  void TestScientificNotation();
  void TestEncryptedSampleSet();
  void TestInvalidFiles();
  void TestCompressedFile();
  void TestLoadInGrandOrgue();

public:
  GOTestHauptwerkConverter() {}
  bool setUp() override;
  bool tearDown() override;
  void run() override;
  std::string GetName() override { return name; }
};

#endif /* GOTESTHAUPTWERKCONVERTER_H */
