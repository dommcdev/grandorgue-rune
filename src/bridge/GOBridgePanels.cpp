/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

/*
 * Panels as the interface draws them: every control's drawing operations,
 * in panel pixels, in drawing order.
 *
 * {"panel": n, "name": "...", "width": w, "height": h,
 *  "controls": [[op, ...], ...]}       (one list per control, in order)
 *
 * An op is an image {"i": imageId, "r": [x, y, w, h], "t": [tx, ty]}
 * ("t" is the tiling offset; "s": true instead means scale the image to r)
 * or a text {"x": text, "r": [...], "c": "#rrggbb", "f": face, "p": points,
 * "w": wrap width, "top": true when aligned to the top}.
 *
 * Changes arrive as {"type": "panel", "panel": n, "controls": {"i": [op...]}}
 * events holding only the controls that changed.
 */

#include <cstdio>
#include <set>

#include <nlohmann/json.hpp>

#include "gui/GOImage.h"
#include "gui/panels/GOGUIControl.h"
#include "gui/panels/GOGUIPanel.h"
#include "gui/panels/primitives/GODC.h"

using json = nlohmann::json;

static std::string to_utf8(const wxString &str) {
  return std::string(str.utf8_str());
}

static json rect_json(const wxRect &r) {
  return json::array({r.x, r.y, r.width, r.height});
}

static json op_json(const GODrawOp &op) {
  json result;

  if (op.m_kind == GODrawOp::IMAGE) {
    result = {{"i", op.p_image->m_Id}, {"r", rect_json(op.m_rect)}};
    if (op.m_IsTiled)
      result["t"] = json::array({op.m_TileX, op.m_TileY});
    else
      result["s"] = true;
  } else {
    char colour[8];

    snprintf(
      colour,
      sizeof(colour),
      "#%02x%02x%02x",
      op.m_colour.m_red,
      op.m_colour.m_green,
      op.m_colour.m_blue);
    result = {
      {"x", to_utf8(op.m_text)},
      {"r", rect_json(op.m_rect)},
      {"c", colour},
      {"f", to_utf8(op.m_FontName)},
      {"p", op.m_points},
      {"w", op.m_TextWidth}};
    if (op.m_IsTopAligned)
      result["top"] = true;
  }
  return result;
}

static json control_json(GOGUIControl &control) {
  std::vector<GODrawOp> ops;
  GODC dc(ops);
  json result = json::array();

  control.PrepareDraw(1.0, nullptr);
  control.Draw(dc);
  control.ClearDrawPending();
  for (const GODrawOp &op : ops)
    result.push_back(op_json(op));
  return result;
}

json go_panel_json(GOGUIPanel &panel, unsigned panelI) {
  json controls = json::array();

  for (unsigned n = panel.GetControlCount(), i = 0; i < n; i++)
    controls.push_back(control_json(*panel.GetControl(i)));
  return {
    {"panel", panelI},
    {"name", to_utf8(panel.GetName())},
    {"group", to_utf8(panel.GetGroupName())},
    {"width", panel.GetWidth()},
    {"height", panel.GetHeight()},
    {"controls", controls}};
}

json go_panel_controls_json(
  GOGUIPanel &panel, const std::set<GOGUIControl *> &controls) {
  json result = json::object();

  for (unsigned n = panel.GetControlCount(), i = 0; i < n; i++) {
    GOGUIControl *pControl = panel.GetControl(i);

    if (controls.count(pControl))
      result[std::to_string(i)] = control_json(*pControl);
  }
  return {{"controls", result}};
}
