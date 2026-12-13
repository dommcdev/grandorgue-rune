/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-3.0 or later (https://www.gnu.org/licenses/gpl-3.0.html), as
 * a port of OdfEdit (https://github.com/GrandOrgue/OdfEdit).
 */

#include "GOHauptwerkFiles.h"

#include <cstdint>
#include <cstring>

#include <wx/dir.h>
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/tokenzr.h>

static uint32_t read_le32(const uint8_t *p) {
  return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t read_be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

static uint16_t read_be16(const uint8_t *p) { return (p[0] << 8) | p[1]; }

static uint16_t read_le16(const uint8_t *p) { return p[0] | (p[1] << 8); }

const std::multimap<wxString, wxString> &GOHauptwerkFiles::GetListing(
  const wxString &dirPath) {
  auto it = m_DirListings.find(dirPath);

  if (it == m_DirListings.end()) {
    std::multimap<wxString, wxString> listing;
    wxDir dir;

    if (wxDirExists(dirPath) && dir.Open(dirPath)) {
      wxString name;

      for (bool isFound = dir.GetFirst(&name, wxEmptyString, wxDIR_DEFAULT);
           isFound;
           isFound = dir.GetNext(&name))
        listing.emplace(name.Lower(), name);
    }
    it = m_DirListings.emplace(dirPath, std::move(listing)).first;
  }
  return it->second;
}

std::optional<wxString> GOHauptwerkFiles::ResolveCaseInsensitive(
  const wxString &baseDir, const wxString &relPath) {
  const wxString sep = wxFileName::GetPathSeparator();
  wxStringTokenizer tokenizer(relPath, wxT("/\\"), wxTOKEN_STRTOK);
  wxString currentDir = baseDir;
  wxString actualRelPath;
  bool isFound = true;

  while (isFound && tokenizer.HasMoreTokens()) {
    const wxString component = tokenizer.GetNextToken();

    if (component != wxT(".")) {
      wxString actualName;

      if (component == wxT(".."))
        actualName = component;
      else {
        const auto &listing = GetListing(currentDir);
        auto range = listing.equal_range(component.Lower());

        for (auto it = range.first; it != range.second; ++it)
          // prefer the exact match if several entries differ only by case
          if (actualName.IsEmpty() || it->second == component)
            actualName = it->second;
      }
      if (actualName.IsEmpty())
        isFound = false;
      else {
        currentDir += sep + actualName;
        if (!actualRelPath.IsEmpty())
          actualRelPath += wxT("/");
        actualRelPath += actualName;
      }
    }
  }
  return isFound && !actualRelPath.IsEmpty() && wxFileExists(currentDir)
    ? std::optional<wxString>(actualRelPath)
    : std::nullopt;
}

std::optional<GOHauptwerkFiles::ImageSize> GOHauptwerkFiles::readImageSize(
  const wxString &path) {
  std::optional<ImageSize> res;
  wxFile file;

  if (wxFileExists(path) && file.Open(path)) {
    uint8_t header[32];
    const ssize_t nRead = file.Read(header, sizeof(header));

    if (
      nRead >= 24 && header[0] == 0x89 && header[1] == 'P' && header[2] == 'N'
      && header[3] == 'G')
      res = ImageSize{(int)read_be32(header + 16), (int)read_be32(header + 20)};
    else if (nRead >= 26 && header[0] == 'B' && header[1] == 'M') {
      const int32_t height = (int32_t)read_le32(header + 22);

      res = ImageSize{
        (int)(int32_t)read_le32(header + 18), height < 0 ? -height : height};
    } else if (
      nRead >= 10 && header[0] == 'G' && header[1] == 'I' && header[2] == 'F')
      res = ImageSize{read_le16(header + 6), read_le16(header + 8)};
    else if (nRead >= 4 && header[0] == 0xFF && header[1] == 0xD8) {
      // JPEG: scan the markers up to a start of frame
      wxFileOffset pos = 2;
      uint8_t marker[9];
      bool isDone = false;

      while (!isDone && file.Seek(pos) != wxInvalidOffset
             && file.Read(marker, sizeof(marker)) == sizeof(marker)
             && marker[0] == 0xFF) {
        const uint8_t type = marker[1];
        const unsigned len = read_be16(marker + 2);

        if (
          type >= 0xC0 && type <= 0xCF && type != 0xC4 && type != 0xC8
          && type != 0xCC) {
          res = ImageSize{read_be16(marker + 7), read_be16(marker + 5)};
          isDone = true;
        } else if (len < 2)
          isDone = true;
        else
          pos += 2 + len;
      }
    }
  }
  return res;
}

std::optional<GOHauptwerkFiles::SamplePitch> GOHauptwerkFiles::readSamplePitch(
  const wxString &path) {
  std::optional<SamplePitch> res;
  wxFile file;

  if (wxFileExists(path) && file.Open(path)) {
    uint8_t header[12];

    if (
      file.Read(header, sizeof(header)) == sizeof(header)
      && memcmp(header, "RIFF", 4) == 0 && memcmp(header + 8, "WAVE", 4) == 0) {
      const wxFileOffset fileLength = file.Length();
      wxFileOffset pos = 12;
      uint8_t chunkHeader[8];
      bool isDone = false;

      while (!isDone && pos + 8 <= fileLength
             && file.Seek(pos) != wxInvalidOffset
             && file.Read(chunkHeader, 8) == 8) {
        const uint32_t chunkSize = read_le32(chunkHeader + 4);

        if (memcmp(chunkHeader, "smpl", 4) == 0) {
          uint8_t smpl[20];

          if (chunkSize >= 20 && file.Read(smpl, 20) == 20)
            res = SamplePitch{
              (int)read_le32(smpl + 12),
              read_le32(smpl + 16) * 100.0 / 4294967295.0};
          isDone = true;
        } else
          pos += 8 + chunkSize + (chunkSize & 1);
      }
    }
  }
  return res;
}
