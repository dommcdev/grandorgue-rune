/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-3.0 or later (https://www.gnu.org/licenses/gpl-3.0.html), as
 * a port of OdfEdit (https://github.com/GrandOrgue/OdfEdit).
 */

/*
 * A C++ port of the Hauptwerk to GrandOrgue ODF converter of OdfEdit by Eric
 * Turpault (https://github.com/GrandOrgue/OdfEdit, class C_ODF_HW2GO). This
 * file contains the conversion of the Hauptwerk switch network: the objects
 * controlled by drawstops (stops, couplers, tremulants, combinations), the
 * GrandOrgue switches built from the switches and the switch linkages, the
 * switch effects (noises) and the buttons.
 */

#include <algorithm>
#include <cmath>

#include "GOHauptwerkConverter.h"

namespace {

std::string zfill3(int value) {
  char buf[16];

  snprintf(buf, sizeof(buf), "%03d", value);
  return buf;
}

std::string last3(const std::string &uid) {
  return uid.size() >= 3 ? uid.substr(uid.size() - 3) : uid;
}

std::string to_upper(const std::string &str) {
  std::string res = str;

  for (char &c : res)
    c = (char)std::toupper((unsigned char)c);
  return res;
}

/** cuts the name before an opening parenthesis (Sonus Paradisi sets) */
std::string cut_at_parenthesis(const std::string &name) {
  std::string res = name;
  const size_t pos = res.find('(');

  if (pos != std::string::npos) {
    res = res.substr(0, pos);
    while (!res.empty() && std::isspace((unsigned char)res.back()))
      res.pop_back();
  }
  return res;
}

template <class T> void push_if_new(std::vector<T> &ioItems, const T &item) {
  if (std::find(ioItems.begin(), ioItems.end(), item) == ioItems.end())
    ioItems.push_back(item);
}

} // namespace

void GOHauptwerkConverter::CollectSwitchControlledObjects(
  GOHWObject *pSwitch,
  bool isLinkageInverted,
  bool canControlKeys,
  std::vector<GOHWObject *> &ioMpControlled) {
  if (
    pSwitch
    && std::find(ioMpControlled.begin(), ioMpControlled.end(), pSwitch)
      == ioMpControlled.end()
    && (canControlKeys || (!m_hw.GetFirstLinked(pSwitch, "KeyboardKey") && !m_hw.GetFirstLinked(pSwitch, "DivisionInput")))) {
    ioMpControlled.push_back(pSwitch);
    for (GOHWObject *pChild : std::vector<GOHWObject *>(pSwitch->mpChildren)) {
      const std::string &childType = pChild->type;

      if (childType != "Switch" && childType != "SwitchLinkage") {
        if (isLinkageInverted)
          pChild->hint = "inverted";
        ioMpControlled.push_back(pChild);
      }
      if (childType == "Stop") {
        // the noise pipes controlled by the stop
        for (GOHWObject *pStopRank : m_hw.GetLinked(pChild, "StopRank")) {
          const int actionType
            = GOHWObject::getInt(pStopRank, "ActionTypeCode", 1);
          const int actionEffect
            = GOHWObject::getInt(pStopRank, "ActionEffectCode", 1);

          if (actionType == 21 && actionEffect >= 1 && actionEffect <= 3) {
            GOHWObject *pRank
              = m_hw.GetObjectByRef("Rank", pStopRank, "RankID");
            GOHWObject *pPipe = nullptr;
            const int increment = GOHWObject::getInt(
              pStopRank, "MIDINoteNumIncrementFromDivisionToRank", 0);

            if (increment != 0)
              for (GOHWObject *pCheckPipe :
                   m_hw.GetLinked(pRank, "Pipe_SoundEngine01"))
                if (
                  !pPipe
                  && GOHWObject::getInt(pCheckPipe, "NormalMIDINoteNumber", 60)
                    == increment)
                  pPipe = pCheckPipe;
            if (!pPipe)
              pPipe = m_hw.GetFirstLinked(pRank, "Pipe_SoundEngine01");
            if (pPipe) {
              ioMpControlled.push_back(pPipe);
              if (actionEffect == 3)
                // a disengaging noise
                pPipe->hint = "inverted";
            }
          }
        }
      } else if (childType == "SwitchLinkage") {
        ioMpControlled.push_back(pChild);
        if (
          m_hw.GetObjectByRef("Switch", pChild, "SourceSwitchID") == pSwitch) {
          const int engageCode
            = GOHWObject::getInt(pChild, "EngageLinkActionCode", 1);
          const int disengageCode
            = GOHWObject::getInt(pChild, "DisengageLinkActionCode", 2);
          const std::string sourceLinkIfEngaged
            = GOHWObject::getStr(pChild, "SourceSwitchLinkIfEngaged");
          GOHWObject *pDestSwitch
            = m_hw.GetObjectByRef("Switch", pChild, "DestSwitchID");

          if (
            (engageCode == 1 && disengageCode == 2
             && sourceLinkIfEngaged == "N")
            || (engageCode == 7 && disengageCode == 4))
            // an inverting linkage
            CollectSwitchControlledObjects(
              pDestSwitch, !isLinkageInverted, canControlKeys, ioMpControlled);
          else if (
            (engageCode == 1 && disengageCode == 2)
            || (engageCode == 4 && disengageCode == 7))
            CollectSwitchControlledObjects(
              pDestSwitch, isLinkageInverted, canControlKeys, ioMpControlled);
          else
            pChild->hint = "not_supported_linkage";
        } else
          // the switch is the condition of the linkage
          pChild->hint = "condition";
      }
    }
  }
}

void GOHauptwerkConverter::CollectControllingContinuousControls(
  GOHWObject *pContCtrl,
  unsigned branchNb,
  std::vector<std::vector<GOHWObject *>> &ioMpBranches,
  std::set<GOHWObject *> &ioMpVisited) {
  if (ioMpBranches.size() <= branchNb)
    ioMpBranches.resize(branchNb + 1);
  if (pContCtrl && !ioMpVisited.count(pContCtrl)) {
    ioMpVisited.insert(pContCtrl);
    if (m_hw.GetObjectByRef(
          "ImageSetInstance", pContCtrl, "ImageSetInstanceID"))
      // it has a graphical interface
      ioMpBranches[branchNb].push_back(pContCtrl);
    for (GOHWObject *pLinkage : m_hw.GetLinked(
           pContCtrl, "ContinuousControlLinkage", GOHauptwerkOdf::TO_PARENT)) {
      GOHWObject *pCondSwitch
        = m_hw.GetObjectByRef("Switch", pLinkage, "ConditionSwitchID");

      if (!pCondSwitch)
        CollectControllingContinuousControls(
          m_hw.GetObjectByRef("ContinuousControl", pLinkage, "SourceControlID"),
          branchNb,
          ioMpBranches,
          ioMpVisited);
      else if (GOHWObject::getStr(pCondSwitch, "Latching") != "N")
        ioMpBranches[branchNb].push_back(pCondSwitch);
    }
    for (GOHWObject *pLinkage : m_hw.GetLinked(
           pContCtrl,
           "ContinuousControlDoubleLinkage",
           GOHauptwerkOdf::TO_PARENT)) {
      CollectControllingContinuousControls(
        m_hw.GetObjectByRef(
          "ContinuousControl", pLinkage, "FirstSourceControl_ID"),
        branchNb,
        ioMpBranches,
        ioMpVisited);
      CollectControllingContinuousControls(
        m_hw.GetObjectByRef(
          "ContinuousControl", pLinkage, "SecondSourceControl_ID"),
        branchNb + 1,
        ioMpBranches,
        ioMpVisited);
    }
  }
}

bool GOHauptwerkConverter::IsNoiseRelease(GOHWObject *pPipe, bool isRelease) {
  bool res = isRelease;

  if (!isRelease) {
    // a blank first attack sample means a release noise (Piotr Grabowski)
    GOHWObject *pLayer = m_hw.GetFirstLinked(pPipe, "Pipe_SoundEngine01_Layer");
    GOHWObject *pAttack
      = m_hw.GetFirstLinked(pLayer, "Pipe_SoundEngine01_AttackSample");
    GOHWObject *pSample = m_hw.GetObjectByRef("Sample", pAttack, "SampleID");

    if (
      pSample
      && GOHWObject::getStr(pSample, "SampleFilename").find("Blank")
        != std::string::npos)
      res = true;
  }
  return res;
}

int GOHauptwerkConverter::GetPipeAudioChannelId(GOHWObject *pPipe) {
  GOHWObject *pWindComp = m_hw.GetObjectByRef(
    "WindCompartment", pPipe, "WindSupply_SourceWindCompartmentID");
  GOHWObject *pLayer = m_hw.GetFirstLinked(pPipe, "Pipe_SoundEngine01_Layer");
  GOHWObject *pContCtrl = m_hw.GetObjectByRef(
    "ContinuousControl", pLayer, "AmpLvl_ScalingContinuousControlID");
  const int windCompId = pWindComp ? pWindComp->id : 0;

  // the same operator precedence as OdfEdit: (a + b) << 8
  return pContCtrl ? (windCompId + pContCtrl->id) << 8 : windCompId;
}

std::string GOHauptwerkConverter::BuildDrawstopControlledObject(
  GOHWObject *pObj) {
  std::string resUid;
  const std::string hwType = pObj ? pObj->type : std::string();

  if (
    pObj
    && (hwType == "Stop" || hwType == "KeyAction" || hwType == "Tremulant" || hwType == "Combination" || hwType == "_General")) {
    if (pObj->isGoProcessed && pObj != p_General)
      resUid = pObj->goUid;
    else {
      std::optional<GOHauptwerkGoSection> attrs;
      std::string goType;
      GOHWObject *pTremSwitch = nullptr;
      std::string tremDefMethod;

      if (hwType == "Stop") {
        if (m_options.isTremmedSamplesConverted) {
          // the tremmed samples in an alternate rank (Sonus Paradisi)
          for (GOHWObject *pStopRank : m_hw.GetLinked(pObj, "StopRank"))
            if (
              !pTremSwitch
              && GOHWObject::getInt(pStopRank, "AlternateRankID", 0) != 0) {
              pTremSwitch = m_hw.GetObjectByRef(
                "Switch", pStopRank, "SwitchIDToSwitchToAlternateRank");
              if (pTremSwitch)
                tremDefMethod = "alt_rank";
            }
          if (!pTremSwitch) {
            // the tremmed samples in the second pipe layer (Piotr Grabowski)
            GOHWObject *pRank = m_hw.GetObjectByRef(
              "Rank", pObj, "Hint_PrimaryAssociatedRankID");

            if (!GOHWObject::getStr(pRank, "SoundEngine01_Layer2Desc").empty())
              for (GOHWObject *pPipe :
                   m_hw.GetLinked(pRank, "Pipe_SoundEngine01")) {
                const std::vector<GOHWObject *> mpLayers = m_hw.GetLinked(
                  pPipe,
                  "Pipe_SoundEngine01_Layer",
                  GOHauptwerkOdf::TO_CHILD,
                  "ID");

                if (!pTremSwitch && mpLayers.size() > 1) {
                  std::vector<std::vector<GOHWObject *>> mpBranches;
                  std::set<GOHWObject *> mpVisited;

                  CollectControllingContinuousControls(
                    m_hw.GetObjectByRef(
                      "ContinuousControl",
                      mpLayers[1],
                      "AmpLvl_ScalingContinuousControlID"),
                    0,
                    mpBranches,
                    mpVisited);
                  for (const auto &mpBranch : mpBranches)
                    for (GOHWObject *pCtrl : mpBranch)
                      if (!pTremSwitch && pCtrl->type == "Switch") {
                        pTremSwitch = pCtrl;
                        tremDefMethod = "sec_layer";
                      }
                }
              }
          }
        }
        goType = "Stop";
        attrs = BuildStopPipesAttributes(pObj, tremDefMethod);
      } else if (hwType == "KeyAction") {
        goType = "Coupler";
        attrs = BuildCouplerAttributes(pObj);
      } else if (hwType == "Tremulant") {
        goType = "Tremulant";
        attrs = BuildTremulantAttributes(pObj);
      } else {
        goType = "Combination";
        attrs = BuildCombinationAttributes(pObj);
      }

      const std::string manualUid = attrs ? attrs->manualUid : std::string();
      const std::string combType
        = attrs ? attrs->combinationType : std::string();

      if (
        attrs
        && !(
          manualUid.empty()
          && (goType == "Stop" || goType == "Coupler" || (goType == "Combination" && combType == "divisional")))) {
        std::string goObjectUid;

        if (goType == "Combination") {
          if (combType == "general")
            goObjectUid
              = "General" + zfill3(Organ().GetInt("NumberOfGenerals") + 1);
          else if (combType == "divisional")
            goObjectUid = GetFreeUidInManual(manualUid, "Divisional");
          // the set and the general cancel buttons need only a panel element
        } else if (goType == "Tremulant")
          goObjectUid
            = "Tremulant" + zfill3(Organ().GetInt("NumberOfTremulants") + 1);
        else
          goObjectUid = GetFreeUidInManual(manualUid, goType);

        // the switch activating the tremmed samples
        std::string tremGoSwitchUid;

        if (goType == "Stop" && pTremSwitch) {
          SwitchSettings tremSettings;

          tremSettings.type = "Switch";
          // -1: the general cancel does not disengage it
          tremSettings.gcState = -1;
          tremGoSwitchUid
            = BuildSwitchControllingObjects(pTremSwitch, tremSettings);
          if (!manualUid.empty())
            AddChild(manualUid, tremGoSwitchUid);
        }

        std::optional<SwitchSettings> settings;

        if (goType != "Combination") {
          settings.emplace();
          settings->type = "Switch";
          settings->gcState = 0;
          settings->manualUid = manualUid;
          if (attrs->Get("DefaultToEngaged") == "Y")
            // engaged by default (a coupler without any switch)
            settings->nControlling++;
        } else if (combType == "general" && !goObjectUid.empty()) {
          settings.emplace();
          settings->type = "General";
          settings->panelElementObject = goObjectUid;
        } else if (
          combType == "divisional" && !goObjectUid.empty()
          && !manualUid.empty()) {
          settings.emplace();
          settings->type = "Divisional";
          settings->panelElementObject = goObjectUid;
          settings->manualUid = manualUid;
        } else if (combType == "set" || combType == "gc") {
          settings.emplace();
          settings->type = combType == "set" ? "Set" : "GC";
          settings->panelElementObject = settings->type;
        }

        const std::string goSwitchUid = settings
          ? BuildSwitchControllingObjects(pObj, *settings)
          : std::string();

        if (settings && settings->nControlling > 0) {
          if (!goObjectUid.empty()) {
            GOHauptwerkGoSection &goObject = Section(goObjectUid);

            goObject = *attrs;
            pObj->SetGoUid(goObjectUid);
            if (goType != "Combination") {
              if (!goSwitchUid.empty()) {
                goObject.Set("Function", "And");
                goObject.SetInt("SwitchCount", 1);
                goObject.Set("Switch001", last3(goSwitchUid));
              } else {
                // not controlled by a switch: engaged and kept engaged by the
                // general cancel
                goObject.Set("DefaultToEngaged", "Y");
                goObject.SetInt("GCState", -1);
              }
              if (goType == "Tremulant") {
                Organ().Inc("NumberOfTremulants");
                for (const std::string &windchestUid : attrs->windchestUids)
                  AddChild(windchestUid, goObjectUid);
                for (const std::string &manUid : attrs->manualUids) {
                  AddChild(manUid, goObjectUid);
                  AddChild(manUid, goSwitchUid);
                }
              } else
                AddChild(manualUid, goObjectUid);
            } else if (combType == "divisional")
              AddChild(manualUid, goObjectUid);
            else if (combType == "general")
              Organ().Inc("NumberOfGenerals");
          }

          // the wave tremulant activated by the tremmed samples switch
          if (goType == "Stop" && !tremGoSwitchUid.empty()) {
            std::string tremulantUid = pTremSwitch->goWaveTremulantUid;

            if (tremulantUid.empty()) {
              tremulantUid
                = "Tremulant" + zfill3(Organ().Inc("NumberOfTremulants"));

              GOHauptwerkGoSection &tremulant = Section(tremulantUid);

              tremulant.Set("Name", GOHWObject::getStr(pTremSwitch, "Name"));
              tremulant.Set("TremulantType", "Wave");
              tremulant.Set("Function", "And");
              tremulant.SetInt("SwitchCount", 1);
              tremulant.Set("Switch001", last3(tremGoSwitchUid));
              pTremSwitch->goWaveTremulantUid = tremulantUid;
              pTremSwitch->goManualUid = manualUid;
            }
            for (const std::string &windchestUid : pObj->goWindchestUids)
              AddChild(windchestUid, tremulantUid);
            AddChild(manualUid, tremulantUid);
          }
          resUid = goObjectUid;
        }
      }
    }
  }
  return resUid;
}

std::string GOHauptwerkConverter::BuildSwitchControllingObjects(
  GOHWObject *pObj, SwitchSettings &ioSettings, int recLevel) {
  std::string goSwitchUid;
  const std::string hwType = pObj ? pObj->type : std::string();

  if (hwType == "Switch") {
    bool isClickable = GOHWObject::getStr(pObj, "Clickable", "N") == "Y";
    const bool isVisible
      = GOHWObject::getInt(pObj, "Disp_ImageSetInstanceID", 0) != 0;

    if (pObj->isGoProcessed) {
      goSwitchUid = pObj->goUid;
      // OdfEdit counts it as controlling even if no GO switch has been built
      // for it, which makes the controlled object always engaged
      if (!goSwitchUid.empty()) {
        ioSettings.nControlling++;
        if (
          isClickable && ioSettings.type == "Switch"
          && !ioSettings.manualUid.empty()) {
          AddChild(ioSettings.manualUid, goSwitchUid);
          pObj->goManualUid = ioSettings.manualUid;
        }
      }
    } else {
      const bool isDefaultEngaged
        = GOHWObject::getStr(pObj, "DefaultToEngaged", "N") == "Y";
      std::string switchName = GOHWObject::getStr(pObj, "Name");
      std::vector<std::string> inputUids;
      std::string combSwitchUid;

      if (!pObj->isSwitchBuilt) {
        pObj->isSwitchBuilt = true;
        for (GOHWObject *pLinkage :
             m_hw.GetLinked(pObj, "SwitchLinkage", GOHauptwerkOdf::TO_PARENT)) {
          const std::string inputUid
            = BuildSwitchControllingObjects(pLinkage, ioSettings, recLevel + 1);

          if (!inputUid.empty())
            push_if_new(inputUids, inputUid);
        }
        if (!inputUids.empty()) {
          GOHWObject *pCombElement = m_hw.GetFirstLinked(
            pObj, "CombinationElement", GOHauptwerkOdf::TO_PARENT);

          if (pCombElement) {
            // the switch is also controlled by combination elements: a GO
            // switch is added for them as an input of the OR gate
            GOHWObject *pCombination = m_hw.GetObjectByRef(
              "Combination", pCombElement, "CombinationID");
            const int combTypeCode
              = GOHWObject::getInt(pCombination, "CombinationTypeCode", 0);

            if (combTypeCode != 0 && combTypeCode != 1) {
              combSwitchUid
                = BuildSwitch("Combination action", "", {}, false, -1, false);
              inputUids.push_back(combSwitchUid);
              if (!ioSettings.manualUid.empty())
                AddChild(ioSettings.manualUid, combSwitchUid);
            }
          }
          if (isClickable && !ioSettings.p_LoopSwitch && !pObj->isGoProcessed) {
            // the switch is also controlled by a clickable button: a GO switch
            // is added for it as an input of the OR gate
            const std::string clickSwitchUid
              = BuildSwitch(switchName, "", {}, false, 0, false);

            inputUids.push_back(clickSwitchUid);
            if (!ioSettings.manualUid.empty()) {
              AddChild(ioSettings.manualUid, clickSwitchUid);
              pObj->goManualUid = ioSettings.manualUid;
            }
            pObj->SetGoUid(clickSwitchUid);
            BuildPanelElementButton(pObj, "Switch", clickSwitchUid);
            ioSettings.nControlling++;
            isClickable = false;
            switchName = "OR gate";
          }
        }
        if (pObj == ioSettings.p_LoopSwitch)
          ioSettings.p_LoopSwitch = nullptr;
      } else
        // the switch has already been managed: it closes a loop of switches
        ioSettings.p_LoopSwitch = pObj;

      if (ioSettings.type == "Switch") {
        if (inputUids.empty()) {
          if (isDefaultEngaged || isClickable || ioSettings.p_LoopSwitch)
            // a switch at the top of a branch. A non clickable switch engaged
            // by default must not be disengaged by the general cancel
            goSwitchUid = BuildSwitch(
              switchName,
              "",
              {},
              isDefaultEngaged,
              isDefaultEngaged && !isClickable ? -1 : ioSettings.gcState);
        } else if (inputUids.size() == 1)
          goSwitchUid = inputUids[0];
        else
          goSwitchUid = BuildSwitch(
            switchName, "Or", inputUids, false, ioSettings.gcState);
        ioSettings.panelElementObject = goSwitchUid;
        if (isClickable && !ioSettings.manualUid.empty()) {
          AddChild(ioSettings.manualUid, goSwitchUid);
          pObj->goManualUid = ioSettings.manualUid;
        }
        if (!pObj->isGoProcessed)
          pObj->SetGoUid(goSwitchUid);
      } else
        // no GO switch is needed for a combination button
        pObj->SetGoUid(std::string());

      if (isVisible && !ioSettings.panelElementObject.empty()) {
        BuildPanelElementButton(
          pObj,
          ioSettings.type,
          ioSettings.panelElementObject,
          ioSettings.manualUid);
        ioSettings.nControlling++;
      } else if (isDefaultEngaged)
        ioSettings.nControlling++;

      if (!ioSettings.p_LoopSwitch && !goSwitchUid.empty()) {
        // the switch is controlled by combination elements: add the GO switch
        // to the corresponding GO general or divisional
        if (combSwitchUid.empty())
          combSwitchUid = goSwitchUid;
        for (GOHWObject *pCombElement : m_hw.GetLinked(
               pObj, "CombinationElement", GOHauptwerkOdf::TO_PARENT)) {
          GOHWObject *pCombination
            = m_hw.GetObjectByRef("Combination", pCombElement, "CombinationID");
          const std::string combinationUid
            = pCombination ? pCombination->goUid : std::string();
          auto itComb = m_go.find(combinationUid);

          if (!combinationUid.empty() && itComb != m_go.end()) {
            GOHauptwerkGoSection &combination = itComb->second;
            const bool isGeneral = combinationUid.rfind("General", 0) == 0;

            if (
              isGeneral
              || (!ioSettings.manualUid.empty() && combination.manualUid == ioSettings.manualUid)) {
              const int nSwitches = combination.Inc("NumberOfSwitches");
              const bool isEngaged
                = GOHWObject::getStr(
                    pCombElement, "InitialStoredStateIsEngaged", "N")
                == "Y";

              combination.Set(
                (isGeneral ? "SwitchNumber" : "Switch") + zfill3(nSwitches),
                (isEngaged ? "" : "-") + last3(combSwitchUid));
              if (
                !ioSettings.manualUid.empty() && ioSettings.type != "General") {
                AddChild(ioSettings.manualUid, combSwitchUid);
                pObj->goManualUid = ioSettings.manualUid;
              }
            }
          }
        }
      }
    }
  } else if (hwType == "SwitchLinkage") {
    if (pObj->isGoProcessed)
      goSwitchUid = pObj->goUid;
    else {
      GOHWObject *pSourceSwitch
        = m_hw.GetObjectByRef("Switch", pObj, "SourceSwitchID");
      GOHWObject *pCondSwitch
        = m_hw.GetObjectByRef("Switch", pObj, "ConditionSwitchID");
      const int engageCode
        = GOHWObject::getInt(pObj, "EngageLinkActionCode", 1);
      const int disengageCode
        = GOHWObject::getInt(pObj, "DisengageLinkActionCode", 2);
      std::string sourceLinkIfEngaged
        = GOHWObject::getStr(pObj, "SourceSwitchLinkIfEngaged", "Y");
      // 1/2: the standard linkage. 2/7 with N: a special linkage seen in the
      // Schwerin organ of Sonus Paradisi made of 2 parallel linkages, the
      // inverting disengaging one is converted
      const bool isSchwerin
        = engageCode == 2 && disengageCode == 7 && sourceLinkIfEngaged == "N";

      if ((engageCode == 1 && disengageCode == 2) || isSchwerin) {
        std::string sourceUid;
        std::string condUid;

        if (isSchwerin)
          sourceLinkIfEngaged = "Y";
        if (pSourceSwitch)
          sourceUid = BuildSwitchControllingObjects(
            pSourceSwitch, ioSettings, recLevel + 1);
        if (!sourceUid.empty() && sourceLinkIfEngaged == "N") {
          // invert the source switch by a NOT gate
          if (pSourceSwitch->goInvertedUid.empty())
            pSourceSwitch->goInvertedUid
              = BuildSwitch(sourceUid + " invertor", "Not", {sourceUid});
          sourceUid = pSourceSwitch->goInvertedUid;
        }
        if (pCondSwitch && !sourceUid.empty()) {
          condUid = BuildSwitchControllingObjects(
            pCondSwitch, ioSettings, recLevel + 1);
          if (
            !condUid.empty()
            && GOHWObject::getStr(pObj, "ConditionSwitchLinkIfEngaged")
              == "N") {
            if (pCondSwitch->goInvertedUid.empty())
              pCondSwitch->goInvertedUid
                = BuildSwitch(condUid + " invertor", "Not", {condUid});
            condUid = pCondSwitch->goInvertedUid;
          }
        }
        if (ioSettings.type == "Switch")
          goSwitchUid = condUid.empty()
            ? sourceUid
            : BuildSwitch("AND gate", "And", {sourceUid, condUid});
        pObj->SetGoUid(goSwitchUid);
      }
      // the other action codes are not supported
    }
  } else if (hwType == "Stop" || hwType == "Tremulant")
    goSwitchUid = BuildSwitchControllingObjects(
      m_hw.GetObjectByRef("Switch", pObj, "ControllingSwitchID"),
      ioSettings,
      0);
  else if (hwType == "KeyAction")
    goSwitchUid = BuildSwitchControllingObjects(
      m_hw.GetObjectByRef("Switch", pObj, "ConditionSwitchID"), ioSettings, 0);
  else if (hwType == "Combination")
    goSwitchUid = BuildSwitchControllingObjects(
      m_hw.GetFirstLinked(pObj, "Switch", GOHauptwerkOdf::TO_PARENT),
      ioSettings,
      0);
  else if (hwType == "_General")
    goSwitchUid = BuildSwitchControllingObjects(
      m_hw.GetObjectByRef(
        "Switch", pObj, "SpecialObjects_MasterCaptureSwitchID"),
      ioSettings,
      0);
  return goSwitchUid;
}

std::string GOHauptwerkConverter::BuildSwitchEffects(GOHWObject *pSwitch) {
  std::string goSwitchUid;
  const std::string hwName = GOHWObject::getStr(pSwitch, "Name");
  bool isToBuild = !m_hw.GetFirstLinked(pSwitch, "KeyboardKey")
    && !m_hw.GetFirstLinked(pSwitch, "DivisionInput")
    && (GOHWObject::getStr(pSwitch, "Clickable") == "Y" || GOHWObject::getStr(pSwitch, "DefaultToEngaged") == "Y")
    && !pSwitch->isControlChecked
    && to_upper(hwName).find("MATRIX") == std::string::npos;

  if (isToBuild) {
    // by default the switch is attached to the last manual
    std::string manualUid = m_LastManualUid;
    std::vector<GOHWObject *> mpControlled;
    std::optional<std::string> switchName;
    bool isDefaultEngaged = false;
    bool isLatching = false;
    bool isControllingCcLinkage = false;
    bool hasConditionEffect = false;
    bool hasGraphicalInterface = false;
    bool hasSupportedLinkage = false;
    bool hasUnsupportedLinkage = false;
    int nControlledGoObjects = 0;
    int nControlledNoisePipes = 0;
    std::optional<int> asgnCode;
    std::map<int, NoisePipes> pipesByChannel;

    CollectSwitchControlledObjects(pSwitch, false, false, mpControlled);
    for (GOHWObject *pCtrl : mpControlled) {
      const std::string &ctrlType = pCtrl->type;

      if (!pCtrl->goUid.empty()) {
        nControlledGoObjects++;
        if (!pCtrl->goManualUid.empty())
          manualUid = pCtrl->goManualUid;
        if (
          ctrlType == "Switch" && goSwitchUid.empty()
          && m_go.count(pCtrl->goUid)) {
          goSwitchUid = pCtrl->goUid;
          if (!switchName)
            switchName = m_go[goSwitchUid].Get("Name");
        }
      }
      if (ctrlType == "Pipe_SoundEngine01") {
        nControlledNoisePipes++;

        NoisePipes &pipes = pipesByChannel[GetPipeAudioChannelId(pCtrl)];

        if (IsNoiseRelease(pCtrl, pCtrl->hint == "inverted"))
          pipes.p_Release = pCtrl;
        else
          pipes.p_Attack = pCtrl;
      } else if (ctrlType == "ContinuousControlLinkage")
        isControllingCcLinkage = true;
      else if (ctrlType == "SwitchLinkage") {
        if (pCtrl->hint == "condition")
          hasConditionEffect = true;
        else if (pCtrl->hint == "not_supported_linkage")
          hasUnsupportedLinkage = true;
        else
          hasSupportedLinkage = true;
      } else if (ctrlType == "Switch") {
        pCtrl->isControlChecked = true;
        if (GOHWObject::getStr(pCtrl, "DefaultToEngaged") == "Y")
          isDefaultEngaged = true;
        if (GOHWObject::getStr(pCtrl, "Latching") != "N")
          isLatching = true;

        const std::optional<int> code
          = GOHWObject::getInt(pCtrl, "DefaultInputOutputSwitchAsgnCode");

        if (code) {
          asgnCode = code;
          // the name of the switch with an assignment code is relevant
          switchName = GOHWObject::getStr(pCtrl, "Name");
        }

        GOHWObject *pPage = m_hw.GetObjectByRef(
          "DisplayPage",
          m_hw.GetObjectByRef(
            "ImageSetInstance", pCtrl, "Disp_ImageSetInstanceID"),
          "DisplayPageID");

        // the switches of the crescendo pages are ignored
        if (
          pPage
          && to_upper(GOHWObject::getStr(pPage, "Name")).find("CRESC")
            == std::string::npos)
          hasGraphicalInterface = true;
      }
    }

    const std::string name
      = cut_at_parenthesis(switchName ? *switchName : hwName);

    if (
      pSwitch->id
      == GOHWObject::getInt(
        p_General, "SpecialObjects_MasterCaptureSwitchID", -1))
      asgnCode = 12;

    std::string category;

    if (asgnCode) {
      const int code = *asgnCode;

      if (code == 1)
        category = "blower";
      else if (code == 12 || (code >= 100 && code < 1000))
        category = "combination";
      else if (code >= 1000 && code < 1690)
        category = "coupler";
      else if (code >= 1690 && code < 2000)
        category = "tremulant";
      else if (code >= 2000 && code < 3000)
        category = "stop";
      else if (code == 900369 || code == 900366)
        category = "sequencer";
    }

    // decide if a GO switch is needed, to avoid switches without any effect
    if (!isLatching || category == "combination")
      isToBuild = false;
    else if (hasUnsupportedLinkage && !hasSupportedLinkage)
      isToBuild = false;
    else if (nControlledGoObjects == 0) {
      if (hasConditionEffect)
        isToBuild = false;
      else if (nControlledNoisePipes == 0)
        isToBuild = hasGraphicalInterface && category != "stop"
          && category != "coupler" && category != "tremulant"
          && category != "blower" && !isControllingCcLinkage;
      else if (nControlledNoisePipes % 2 == 0 && !isDefaultEngaged)
        // probably the noises of a stop without pipes (a demo sample set)
        isToBuild = false;
    }

    if (isToBuild) {
      if (goSwitchUid.empty()) {
        goSwitchUid = BuildSwitch(
          name, "", {}, isDefaultEngaged, -1, nControlledGoObjects > 0);
        for (GOHWObject *pCtrl : mpControlled)
          if (pCtrl->type == "Switch")
            BuildPanelElementButton(pCtrl, "Switch", goSwitchUid);
        pSwitch->SetGoUid(goSwitchUid);
      }

      // the noise stops
      for (auto &channel : pipesByChannel)
        if (channel.second.p_Attack) {
          GOHWObject *pAttack = channel.second.p_Attack;
          GOHWObject *pRelease = channel.second.p_Release;
          std::optional<GOHauptwerkGoSection> attrs = BuildStopNoisesAttributes(
            {pAttack},
            pRelease ? std::vector<GOHWObject *>{pRelease}
                     : std::vector<GOHWObject *>());

          if (attrs) {
            const std::string stopUid = GetFreeUidInManual(manualUid, "Stop");
            GOHauptwerkGoSection &stop = Section(stopUid);

            stop = std::move(*attrs);
            stop.Set("Name", name);
            if (
              stop.Get("Percussive") == "Y"
              && to_upper(name).find("NOISE") == std::string::npos)
              stop.Set("Name", name + " noise");
            stop.Set("Function", "And");
            stop.SetInt("SwitchCount", 1);
            stop.Set("Switch001", last3(goSwitchUid));
            AddChild(manualUid, stopUid);

            // OdfEdit looks for the RankID in the switch instead of the pipe
            GOHWObject *pRank = m_hw.GetObjectByRef("Rank", pAttack, "RankID");

            if (pRank)
              pRank->SetGoUid(stopUid);
            pAttack->SetGoUid(stopUid);
            if (pRelease)
              pRelease->SetGoUid(stopUid);
          }
        }
    }
  }
  return isToBuild ? goSwitchUid : std::string();
}

std::string GOHauptwerkConverter::BuildSwitch(
  const std::string &name,
  const std::string &function,
  const std::vector<std::string> &inputUids,
  bool isDefaultEngaged,
  int gcState,
  bool isStoredInCombinations) {
  const std::string switchUid
    = "Switch" + zfill3(Organ().Inc("NumberOfSwitches"));
  GOHauptwerkGoSection &goSwitch = Section(switchUid);

  goSwitch.Set("Name", cut_at_parenthesis(name));
  if (!function.empty()) {
    goSwitch.Set("Function", function);
    if (function != "Not")
      goSwitch.SetInt("SwitchCount", inputUids.size());
    for (unsigned n = inputUids.size(), i = 0; i < n; i++)
      goSwitch.Set("Switch" + zfill3(i + 1), last3(inputUids[i]));
  } else {
    goSwitch.Set("DefaultToEngaged", isDefaultEngaged ? "Y" : "N");
    goSwitch.SetInt("GCState", gcState);
    goSwitch.Set("StoreInGeneral", isStoredInCombinations ? "Y" : "N");
    goSwitch.Set("StoreInDivisional", isStoredInCombinations ? "Y" : "N");
  }
  return switchUid;
}

void GOHauptwerkConverter::BuildPanelElementButton(
  GOHWObject *pSwitch,
  const std::string &buttonType,
  const std::string &controlledUid,
  const std::string &manualUid) {
  GOHWObject *pImageSetInst = m_hw.GetObjectByRef(
    "ImageSetInstance", pSwitch, "Disp_ImageSetInstanceID");
  GOHWObject *pPage
    = m_hw.GetObjectByRef("DisplayPage", pImageSetInst, "DisplayPageID");

  if (pPage && !pPage->goUid.empty())
    for (unsigned layoutId = 0; layoutId <= m_MaxLayoutId; layoutId++) {
      const std::string &panelUid = pPage->goPanelUids[layoutId];

      if (
        !panelUid.empty() && pSwitch->goPanelElementUids[layoutId].empty()
        && (layoutId == 0 || m_hw.GetObjectByRef("ImageSet", pImageSetInst, "AlternateScreenLayout" + std::to_string(layoutId) + "_ImageSetID"))) {
        const std::string elementUid = NewPanelElement(panelUid);
        GOHauptwerkGoSection &element = Section(elementUid);

        element.Set("Type", buttonType);
        if (buttonType == "Switch")
          element.Set("Switch", last3(controlledUid));
        else if (buttonType == "General")
          element.Set("General", last3(controlledUid));
        else if (buttonType == "Divisional") {
          // the number of the divisional in its manual is set later
          element.Set("Divisional", "001");
          element.Set("Manual", last3(manualUid));
          element.divisionalUid = controlledUid;
          element.manualUid = manualUid;
        }
        pImageSetInst->goPanelElementUids[layoutId] = elementUid;
        pSwitch->goPanelElementUids[layoutId] = elementUid;

        // OdfEdit uses the string '1' as the default image indexes, so it
        // never finds the images. The Hauptwerk defaults are 1 for the
        // disengaged and 2 for the engaged state.
        const int offIndex
          = GOHWObject::getInt(pSwitch, "Disp_ImageSetIndexDisengaged", 1);
        const std::optional<int> onIndex
          = GOHWObject::getInt(pSwitch, "Disp_ImageSetIndexEngaged");
        ImageAttributes image;

        GetImageAttributes(pImageSetInst, image, offIndex, layoutId);
        element.SetInt("PositionX", image.leftX);
        element.SetInt("PositionY", image.topY);

        std::optional<int> width = image.width;
        std::optional<int> height = image.height;

        if ((!width || !height) && image.bitmapFile) {
          const std::optional<GOHauptwerkFiles::ImageSize> size
            = GOHauptwerkFiles::readImageSize(
              GetAbsolutePath(*image.bitmapFile));

          if (size) {
            width = size->width;
            height = size->height;
          }
        }
        if (width) {
          element.SetInt("Width", *width);
          if (image.clickLeft.value_or(0) != 0)
            element.SetInt("MouseRectLeft", *image.clickLeft);
          if (image.clickRight.value_or(0) != 0) {
            int rectWidth = *image.clickRight - image.clickLeft.value_or(0);
            const int rectLeft = element.GetInt("MouseRectLeft");

            if (rectLeft + rectWidth > *width)
              rectWidth = *width - rectLeft;
            element.SetInt("MouseRectWidth", rectWidth);
          }
        }
        if (height) {
          element.SetInt("Height", *height);
          if (image.clickTop.value_or(0) != 0)
            element.SetInt("MouseRectTop", *image.clickTop);
          if (image.clickBottom.value_or(0) != 0) {
            int rectHeight = *image.clickBottom - image.clickTop.value_or(0);
            const int rectTop = element.GetInt("MouseRectTop");

            if (rectTop + rectHeight > *height)
              rectHeight = *height - rectTop;
            element.SetInt("MouseRectHeight", rectHeight);
            element.SetInt("MouseRadius", 0);
          }
        }
        if (image.bitmapFile) {
          element.Set("ImageOff", *image.bitmapFile);
          if (image.maskFile)
            element.Set("MaskOff", *image.maskFile);
        }

        // the engaged image: index 2 by default, or the disengaged image if
        // the set has only one image
        ImageAttributes onImage;

        GetImageAttributes(
          pImageSetInst, onImage, onIndex.value_or(2), layoutId);
        if (!onImage.bitmapFile && !onIndex)
          GetImageAttributes(pImageSetInst, onImage, offIndex, layoutId);
        // GrandOrgue requires the same size for both images
        if (
          onImage.bitmapFile && image.bitmapFile
          && IsSameImageSize(*onImage.bitmapFile, *image.bitmapFile)) {
          element.Set("ImageOn", *onImage.bitmapFile);
          if (onImage.maskFile)
            element.Set("MaskOn", *onImage.maskFile);
          // no text displayed over the images
          element.SetInt("TextBreakWidth", 0);
        } else {
          // no images: the default GrandOrgue button with a label
          element.Erase("ImageOff");
          element.Erase("MaskOff");
          if (buttonType == "Switch")
            element.Set(
              "DispLabelText",
              cut_at_parenthesis(GOHWObject::getStr(pSwitch, "Name")));
          else if (buttonType == "Set" || buttonType == "GC") {
            element.Set("DispLabelText", buttonType);
            element.Set("DisplayAsPiston", "Y");
          } else if (buttonType == "General" || buttonType == "Divisional")
            element.SetInt(
              "DispLabelText",
              std::atoi(
                controlledUid.substr(std::max<int>(0, controlledUid.size() - 2))
                  .c_str()));
          // the default GrandOrgue images have their own size
          for (const char *key :
               {"Width",
                "Height",
                "MouseRectLeft",
                "MouseRectTop",
                "MouseRectWidth",
                "MouseRectHeight",
                "MouseRadius"})
            element.Erase(key);
        }
        if (width && height)
          UpdatePanelSize(
            panelUid,
            element.GetInt("PositionX") + *width,
            element.GetInt("PositionY") + *height);
      }
    }
}

std::optional<GOHauptwerkGoSection> GOHauptwerkConverter::
  BuildCouplerAttributes(GOHWObject *pKeyAction) {
  std::optional<GOHauptwerkGoSection> res;
  GOHWObject *pSourceKeyboard
    = m_hw.GetObjectByRef("Keyboard", pKeyAction, "SourceKeyboardID");
  GOHWObject *pDestKeyboard
    = m_hw.GetObjectByRef("Keyboard", pKeyAction, "DestKeyboardID");
  GOHWObject *pDestDivision
    = m_hw.GetObjectByRef("Division", pKeyAction, "DestDivisionID");
  const int keyShift
    = GOHWObject::getInt(pKeyAction, "MIDINoteNumberIncrement", 0);
  const std::string sourceManualUid
    = pSourceKeyboard ? pSourceKeyboard->goUid : std::string();
  std::string destManualUid;
  bool isDestVisible = true;

  if (pDestKeyboard) {
    destManualUid = pDestKeyboard->goUid;
    // a coupler acting on an invisible manual has to go through it
    isDestVisible = GOHWObject::getInt(
                      pDestKeyboard, "DefaultInputOutputKeyboardAsgnCode", 0)
      > 0;
  } else if (pDestDivision)
    destManualUid = pDestDivision->goUid;

  if (
    !sourceManualUid.empty() && !destManualUid.empty()
    && (sourceManualUid != destManualUid || keyShift != 0)) {
    GOHauptwerkGoSection &coupler = res.emplace();
    const int firstNote
      = GOHWObject::getInt(pKeyAction, "MIDINoteNumOfFirstSourceKey", 0);
    const int nKeys = GOHWObject::getInt(pKeyAction, "NumberOfKeys", 0);
    const int actionType = GOHWObject::getInt(pKeyAction, "ActionTypeCode", 1);

    coupler.Set("Name", GOHWObject::getStr(pKeyAction, "Name"));
    coupler.Set("UnisonOff", "N");
    coupler.Set("DestinationManual", destManualUid.substr(6));
    coupler.SetInt("DestinationKeyshift", std::clamp(keyShift, -24, 24));
    if (firstNote != 0)
      coupler.SetInt("FirstMIDINoteNumber", std::clamp(firstNote, 0, 127));
    if (nKeys != 0)
      coupler.SetInt("NumberOfKeys", std::clamp(nKeys, 0, 127));
    if (GOHWObject::getInt(pKeyAction, "ConditionSwitchID", 0) == 0)
      // no switch: always engaged
      coupler.Set("DefaultToEngaged", "Y");
    // OdfEdit converts all the key actions to normal couplers
    if (actionType == 2)
      coupler.Set("CouplerType", "Bass");
    else if (actionType == 3)
      coupler.Set("CouplerType", "Melody");
    coupler.Set(
      "CoupleToSubsequentUnisonIntermanualCouplers", isDestVisible ? "N" : "Y");
    coupler.Set("CoupleToSubsequentUpwardIntermanualCouplers", "N");
    coupler.Set("CoupleToSubsequentDownwardIntermanualCouplers", "N");
    coupler.Set("CoupleToSubsequentUpwardIntramanualCouplers", "N");
    coupler.Set("CoupleToSubsequentDownwardIntramanualCouplers", "N");
    coupler.manualUid = sourceManualUid;
  }
  return res;
}

std::optional<GOHauptwerkGoSection> GOHauptwerkConverter::
  BuildTremulantAttributes(GOHWObject *pTremulant) {
  GOHauptwerkGoSection tremulant;
  double freqHz
    = GOHWObject::getFloat(pTremulant, "FrequencyWhenEngagedHz", 5.0);

  if (freqHz <= 0)
    freqHz = 5.0;
  tremulant.Set("Name", GOHWObject::getStr(pTremulant, "Name"));
  tremulant.Set("TremulantType", "Synth");
  tremulant.SetInt("Period", std::clamp((int)(1000.0 / freqHz), 32, 441000));
  tremulant.SetInt(
    "StartRate",
    std::clamp(
      (int)GOHWObject::getFloat(pTremulant, "StartRatePercent", 1), 1, 100));
  tremulant.SetInt(
    "StopRate",
    std::clamp(
      (int)GOHWObject::getFloat(pTremulant, "StopRatePercent", 100), 1, 100));
  // the amplitude modulation is in the samples of Hauptwerk: a reasonable
  // default (suggested by kerkovits in the GrandOrgue discussions)
  tremulant.SetInt("AmpModDepth", 15);

  for (GOHWObject *pWaveform : m_hw.GetLinked(pTremulant, "TremulantWaveform"))
    for (GOHWObject *pWaveformPipe :
         m_hw.GetLinked(pWaveform, "TremulantWaveformPipe")) {
      GOHWObject *pRank = m_hw.GetFirstLinked(
        m_hw.GetObjectByRef("Pipe_SoundEngine01", pWaveformPipe, "PipeID"),
        "Rank",
        GOHauptwerkOdf::TO_PARENT);

      if (
        pRank && pRank->goUid.rfind("Rank", 0) == 0
        && m_go.count(pRank->goUid)) {
        push_if_new(tremulant.rankUids, pRank->goUid);
        if (!pRank->goWindchestUid.empty())
          push_if_new(tremulant.windchestUids, pRank->goWindchestUid);
        for (const std::string &manualUid : m_go[pRank->goUid].manualUids)
          push_if_new(tremulant.manualUids, manualUid);
      }
    }
  if (tremulant.manualUids.size() == 1)
    tremulant.manualUid = tremulant.manualUids[0];
  return tremulant.rankUids.empty()
    ? std::nullopt
    : std::optional<GOHauptwerkGoSection>(std::move(tremulant));
}

std::optional<GOHauptwerkGoSection> GOHauptwerkConverter::
  BuildCombinationAttributes(GOHWObject *pCombination) {
  std::optional<GOHauptwerkGoSection> res;
  GOHauptwerkGoSection combination;
  int typeCode = 0;

  // CombinationTypeCode: 1 master capture, 2 general, 3 divisional,
  // 4 crescendo, 6 general cancel, 7 divisional cancel, 100 general cancel,
  // 1xx general xx, 200..899 divisionals (2xx pedal, 3xx manual 1, ...)
  if (pCombination != p_General) {
    typeCode = GOHWObject::getInt(pCombination, "CombinationTypeCode", 0);
    combination.Set("Name", GOHWObject::getStr(pCombination, "Name"));
  } else if (
    GOHWObject::getInt(p_General, "SpecialObjects_MasterCaptureSwitchID", 0)
    != 0) {
    typeCode = 1;
    combination.Set("Name", "Master capture");
  }

  if (typeCode == 1) {
    combination.combinationType = "set";
    res = std::move(combination);
  } else if (typeCode == 100) {
    combination.combinationType = "gc";
    res = std::move(combination);
  } else if (
    typeCode == 2 || typeCode == 6 || (typeCode >= 100 && typeCode < 200)
    || typeCode == 3 || typeCode == 7 || (typeCode >= 200 && typeCode < 900)) {
    const bool isGeneral
      = typeCode == 2 || typeCode == 6 || (typeCode >= 100 && typeCode < 200);
    const std::string allowsCapture
      = GOHWObject::getStr(pCombination, "AllowsCapture", "N");

    combination.combinationType = isGeneral ? "general" : "divisional";
    combination.Set(
      "Protected",
      allowsCapture == "N" || allowsCapture == "6" || allowsCapture == "7"
        ? "Y"
        : "N");
    combination.SetInt("NumberOfCouplers", 0);
    if (isGeneral)
      combination.SetInt("NumberOfDivisionalCouplers", 0);
    combination.SetInt("NumberOfStops", 0);
    combination.SetInt("NumberOfTremulants", 0);
    combination.SetInt("NumberOfSwitches", 0);
    if (!isGeneral)
      // the manual of the first controlled stop
      for (GOHWObject *pElement :
           m_hw.GetLinked(pCombination, "CombinationElement")) {
        std::vector<GOHWObject *> mpControlled;

        if (combination.manualUid.empty()) {
          CollectSwitchControlledObjects(
            m_hw.GetObjectByRef("Switch", pElement, "ControlledSwitchID"),
            false,
            false,
            mpControlled);
          for (GOHWObject *pCtrl : mpControlled)
            if (pCtrl->type == "Stop" && combination.manualUid.empty()) {
              GOHWObject *pDivision
                = m_hw.GetObjectByRef("Division", pCtrl, "DivisionID");

              if (pDivision)
                combination.manualUid = pDivision->goUid;
            }
        }
      }
    res = std::move(combination);
  }
  return res;
}
