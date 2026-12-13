/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOBitmap.h"

#include "gui/GOImage.h"

unsigned GOBitmap::GetSourceWidth() const {
  return p_SourceImage ? p_SourceImage->m_Width : 0;
}

unsigned GOBitmap::GetSourceHeight() const {
  return p_SourceImage ? p_SourceImage->m_Height : 0;
}

void GOBitmap::BuildScaledBitmap(
  double scale, const wxRect &rect, GOBitmap *background) {
  m_IsTiled = false;
  m_TileOffsetX = 0;
  m_TileOffsetY = 0;
}

void GOBitmap::BuildTileBitmap(
  double scale,
  const wxRect &newRect,
  unsigned newXOffset,
  unsigned newYOffset,
  GOBitmap *background) {
  m_IsTiled = true;
  m_TileOffsetX = newXOffset;
  m_TileOffsetY = newYOffset;
}
