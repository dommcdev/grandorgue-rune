/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOGUIIMAGECACHE_H
#define GOGUIIMAGECACHE_H

#include <cstddef>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include <wx/string.h>

#include "GOImage.h"

class GOFileStore;

/**
 * The images of the panels of one organ: the built-in ones (wood, drawstops,
 * pistons, labels, enclosures and keys, named "../GO:<name>") and the ones
 * the organ's files reference, decoded once and kept until the organ closes.
 */
class GOGuiImageCache {
private:
  /** An encoded built-in image, decoded on first use */
  struct BuiltinImage {
    const unsigned char *p_data;
    size_t m_size;
    /** Rotated 90 degrees clockwise: the even wood numbers */
    bool m_IsRotated;
  };

  const GOFileStore &r_FileStore;
  std::map<wxString, BuiltinImage> m_builtins;
  /** All images, indexed by GOImage::m_Id - 1 */
  std::vector<std::unique_ptr<GOImage>> mo_images;
  std::map<std::pair<wxString, wxString>, const GOImage *> mp_ByName;

  void RegisterBuiltin(
    const wxString &name,
    const unsigned char *pData,
    size_t size,
    bool isRotated = false);
  void RegisterBuiltins();
  const GOImage *AddImage(
    const wxString &filename, const wxString &maskname, GOImage &&image);
  /** Decodes encoded image bytes. Returns false if the format is unknown. */
  static bool decode(
    const unsigned char *pData, size_t size, GOImage &outImage);
  static GOImage rotateClockwise(const GOImage &image);
  bool LoadImageFromFile(const wxString &filename, GOImage &outImage);

public:
  GOGuiImageCache(const GOFileStore &fileStore);
  ~GOGuiImageCache();

  /** @return wood image n (1..64), or nullptr when there is none */
  const GOImage *GetWoodImage(unsigned woodImageNum);

  /**
   * Returns the image of a file, decoding it on first use. White pixels of
   * the mask image, if any, become transparent.
   * @param filename a built-in name or a path relative to the organ
   * @param maskName the mask's name or path, empty for none
   * @return the image (never nullptr)
   * @throw wxString when a file can't be read or decoded
   */
  const GOImage *LoadImage(
    const wxString &filename, const wxString &maskName = wxEmptyString);

  /** @return the image numbered id, or nullptr */
  const GOImage *GetImage(unsigned id) const;
  unsigned GetImageCount() const { return mo_images.size(); }
};

#endif
