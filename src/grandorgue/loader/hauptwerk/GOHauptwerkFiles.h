/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-3.0 or later (https://www.gnu.org/licenses/gpl-3.0.html), as
 * a port of OdfEdit (https://github.com/GrandOrgue/OdfEdit).
 */

#ifndef GOHAUPTWERKFILES_H
#define GOHAUPTWERKFILES_H

#include <map>
#include <optional>
#include <string>

#include <wx/string.h>

/**
 * Access to the files of a Hauptwerk sample set: case insensitive resolving
 * of the file names (Hauptwerk sample sets are authored on case insensitive
 * file systems) and reading of the image sizes and of the sample pitches.
 */
class GOHauptwerkFiles {
private:
  /** directory path -> (lower case entry name -> actual entry name) */
  std::map<wxString, std::multimap<wxString, wxString>> m_DirListings;

  const std::multimap<wxString, wxString> &GetListing(const wxString &dirPath);

public:
  /**
   * Finds the actual file matching a relative path, ignoring the case of the
   * path components. The directory listings are cached.
   * @param baseDir the existing directory the path is relative to
   * @param relPath the relative path with '/' or '\' separators
   * @return the actual relative path with '/' separators or nullopt if the
   *   file does not exist
   */
  std::optional<wxString> ResolveCaseInsensitive(
    const wxString &baseDir, const wxString &relPath);

  /** The width and the height of an image */
  struct ImageSize {
    int width;
    int height;
  };

  /**
   * Reads the size of a PNG, BMP, GIF or JPEG image from its header
   * @param path the absolute file path
   * @return the size or nullopt if the file can't be read or is unknown
   */
  static std::optional<ImageSize> readImageSize(const wxString &path);

  /** The pitch stored in the smpl chunk of a wave file */
  struct SamplePitch {
    int midiNote;
    /** the pitch fraction in cents (0..100) */
    double pitchFractionCents;
  };

  /**
   * Reads the MIDI unity note and the pitch fraction of a wave file
   * @param path the absolute file path
   * @return the pitch or nullopt if the file has no smpl chunk
   */
  static std::optional<SamplePitch> readSamplePitch(const wxString &path);
};

#endif /* GOHAUPTWERKFILES_H */
