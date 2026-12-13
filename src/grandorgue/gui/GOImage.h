/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOIMAGE_H
#define GOIMAGE_H

#include <cstdint>
#include <vector>

/**
 * A decoded panel image: straight-alpha RGBA8 pixels, rows top first, at its
 * own (unscaled) size. The interface draws it, scaled and tiled, from the
 * display list a panel records (see GODC).
 */
struct GOImage {
  /** The image's number in its GOGuiImageCache, 1-based. */
  unsigned m_Id = 0;
  unsigned m_Width = 0;
  unsigned m_Height = 0;
  /** m_Width * m_Height * 4 bytes */
  std::vector<uint8_t> m_Rgba;
};

#endif /* GOIMAGE_H */
