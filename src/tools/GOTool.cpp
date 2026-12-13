/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTool.h"

#include <wx/filename.h>
#include <wx/log.h>

#include "GOStdPath.h"
#include "archive/GOArchiveCreator.h"
#include "config/GOConfigFileWriter.h"
#include "go_defs.h"
#include "loader/hauptwerk/GOHauptwerkConverter.h"
#include "settings/GOSettingDirectory.h"

IMPLEMENT_APP_CONSOLE(GOTool)

const wxCmdLineEntryDesc GOTool::m_cmdLineDesc[] = {
  {wxCMD_LINE_SWITCH,
   wxTRANSLATE("h"),
   wxTRANSLATE("help"),
   wxTRANSLATE("displays help on the command line parameters"),
   wxCMD_LINE_VAL_NONE,
   wxCMD_LINE_OPTION_HELP},
  {wxCMD_LINE_SWITCH,
   wxTRANSLATE("c"),
   wxTRANSLATE("create"),
   wxTRANSLATE("create an organ package"),
   wxCMD_LINE_VAL_NONE,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_SWITCH,
   NULL,
   wxTRANSLATE("hw2go"),
   wxTRANSLATE("convert a Hauptwerk organ definition file into a GrandOrgue "
               "one: --hw2go <in.Organ_Hauptwerk_xml> <out.organ>"),
   wxCMD_LINE_VAL_NONE,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("o"),
   wxTRANSLATE("organ-package"),
   wxTRANSLATE("specify generated organ package filename"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("i"),
   wxTRANSLATE("input-directory"),
   wxTRANSLATE("specify input directory"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("t"),
   wxTRANSLATE("title"),
   wxTRANSLATE("organ package title"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("p1"),
   NULL,
   wxTRANSLATE("depend on organ package"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("p2"),
   NULL,
   wxTRANSLATE("depend on organ package"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("p3"),
   NULL,
   wxTRANSLATE("depend on organ package"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("p4"),
   NULL,
   wxTRANSLATE("depend on organ package"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("p5"),
   NULL,
   wxTRANSLATE("depend on organ package"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("o1"),
   NULL,
   wxTRANSLATE("provide odf-file-name"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("o2"),
   NULL,
   wxTRANSLATE("provide odf-file-name"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("o3"),
   NULL,
   wxTRANSLATE("provide odf-file-name"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("o4"),
   NULL,
   wxTRANSLATE("provide odf-file-name"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("o5"),
   NULL,
   wxTRANSLATE("provide odf-file-name"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("o6"),
   NULL,
   wxTRANSLATE("provide odf-file-name"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("o7"),
   NULL,
   wxTRANSLATE("provide odf-file-name"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("o8"),
   NULL,
   wxTRANSLATE("provide odf-file-name"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("o9"),
   NULL,
   wxTRANSLATE("provide odf-file-name"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION,
   wxTRANSLATE("o10"),
   NULL,
   wxTRANSLATE("provide odf-file-name"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_PARAM,
   NULL,
   NULL,
   wxTRANSLATE("files"),
   wxCMD_LINE_VAL_STRING,
   wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_PARAM_MULTIPLE},
  {wxCMD_LINE_NONE}};

GOTool::GOTool() {}

bool GOTool::OnInit() {
  wxMessageOutput::Set(new wxMessageOutputLog());

  GOStdPath::InitLocaleDir();
  m_locale.Init(wxLANGUAGE_DEFAULT);
  m_locale.AddCatalog(wxT("GrandOrgue"));

  return wxAppConsole::OnInit();
}

void GOTool::OnInitCmdLine(wxCmdLineParser &parser) {
  parser.SetLogo(wxString::Format(_("GrandOrgueTool %s"), wxT(APP_VERSION)));
  parser.SetDesc(m_cmdLineDesc);
}

bool GOTool::OnCmdLineParsed(wxCmdLineParser &parser) {
  if (parser.Found(wxT("c")))
    return CmdLineCreate(parser);
  if (parser.Found(wxT("hw2go")))
    return CmdLineHw2Go(parser);

  wxLogError(_("No function selected"));
  return false;
}

bool GOTool::CmdLineCreate(wxCmdLineParser &parser) {
  wxString organPackage, inputDirectory, title;
  std::vector<wxString> packages, odfs;

  if (!parser.Found(wxT("o"), &organPackage)) {
    wxLogError(_("No output-file specified"));
    return false;
  }
  if (!parser.Found(wxT("i"), &inputDirectory)) {
    wxLogError(_("No input directory specified"));
    return false;
  }
  if (!parser.Found(wxT("t"), &title)) {
    wxLogError(_("No title specified"));
    return false;
  }
  for (unsigned i = 0; i < 5; i++) {
    wxString tmp;
    if (parser.Found(wxString::Format(wxT("p%d"), i + 1), &tmp))
      packages.push_back(tmp);
  }
  for (unsigned i = 0; i < 10; i++) {
    wxString tmp;
    if (parser.Found(wxString::Format(wxT("o%d"), i + 1), &tmp))
      odfs.push_back(tmp);
  }
  if (!CreateOrganPackage(
        organPackage, title, inputDirectory, odfs, packages)) {
    wxLogError(_("organ package creation failed"));
    return false;
  }
  return true;
}

bool GOTool::CmdLineHw2Go(wxCmdLineParser &parser) {
  bool isOk = parser.GetParamCount() == 2;

  if (!isOk)
    wxLogError(_("Usage: --hw2go <in.Organ_Hauptwerk_xml> <out.organ>"));
  else {
    const wxString inPath = parser.GetParam(0);
    const wxString outPath = parser.GetParam(1);
    GOHauptwerkConverter converter;

    try {
      std::string xml;
      wxString hash;

      GOHauptwerkConverter::readOdfFile(inPath, xml, hash);
      converter.Convert(xml, inPath);
    } catch (const wxString &error) {
      wxLogError(wxT("%s"), error);
      isOk = false;
    }
    if (isOk) {
      const GOHauptwerkConverter::OdfContent content = converter.GetContent();
      GOConfigFileWriter writer;
      std::map<wxString, unsigned> nSectionsByType;
      unsigned nPipes = 0;

      for (const auto &section : content) {
        wxString type = section.first;

        while (!type.IsEmpty() && wxIsdigit(type.Last()))
          type.RemoveLast();
        nSectionsByType[type]++;
        for (const auto &entry : section.second) {
          writer.AddEntry(section.first, entry.first, entry.second);
          // PipeNNN of the ranks and of the stops without ranks
          if (
            entry.first.length() == 7 && entry.first.StartsWith(wxT("Pipe"))
            && entry.first.Mid(4).IsNumber())
            nPipes++;
        }
      }
      for (const std::string &note : converter.GetNotes())
        wxLogMessage(_("Note: %s"), wxString::FromUTF8(note.c_str()));
      for (const std::string &warning : converter.GetWarnings())
        wxLogWarning(wxT("%s"), wxString::FromUTF8(warning.c_str()));
      isOk = writer.Save(outPath, false);
      if (!isOk)
        wxLogError(_("Failed to write '%s'"), outPath);
      else {
        wxString summary = wxString::Format(
          _("%s written: %u sections, %u pipes, %u warnings, %u missing "
            "files"),
          outPath,
          (unsigned)content.size(),
          nPipes,
          (unsigned)converter.GetWarnings().size(),
          converter.GetNMissingFiles());

        for (const auto &typeCount : nSectionsByType)
          summary += wxString::Format(
            wxT("\n  %s: %u"), typeCount.first, typeCount.second);
        wxLogMessage(wxT("%s"), summary);
      }
    }
  }
  return isOk;
}

int GOTool::OnRun() { return 0; }

bool GOTool::CreateOrganPackage(
  wxString organPackage,
  wxString title,
  wxString inputDirectory,
  std::vector<wxString> odfs,
  std::vector<wxString> packages) {
  GOSettingDirectory cacheDir(
    NULL, wxEmptyString, wxEmptyString, wxEmptyString);

  cacheDir(GOStdPath::GetGrandOrgueSubDir("ToolCache"));

  GOArchiveCreator archiveCreator(cacheDir());

  for (unsigned i = 0; i < packages.size(); i++)
    if (!archiveCreator.AddPackage(packages[i])) {
      wxLogError(_("Failed to open archive %s"), packages[i].c_str());
      return false;
    }
  for (unsigned i = 0; i < odfs.size(); i++)
    archiveCreator.AddOrgan(odfs[i]);
  if (!archiveCreator.CreatePackage(organPackage, title))
    return false;
  if (!archiveCreator.AddDirectory(inputDirectory))
    return false;
  if (!archiveCreator.FinishPackage())
    return false;
  wxLogInfo(_("organ package %s created"), organPackage.c_str());
  return true;
}
