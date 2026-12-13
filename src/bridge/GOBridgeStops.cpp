/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

/*
 * The organ's stops, couplers, tremulants and switches as plain switches, by
 * division, as the wx Stops window listed them.
 *
 *   stops    -> {"divisions": [{"name", "elements": [{id, name, kind, on}]}]}
 *   setStop  {"id": n, "on": bool}
 *
 * A "stops" event follows any change of their state.
 */

#include "combinations/model/GOCombinationDefinition.h"
#include "combinations/model/GOCombinationElement.h"
#include "model/GOCoupler.h"
#include "model/GODivisionalCoupler.h"
#include "model/GOManual.h"
#include "model/GOStop.h"
#include "model/GOSwitch.h"
#include "model/GOTremulant.h"

#include "GOBridge.h"
#include "GOOrganController.h"

static std::string to_utf8(const wxString &str) {
  return std::string(str.utf8_str());
}

json go_bridge_stops_command(
  GOBridge &bridge, const std::string &cmd, const json &request, bool &found) {
  GOOrganController *pOrgan = bridge.GetController();
  json answer = {{"ok", true}};

  found = cmd == "stops" || cmd == "setStop";
  if (found && !pOrgan)
    answer = {{"error", "no organ is loaded"}};
  else if (cmd == "stops") {
    GOOrganModel &model = *pOrgan;
    const unsigned nOdfManuals = model.GetODFManualCount();
    const unsigned globalI = nOdfManuals;
    std::vector<json> divisions(globalI + 1);

    for (unsigned i = model.GetFirstManualIndex(); i <= globalI; i++)
      divisions[i] = {
        {"name",
         i < nOdfManuals ? to_utf8(model.GetManual(i)->GetName()) : "Globals"},
        {"elements", json::array()}};

    auto &elements = model.GetGeneralTemplate().GetElements();

    for (unsigned n = elements.size(), i = 0; i < n; i++) {
      auto &e = elements[i];

      if (e.store_unconditional) {
        int divisionI = e.manual;
        const int objectI = e.index - 1;
        const wxString *pName = nullptr;
        const char *kind = "stop";

        switch (e.type) {
        case GOCombinationDefinition::COMBINATION_STOP:
          pName = &model.GetManual(e.manual)->GetStop(objectI)->GetName();
          break;

        case GOCombinationDefinition::COMBINATION_COUPLER: {
          GOCoupler *pCoupler = model.GetManual(e.manual)->GetCoupler(objectI);

          kind = "coupler";
          if (!pCoupler->IsVirtual())
            pName = &pCoupler->GetName();
        } break;

        case GOCombinationDefinition::COMBINATION_TREMULANT:
          kind = "tremulant";
          divisionI = globalI;
          pName = &model.GetTremulant(objectI)->GetName();
          break;

        case GOCombinationDefinition::COMBINATION_SWITCH:
          kind = "switch";
          if (e.manual >= 0)
            pName = &model.GetManual(e.manual)->GetSwitch(objectI)->GetName();
          else {
            divisionI = globalI;
            pName = &model.GetSwitch(objectI)->GetName();
          }
          break;

        case GOCombinationDefinition::COMBINATION_DIVISIONALCOUPLER:
          kind = "coupler";
          divisionI = globalI;
          pName = &model.GetDivisionalCoupler(objectI)->GetName();
          break;
        }
        if (
          divisionI >= 0 && divisionI <= (int)globalI && pName
          && divisions[divisionI].is_object()
          && e.control->IsControlledByUser())
          divisions[divisionI]["elements"].push_back(
            {{"id", i},
             {"name", to_utf8(*pName)},
             {"kind", kind},
             {"on", e.control->GetCombinationState()}});
      }
    }

    json list = json::array();

    for (json &d : divisions)
      if (d.is_object() && !d["elements"].empty())
        list.push_back(std::move(d));
    answer = {{"divisions", list}};
  } else if (cmd == "setStop") {
    auto &elements = pOrgan->GetGeneralTemplate().GetElements();
    const unsigned id = request.value("id", 0u);

    if (id < elements.size())
      elements[id].control->SetCombinationState(
        request.value("on", false), wxEmptyString);
    else
      answer = {{"error", "unknown stop"}};
  }
  return answer;
}
