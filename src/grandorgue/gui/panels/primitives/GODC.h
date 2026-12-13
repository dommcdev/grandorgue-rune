/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GODC_H
#define GODC_H

#include <vector>

#include <wx/gdicmn.h>
#include <wx/string.h>

#include "GOLogicalColour.h"

class GOBitmap;
class GOFont;
struct GOImage;

/**
 * One drawing operation of a panel, in unscaled panel pixels. The interface
 * scales the panel as a whole and draws the operations in order.
 */
struct GODrawOp {
  enum Kind { IMAGE, TEXT };

  Kind m_kind;
  /** The target rectangle; for text, the rectangle the text is centred in */
  wxRect m_rect;

  /* IMAGE */
  const GOImage *p_image = nullptr;
  /** Tile from (m_TileX, m_TileY) when true, otherwise scale to m_rect */
  bool m_IsTiled = true;
  unsigned m_TileX = 0;
  unsigned m_TileY = 0;

  /* TEXT */
  /**
   * The text as GrandOrgue wraps it: words that must stay on one line (a
   * word shorter than two characters and the one after it) are joined with
   * U+00A0 no-break spaces, other words with plain spaces, so a greedy
   * line-breaker of width m_TextWidth breaks where the wx panels did.
   */
  wxString m_text;
  GOLogicalColour m_colour;
  wxString m_FontName;
  unsigned m_points = 7;
  /** The wrapping width; each line is centred horizontally in m_rect */
  unsigned m_TextWidth = 0;
  /** Lines start at the top of m_rect instead of being centred vertically */
  bool m_IsTopAligned = false;
};

/**
 * Records what a panel's controls draw instead of drawing it, keeping the
 * interface the controls draw through.
 */
class GODC {
private:
  std::vector<GODrawOp> &r_ops;

public:
  explicit GODC(std::vector<GODrawOp> &ops) : r_ops(ops) {}

  void DrawBitmap(GOBitmap &bitmap, const wxRect &target);
  void DrawText(
    const wxString &text,
    const wxRect &rect,
    const GOLogicalColour &color,
    GOFont &font,
    unsigned text_width,
    bool top = false);

  /**
   * Groups text into the units GrandOrgue never breaks apart (see
   * GODrawOp::m_text): newlines count as spaces, runs of spaces collapse, and
   * a word shorter than two characters stays with the next one.
   * @param text the text as the organ defines it
   * @return the text with unbreakable joins as U+00A0
   */
  static wxString groupWords(const wxString &text);
};

#endif
