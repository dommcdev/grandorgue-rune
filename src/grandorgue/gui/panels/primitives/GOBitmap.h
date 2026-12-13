/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOBITMAP_H
#define GOBITMAP_H

class wxRect;
struct GOImage;

/**
 * A source image and the way a control draws it into its rectangle: tiled
 * from an offset (a rectangle smaller than the image crops it, a larger one
 * repeats it) or scaled to fit. The interface does the actual scaling, so
 * the Build methods only record the mode; they keep the signatures the
 * controls call them with.
 */
class GOBitmap {
private:
  const GOImage *p_SourceImage = nullptr;
  bool m_IsTiled = true;
  unsigned m_TileOffsetX = 0;
  unsigned m_TileOffsetY = 0;

public:
  void SetSourceImage(const GOImage *pSourceImg) { p_SourceImage = pSourceImg; }
  const GOImage *GetSourceImage() const { return p_SourceImage; }
  unsigned GetSourceWidth() const;
  unsigned GetSourceHeight() const;

  /** Draw the image scaled to the target rectangle. */
  void BuildScaledBitmap(
    double scale, const wxRect &rect, GOBitmap *background);
  /** Draw the image tiled across the target rectangle from an offset. */
  void BuildTileBitmap(
    double scale,
    const wxRect &newRect,
    unsigned newXOffset,
    unsigned newYOffset,
    GOBitmap *background);

  bool IsTiled() const { return m_IsTiled; }
  unsigned GetTileOffsetX() const { return m_TileOffsetX; }
  unsigned GetTileOffsetY() const { return m_TileOffsetY; }
};

#endif
