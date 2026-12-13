/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GODC.h"

#include "GOBitmap.h"
#include "GOFont.h"

static const wxChar NO_BREAK_SPACE = 0x00A0;

void GODC::DrawBitmap(GOBitmap &bitmap, const wxRect &target) {
  if (bitmap.GetSourceImage()) {
    GODrawOp op;

    op.m_kind = GODrawOp::IMAGE;
    op.m_rect = target;
    op.p_image = bitmap.GetSourceImage();
    op.m_IsTiled = bitmap.IsTiled();
    op.m_TileX = bitmap.GetTileOffsetX();
    op.m_TileY = bitmap.GetTileOffsetY();
    r_ops.push_back(op);
  }
}

void GODC::DrawText(
  const wxString &text,
  const wxRect &rect,
  const GOLogicalColour &color,
  GOFont &font,
  unsigned text_width,
  bool top) {
  const wxString grouped = groupWords(text);

  if (!grouped.IsEmpty()) {
    GODrawOp op;

    op.m_kind = GODrawOp::TEXT;
    op.m_rect = rect;
    op.m_text = grouped;
    op.m_colour = color;
    op.m_FontName = font.GetName();
    op.m_points = font.GetPoints();
    op.m_TextWidth = text_width;
    op.m_IsTopAligned = top;
    r_ops.push_back(op);
  }
}

/*
 * The same grouping as the wx panels' GODC::WrapText: a word ends at a space
 * or newline only once it is at least two characters long; until then the
 * next word is added to it.
 */
wxString GODC::groupWords(const wxString &text) {
  wxString result;
  wxString work;
  const unsigned n = text.Length();

  for (unsigned i = 0; i <= n; i++) {
    const bool isEnd = i == n;
    const bool isSpace
      = !isEnd && (text[i] == wxT(' ') || text[i] == wxT('\n'));

    if ((isSpace && work.Length() >= 2) || isEnd) {
      // trim a trailing no-break space left by a separator at the end
      while (!work.IsEmpty() && work.Last() == NO_BREAK_SPACE)
        work.RemoveLast();
      if (!work.IsEmpty()) {
        if (!result.IsEmpty())
          result += wxT(' ');
        result += work;
      }
      work.Clear();
    } else if (isSpace) {
      if (!work.IsEmpty() && work.Last() != NO_BREAK_SPACE)
        work += NO_BREAK_SPACE;
    } else
      work += text[i];
  }
  return result;
}
