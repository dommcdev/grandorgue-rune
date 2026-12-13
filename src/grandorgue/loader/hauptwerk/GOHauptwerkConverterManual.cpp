/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-3.0 or later (https://www.gnu.org/licenses/gpl-3.0.html), as
 * a port of OdfEdit (https://github.com/GrandOrgue/OdfEdit).
 */

/*
 * A C++ port of the Hauptwerk to GrandOrgue ODF converter of OdfEdit by Eric
 * Turpault (https://github.com/GrandOrgue/OdfEdit, class C_ODF_HW2GO). This
 * file contains the building of the manuals, of their key images and of the
 * key noise stops (GO_ODF_build_Manual_xxx).
 */

#include <algorithm>

#include "GOHauptwerkConverter.h"

namespace {

std::string zfill3(int value) {
  char buf[16];

  snprintf(buf, sizeof(buf), "%03d", value);
  return buf;
}

/**
 * The Hauptwerk and GrandOrgue display attribute names of a key of an octave
 * (build_keyboard_octave_disp_attr_dic of OdfEdit)
 */
struct KeyDisplayAttributes {
  /** the trailing part of the HW attribute KeyShapeImageSetID_ */
  const char *hwType;
  const char *hwTypeFirst;
  const char *hwTypeLast;
  /** the trailing part of the HW attribute HorizSpacingPixels_ */
  const char *hwHSpacing;
  /** the GO key type of ImageOn_KEYTYPE, Width_KEYTYPE, ... */
  const char *goType;
};

const KeyDisplayAttributes KEY_DISPLAY_ATTRIBUTES[12] = {
  {"CF", "CF", "WholeNatural", "LeftOfCFSharpFromLeftOfCF", "C"},
  {"Sharp", "Sharp", "Sharp", "LeftOfDGFromLeftOfCFSharp", "Cis"},
  {"D", "FirstKeyDA", "LastKeyDG", "LeftOfDASharpFromLeftOfDA", "D"},
  {"Sharp", "Sharp", "Sharp", "LeftOfEBFromLeftOfDASharp", "Dis"},
  {"EB", "WholeNatural", "EB", "LeftOfNaturalFromLeftOfNatural", "E"},
  {"CF", "CF", "WholeNatural", "LeftOfCFSharpFromLeftOfCF", "F"},
  {"Sharp", "Sharp", "Sharp", "LeftOfDGFromLeftOfCFSharp", "Fis"},
  {"G", "FirstKeyG", "LastKeyDG", "LeftOfGSharpFromLeftOfG", "G"},
  {"Sharp", "Sharp", "Sharp", "LeftOfAFromLeftOfGSharp", "Gis"},
  {"A", "FirstKeyDA", "LastKeyA", "LeftOfDASharpFromLeftOfDA", "A"},
  {"Sharp", "Sharp", "Sharp", "LeftOfEBFromLeftOfDASharp", "Ais"},
  {"EB", "WholeNatural", "EB", "LeftOfNaturalFromLeftOfNatural", "B"},
};

} // namespace

void GOHauptwerkConverter::CollectKeyboardControlledObjects(
  GOHWObject *pKeyboard,
  GOHWObject *&ioPDivision,
  GOHWObject *&ioPKeysKeyboard,
  std::vector<GOHWObject *> &ioMpImageKeyboards,
  std::set<GOHWObject *> &ioMpVisited) {
  if (pKeyboard && !ioMpVisited.count(pKeyboard)) {
    ioMpVisited.insert(pKeyboard);
    for (GOHWObject *pChild :
         std::vector<GOHWObject *>(pKeyboard->mpChildren)) {
      const std::string &childType = pChild->type;

      if (childType == "Division" && !ioPDivision)
        ioPDivision = pChild;
      else if (childType == "KeyboardKey" && !ioPKeysKeyboard)
        ioPKeysKeyboard = pKeyboard;
      else if (
        childType == "KeyImageSet"
        && std::find(
             ioMpImageKeyboards.begin(), ioMpImageKeyboards.end(), pKeyboard)
          == ioMpImageKeyboards.end())
        // OdfEdit keeps only the first one: a manual is often displayed by
        // several keyboards on several pages
        ioMpImageKeyboards.push_back(pKeyboard);
      else if (
        childType == "KeyAction"
        && !GOHWObject::hasAttr(pChild, "ConditionSwitchID")) {
        // the key action is always active
        GOHWObject *pDestDivision
          = m_hw.GetObjectByRef("Division", pChild, "DestDivisionID");

        if (pDestDivision && !ioPDivision)
          ioPDivision = pDestDivision;
        CollectKeyboardControlledObjects(
          m_hw.GetObjectByRef("Keyboard", pChild, "DestKeyboardID"),
          ioPDivision,
          ioPKeysKeyboard,
          ioMpImageKeyboards,
          ioMpVisited);
      }
    }
  }
}

std::string GOHauptwerkConverter::BuildManual(GOHWObject *pObj) {
  GOHWObject *pKeyboard = nullptr;
  GOHWObject *pDivision = nullptr;
  GOHWObject *pKeysKeyboard = nullptr;
  std::vector<GOHWObject *> mpImageKeyboards;
  int asgnCode = 0;
  bool isToBuild = true;

  if (pObj->type == "Keyboard") {
    pKeyboard = pObj;
    // the visible position of the keyboard on the console: 1 = pedal,
    // 2..6 = manual 1..5, 7 = manual 6+/miscellaneous/noises
    asgnCode
      = GOHWObject::getInt(pKeyboard, "DefaultInputOutputKeyboardAsgnCode", 0);
    if (
      asgnCode == 0
      && (!m_hw.GetFirstLinked(pKeyboard, "KeyAction", GOHauptwerkOdf::TO_PARENT) || !m_hw.GetFirstLinked(pKeyboard, "KeyAction", GOHauptwerkOdf::TO_CHILD)))
      // not visible and not forwarding a key action
      isToBuild = false;
    // OdfEdit skips the codes >= 6, which drops the manual 5
    if (asgnCode >= 7)
      isToBuild = false;
    if (isToBuild) {
      std::set<GOHWObject *> mpVisited;

      CollectKeyboardControlledObjects(
        pKeyboard, pDivision, pKeysKeyboard, mpImageKeyboards, mpVisited);
      if (!pDivision)
        // try to find the division through the switches of the keys
        for (GOHWObject *pKey : m_hw.GetLinked(pKeyboard, "KeyboardKey")) {
          if (!pDivision) {
            std::vector<GOHWObject *> mpControlled;

            CollectSwitchControlledObjects(
              m_hw.GetObjectByRef("Switch", pKey, "SwitchID"),
              false,
              true,
              mpControlled);
            for (GOHWObject *pControlled : mpControlled)
              if (pControlled->type == "DivisionInput")
                pDivision
                  = m_hw.GetObjectByRef("Division", pControlled, "DivisionID");
          }
        }
    }
  } else if (pObj->type == "Division")
    pDivision = pObj;
  else
    isToBuild = false;

  std::string manualUid;

  if (isToBuild) {
    const std::string manualName = pDivision
      ? GOHWObject::getStr(pDivision, "Name")
      : GOHWObject::getStr(pKeyboard, "Name");
    const int dispMode = !mpImageKeyboards.empty() ? 2 : pKeysKeyboard ? 1 : 0;
    int manualId;

    if (asgnCode == 1 && !m_go.count("Manual000"))
      manualId = 0; // the pedal
    else
      manualId = Organ().Inc("NumberOfManuals");
    manualUid = "Manual" + zfill3(manualId);
    m_LastManualUid = manualUid;

    GOHauptwerkGoSection &manual = Section(manualUid);

    if (pKeyboard) {
      pKeyboard->SetGoUid(manualUid);
      pKeyboard->p_Division = pDivision;
    }
    if (pDivision) {
      if (!pDivision->goUid.empty())
        AddWarning(
          pDivision->uid + " is already associated to " + pDivision->goUid);
      pDivision->SetGoUid(manualUid);
    }
    if (manualId == 0) {
      Organ().Set("HasPedals", "Y");
      if (p_ConsoleDisplayPage && !p_ConsoleDisplayPage->goUid.empty())
        Section(p_ConsoleDisplayPage->goUid).Set("HasPedals", "Y");
    }

    // the compass of the logical and of the accessible keys
    std::map<int, int> keyDivMapping;
    std::map<int, GOHWObject *> mpKeySwitches;
    int logicalFirst = 999;
    int logicalLast = 0;
    int accessFirst = 999;
    int accessLast = 0;

    if (pKeysKeyboard) {
      for (GOHWObject *pKey : m_hw.GetLinked(pKeysKeyboard, "KeyboardKey")) {
        const int keyNote
          = GOHWObject::getInt(pKey, "NormalMIDINoteNumber", 60);
        GOHWObject *pSwitch = m_hw.GetObjectByRef("Switch", pKey, "SwitchID");
        bool isLinkageFound = false;

        mpKeySwitches[keyNote] = pSwitch;
        if (GOHWObject::getInt(pSwitch, "Disp_ImageSetInstanceID")) {
          accessFirst = std::min(accessFirst, keyNote);
          accessLast = std::max(accessLast, keyNote);
        }
        pKey->SetGoUid(manualUid);
        // find the division input linked to the key switch
        for (GOHWObject *pLinkage : m_hw.GetLinked(pSwitch, "SwitchLinkage"))
          if (
            !isLinkageFound
            && GOHWObject::getInt(pLinkage, "EngageLinkActionCode", 1) == 1
            && GOHWObject::getInt(pLinkage, "DisengageLinkActionCode", 2)
              == 2) {
            GOHWObject *pDestSwitch
              = m_hw.GetObjectByRef("Switch", pLinkage, "DestSwitchID");
            // OdfEdit looks only for the children, but the division inputs
            // are linked as the parents of their switches
            GOHWObject *pDivInput
              = m_hw.GetFirstLinked(pDestSwitch, "DivisionInput");

            if (!pDivInput)
              pDivInput = m_hw.GetFirstLinked(
                pDestSwitch, "DivisionInput", GOHauptwerkOdf::TO_PARENT);
            if (pDivInput) {
              const int divNote
                = GOHWObject::getInt(pDivInput, "NormalMIDINoteNumber", 60);

              logicalFirst = std::min(logicalFirst, divNote);
              logicalLast = std::max(logicalLast, divNote);
              keyDivMapping[keyNote] = divNote;
            }
            isLinkageFound = true;
          }
      }
      logicalFirst = std::min(logicalFirst, accessFirst);
      logicalLast = std::max(logicalLast, accessLast);
    }
    if (!pKeyboard && pDivision) {
      for (GOHWObject *pDivInput : m_hw.GetLinked(pDivision, "DivisionInput")) {
        const int divNote
          = GOHWObject::getInt(pDivInput, "NormalMIDINoteNumber", 60);

        logicalFirst = std::min(logicalFirst, divNote);
        logicalLast = std::max(logicalLast, divNote);
      }
      accessFirst = logicalFirst;
      accessLast = logicalLast;
    }
    if (accessLast == 0 && pKeyboard) {
      accessFirst
        = GOHWObject::getInt(pKeyboard, "KeyGen_MIDINoteNumberOfFirstKey", 999);
      if (accessFirst < 999)
        accessLast = accessFirst
          + GOHWObject::getInt(pKeyboard, "KeyGen_NumberOfKeys", 61) - 1;
    }
    if (logicalLast == 0) {
      logicalFirst = accessFirst;
      logicalLast = accessLast;
    }

    manual.Set("Name", manualName);
    if (accessFirst == 999 || accessLast < accessFirst) {
      // no accessible keys
      accessFirst = 999;
      manual.SetInt("NumberOfLogicalKeys", 1);
      manual.SetInt("NumberOfAccessibleKeys", 0);
      manual.SetInt("FirstAccessibleKeyLogicalKeyNumber", 1);
      manual.SetInt("FirstAccessibleKeyMIDINoteNumber", 0);
    } else {
      int nAccessibleKeys = accessLast - logicalFirst + 1;

      if (nAccessibleKeys > 85) {
        AddWarning(
          manualUid + " has " + std::to_string(nAccessibleKeys)
          + " accessible keys, limited to 85");
        nAccessibleKeys = 85;
      }
      manual.SetInt(
        "NumberOfLogicalKeys", std::min(logicalLast - logicalFirst + 1, 192));
      manual.SetInt("NumberOfAccessibleKeys", nAccessibleKeys);
      if (keyDivMapping.count(accessFirst)) {
        manual.SetInt(
          "FirstAccessibleKeyLogicalKeyNumber",
          keyDivMapping[accessFirst] - logicalFirst + 1);
        manual.SetInt(
          "FirstAccessibleKeyMIDINoteNumber", keyDivMapping[accessFirst]);
      } else {
        manual.SetInt(
          "FirstAccessibleKeyLogicalKeyNumber", accessFirst - logicalFirst + 1);
        manual.SetInt("FirstAccessibleKeyMIDINoteNumber", accessFirst);
      }
      if (asgnCode != 0)
        manual.SetInt("MIDIInputNumber", asgnCode);
    }
    manual.SetInt("NumberOfCouplers", 0);
    manual.SetInt("NumberOfDivisionals", 0);
    manual.SetInt("NumberOfStops", 0);
    manual.SetInt("NumberOfSwitches", 0);
    manual.SetInt("NumberOfTremulants", 0);

    if (dispMode != 0 && asgnCode != 0) {
      if (accessFirst != 999 && accessFirst > logicalFirst)
        // the first logical keys are not accessible: make them inactive
        for (int note = std::max(logicalFirst, 0); note < accessFirst; note++)
          manual.SetInt("MIDIKey" + zfill3(note), 0);
      for (const auto &mapping : keyDivMapping)
        if (mapping.first != mapping.second)
          manual.SetInt("MIDIKey" + zfill3(mapping.first), mapping.second);
    }

    // the panel elements of the manual: one per display page
    std::vector<std::pair<GOHWObject *, GOHWObject *>> mpDisplays;
    GOHWObject *pFirstKeyImageSetInst = nullptr;

    if (dispMode != 0 && asgnCode != 0 && accessFirst != 999) {
      if (dispMode == 1) {
        pFirstKeyImageSetInst = m_hw.GetObjectByRef(
          "ImageSetInstance",
          mpKeySwitches[accessFirst],
          "Disp_ImageSetInstanceID");

        GOHWObject *pPage = m_hw.GetObjectByRef(
          "DisplayPage", pFirstKeyImageSetInst, "DisplayPageID");

        if (pPage)
          mpDisplays.emplace_back(pPage, nullptr);
      } else
        for (GOHWObject *pImageKeyboard : mpImageKeyboards) {
          GOHWObject *pPage = m_hw.GetObjectByRef(
            "DisplayPage", pImageKeyboard, "KeyGen_DisplayPageID");
          bool isPageUsed = false;

          for (const auto &display : mpDisplays)
            isPageUsed = isPageUsed || display.first == pPage;
          if (pPage && !isPageUsed)
            mpDisplays.emplace_back(pPage, pImageKeyboard);
        }
    }

    for (const auto &display : mpDisplays)
      for (unsigned layoutId = 0; layoutId <= m_MaxLayoutId; layoutId++) {
        GOHWObject *pPage = display.first;
        GOHWObject *pImageKeyboard = display.second;
        const std::string layoutPrefix
          = "AlternateScreenLayout" + std::to_string(layoutId) + "_";
        const std::string &panelUid = pPage->goPanelUids[layoutId];

        if (
          !panelUid.empty()
          && (layoutId == 0 || (dispMode == 1 && m_hw.GetObjectByRef("ImageSet", pFirstKeyImageSetInst, layoutPrefix + "ImageSetID")) || (dispMode == 2 && m_hw.GetObjectByRef("KeyImageSet", pImageKeyboard, "KeyGen_" + layoutPrefix + "KeyImageSetID")))) {
          const std::string elementUid = NewPanelElement(panelUid);
          GOHauptwerkGoSection &element = Section(elementUid);

          element.Set("Type", "Manual");
          element.Set("Manual", zfill3(manualId));
          if (accessFirst > logicalFirst) {
            element.SetInt("DisplayKeys", accessLast - accessFirst + 1);
            element.SetInt("DisplayFirstNote", accessFirst);
          }
          for (const auto &mapping : keyDivMapping)
            if (mapping.first != mapping.second)
              element.SetInt(
                "DisplayKey" + zfill3(mapping.first - accessFirst + 1),
                mapping.second);

          if (dispMode == 1) {
            // the key images are defined for each key
            std::optional<int> xPosRef;

            for (int note = accessFirst; note <= accessLast; note++) {
              auto it = mpKeySwitches.find(note);

              if (it != mpKeySwitches.end()) {
                auto itNext = mpKeySwitches.find(note + 1);
                GOHWObject *pNextSwitch
                  = note < accessLast && itNext != mpKeySwitches.end()
                  ? itNext->second
                  : nullptr;

                xPosRef = BuildManualKeyImageBySwitch(
                  it->second,
                  pNextSwitch,
                  element,
                  manualUid,
                  note - accessFirst + 1,
                  layoutId,
                  xPosRef);
              }
            }
          } else {
            // the key images are defined for one octave + the first and the
            // last keys
            GOHWObject *pKeyImageSet = m_hw.GetObjectByRef(
              "KeyImageSet",
              pImageKeyboard,
              layoutId == 0 ? std::string("KeyGen_KeyImageSetID")
                            : "KeyGen_" + layoutPrefix + "KeyImageSetID");

            element.SetInt(
              "PositionX",
              GOHWObject::getInt(
                pImageKeyboard,
                layoutId == 0
                  ? std::string("KeyGen_DispKeyboardLeftXPos")
                  : "KeyGen_" + layoutPrefix + "DispKeyboardLeftXPos",
                0));
            element.SetInt(
              "PositionY",
              GOHWObject::getInt(
                pImageKeyboard,
                layoutId == 0
                  ? std::string("KeyGen_DispKeyboardTopYPos")
                  : "KeyGen_" + layoutPrefix + "DispKeyboardTopYPos",
                0));
            if (pKeyImageSet) {
              pKeyImageSet->keyUpImageIndex = GOHWObject::getInt(
                pKeyImageSet, "ImageIndexWithinImageSets_Disengaged", 1);
              pKeyImageSet->keyDownImageIndex = GOHWObject::getInt(
                pKeyImageSet, "ImageIndexWithinImageSets_Engaged", 2);

              auto fSetWidth = [&](
                                 const KeyDisplayAttributes &attrs,
                                 const std::string &goType) {
                const std::string *pWidth = GOHWObject::findAttr(
                  pKeyImageSet,
                  std::string("HorizSpacingPixels_") + attrs.hwHSpacing);

                if (pWidth && GOHWObject::parseInt(*pWidth))
                  element.SetInt(
                    "Width_" + goType, *GOHWObject::parseInt(*pWidth));
              };

              // the first key
              const KeyDisplayAttributes &firstAttrs
                = KEY_DISPLAY_ATTRIBUTES[accessFirst % 12];
              const std::string firstGoType
                = std::string("First") + firstAttrs.goType;

              BuildManualKeyImageByKeyType(
                pKeyImageSet,
                firstAttrs.hwTypeFirst,
                element,
                firstGoType,
                layoutId);
              fSetWidth(firstAttrs, firstGoType);
              element.SetInt("Offset_" + firstGoType, 0);

              // the 12 keys of an octave
              for (const KeyDisplayAttributes &attrs : KEY_DISPLAY_ATTRIBUTES) {
                BuildManualKeyImageByKeyType(
                  pKeyImageSet, attrs.hwType, element, attrs.goType, layoutId);
                fSetWidth(attrs, attrs.goType);
                element.SetInt(std::string("Offset_") + attrs.goType, 0);
              }

              // the last key (its width is not needed)
              const KeyDisplayAttributes &lastAttrs
                = KEY_DISPLAY_ATTRIBUTES[accessLast % 12];
              const std::string lastGoType
                = std::string("Last") + lastAttrs.goType;

              BuildManualKeyImageByKeyType(
                pKeyImageSet,
                lastAttrs.hwTypeLast,
                element,
                lastGoType,
                layoutId);
              element.SetInt("Offset_" + lastGoType, 0);
            }
          }
        }
      }
  }
  return manualUid;
}

void GOHauptwerkConverter::BuildManualKeyImageByKeyType(
  GOHWObject *pKeyImageSet,
  const std::string &hwKeyType,
  GOHauptwerkGoSection &panelElement,
  const std::string &goKeyType,
  unsigned layoutId) {
  GOHWObject *pImageSet = m_hw.GetObjectByRef(
    "ImageSet", pKeyImageSet, "KeyShapeImageSetID_" + hwKeyType);

  if (pImageSet) {
    ImageAttributes image;

    GetImageAttributes(
      pImageSet, image, pKeyImageSet->keyUpImageIndex, layoutId);
    if (image.bitmapFile)
      panelElement.Set("ImageOff_" + goKeyType, *image.bitmapFile);
    if (image.maskFile)
      panelElement.Set("MaskOff_" + goKeyType, *image.maskFile);
    GetImageAttributes(
      pImageSet, image, pKeyImageSet->keyDownImageIndex, layoutId);
    if (image.bitmapFile)
      panelElement.Set("ImageOn_" + goKeyType, *image.bitmapFile);
    if (image.maskFile)
      panelElement.Set("MaskOn_" + goKeyType, *image.maskFile);
    EnsureSameOnOffImageSizes(
      "key " + goKeyType,
      "ImageOn_" + goKeyType,
      "ImageOff_" + goKeyType,
      "MaskOn_" + goKeyType,
      "MaskOff_" + goKeyType,
      panelElement);
  }
}

std::optional<int> GOHauptwerkConverter::BuildManualKeyImageBySwitch(
  GOHWObject *pSwitch,
  GOHWObject *pNextSwitch,
  GOHauptwerkGoSection &panelElement,
  const std::string &manualUid,
  int goKeyNb,
  unsigned layoutId,
  std::optional<int> xPosRef) {
  GOHWObject *pImageSetInst = m_hw.GetObjectByRef(
    "ImageSetInstance", pSwitch, "Disp_ImageSetInstanceID");

  if (pImageSetInst) {
    // OdfEdit uses 2 for the released and 1 for the pressed key by default,
    // the Hauptwerk defaults are 1 (disengaged) and 2 (engaged)
    const int keyUpIndex
      = GOHWObject::getInt(pSwitch, "Disp_ImageSetIndexDisengaged", 1);
    const int keyDownIndex
      = GOHWObject::getInt(pSwitch, "Disp_ImageSetIndexEngaged", 2);
    const std::string keyPrefix = "Key" + zfill3(goKeyNb);
    ImageAttributes image;

    pSwitch->SetGoUid(manualUid);
    pImageSetInst->SetGoUid(manualUid);

    GetImageAttributes(pImageSetInst, image, keyUpIndex, layoutId);
    if (goKeyNb == 1) {
      // the position of the manual is the position of its first key
      panelElement.SetInt("PositionX", image.leftX);
      panelElement.SetInt("PositionY", image.topY);
    }
    if (image.bitmapFile)
      panelElement.Set(keyPrefix + "ImageOff", *image.bitmapFile);
    if (image.maskFile)
      panelElement.Set(keyPrefix + "MaskOff", *image.maskFile);
    GetImageAttributes(pImageSetInst, image, keyDownIndex, layoutId);
    if (image.bitmapFile)
      panelElement.Set(keyPrefix + "ImageOn", *image.bitmapFile);
    if (image.maskFile)
      panelElement.Set(keyPrefix + "MaskOn", *image.maskFile);
    EnsureSameOnOffImageSizes(
      manualUid + " " + keyPrefix,
      keyPrefix + "ImageOn",
      keyPrefix + "ImageOff",
      keyPrefix + "MaskOn",
      keyPrefix + "MaskOff",
      panelElement);

    const int keyImageX = image.leftX;
    std::optional<int> nextKeyImageX;
    GOHWObject *pNextImageSetInst = m_hw.GetObjectByRef(
      "ImageSetInstance", pNextSwitch, "Disp_ImageSetInstanceID");

    if (pNextImageSetInst) {
      ImageAttributes nextImage;

      if (GetImageAttributes(
            pNextImageSetInst, nextImage, keyUpIndex, layoutId))
        nextKeyImageX = nextImage.leftX;
    }

    // the reference position only increases
    xPosRef
      = goKeyNb == 1 || !xPosRef ? keyImageX : std::max(*xPosRef, keyImageX);

    const int keyWidth = !nextKeyImageX || *nextKeyImageX < *xPosRef
      ? 0
      : std::min(*nextKeyImageX - *xPosRef, 500);
    const int keyOffset = std::clamp(keyImageX - *xPosRef, -500, 500);
    const int keyYOffset = image.topY - panelElement.GetInt("PositionY");

    panelElement.SetInt(keyPrefix + "Width", keyWidth);
    panelElement.SetInt(keyPrefix + "Offset", keyOffset);
    if (keyYOffset != 0)
      panelElement.SetInt(
        keyPrefix + "YOffset", std::clamp(keyYOffset, -500, 500));
  }
  return xPosRef;
}

void GOHauptwerkConverter::AddManualNoisePipe(
  std::map<int, std::map<int, NoisePipes>> &ioPipesByChannel,
  GOHWObject *pPipe,
  int midiNote,
  bool isAttack) {
  const bool isRelease = IsNoiseRelease(pPipe, !isAttack);
  NoisePipes &pipes = ioPipesByChannel[GetPipeAudioChannelId(pPipe)][midiNote];

  if (isRelease)
    pipes.p_Release = pPipe;
  else
    pipes.p_Attack = pPipe;
}

void GOHauptwerkConverter::BuildManualNoise(GOHWObject *pKeyboard) {
  const std::string manualUid = pKeyboard->goUid;

  if (!manualUid.empty() && m_go.count(manualUid)) {
    GOHauptwerkGoSection &manual = m_go[manualUid];
    const int nKeys = manual.GetInt("NumberOfAccessibleKeys");
    const int firstNote = manual.GetInt("FirstAccessibleKeyMIDINoteNumber");
    GOHWObject *pDivision = pKeyboard->p_Division;
    // audio channel -> midi note -> attack and release pipes
    std::map<int, std::map<int, NoisePipes>> pipesByChannel;

    auto fAddSwitchPipes = [&](GOHWObject *pSwitch, int midiNote) {
      for (GOHWObject *pPipe : m_hw.GetLinked(pSwitch, "Pipe_SoundEngine01"))
        for (GOHWObject *pLayer :
             m_hw.GetLinked(pPipe, "Pipe_SoundEngine01_Layer"))
          // a layer with a release sample is a key release noise
          AddManualNoisePipe(
            pipesByChannel,
            pPipe,
            midiNote,
            !m_hw.GetFirstLinked(pLayer, "Pipe_SoundEngine01_ReleaseSample"));
    };

    if (pDivision) {
      // key noises defined with Division / Stop / StopRank
      for (GOHWObject *pStop : m_hw.GetLinked(pDivision, "Stop"))
        for (GOHWObject *pStopRank : m_hw.GetLinked(pStop, "StopRank")) {
          const int actionType
            = GOHWObject::getInt(pStopRank, "ActionTypeCode", 1);
          const int actionEffect
            = GOHWObject::getInt(pStopRank, "ActionEffectCode", 1);
          GOHWObject *pRank = m_hw.GetObjectByRef("Rank", pStopRank, "RankID");

          if (
            actionType == 1 && (actionEffect == 2 || actionEffect == 3)
            && pRank) {
            const int nMapped = GOHWObject::getInt(
              pStopRank, "NumberOfMappedDivisionInputNodes", nKeys);
            const int firstMappedDivNote = GOHWObject::getInt(
              pStopRank, "MIDINoteNumOfFirstMappedDivisionInputNode", 36);
            const int increment = GOHWObject::getInt(
              pStopRank, "MIDINoteNumIncrementFromDivisionToRank", 0);
            const int firstMappedPipeNote = firstMappedDivNote + increment;
            int nFound = 0;

            for (GOHWObject *pPipe :
                 m_hw.GetLinked(pRank, "Pipe_SoundEngine01"))
              if (nFound < nMapped) {
                const int pipeNote
                  = GOHWObject::getInt(pPipe, "NormalMIDINoteNumber", 60);

                if (
                  pipeNote >= firstMappedPipeNote
                  && pipeNote < firstMappedPipeNote + nMapped) {
                  AddManualNoisePipe(
                    pipesByChannel,
                    pPipe,
                    pipeNote - increment,
                    actionEffect == 2);
                  nFound++;
                }
              }
          }
        }

      // key noises defined with Division / DivisionInput / Switch
      for (GOHWObject *pDivInput : m_hw.GetLinked(pDivision, "DivisionInput")) {
        const int midiNote
          = GOHWObject::getInt(pDivInput, "NormalMIDINoteNumber", 60);
        GOHWObject *pSwitch
          = m_hw.GetObjectByRef("Switch", pDivInput, "SwitchID");

        if (pSwitch) {
          fAddSwitchPipes(pSwitch, midiNote);
          // an inverting linkage triggers a noise on the key release
          for (GOHWObject *pLinkage : m_hw.GetLinked(pSwitch, "SwitchLinkage"))
            if (
              GOHWObject::getStr(pLinkage, "SourceSwitchLinkIfEngaged")
              == "N") {
              GOHWObject *pPipe = m_hw.GetFirstLinked(
                m_hw.GetObjectByRef("Switch", pLinkage, "DestSwitchID"),
                "Pipe_SoundEngine01");

              if (pPipe)
                AddManualNoisePipe(pipesByChannel, pPipe, midiNote, false);
            }
        }
      }
    }

    // key noises defined with Keyboard / KeyboardKey / Switch
    for (GOHWObject *pKey : m_hw.GetLinked(pKeyboard, "KeyboardKey")) {
      const int midiNote = GOHWObject::getInt(pKey, "NormalMIDINoteNumber", 60);
      GOHWObject *pSwitch = m_hw.GetObjectByRef("Switch", pKey, "SwitchID");

      if (pSwitch) {
        fAddSwitchPipes(pSwitch, midiNote);
        for (GOHWObject *pLinkage : m_hw.GetLinked(
               pSwitch, "SwitchLinkage", GOHauptwerkOdf::TO_CHILD, "ID")) {
          const int engageCode
            = GOHWObject::getInt(pLinkage, "EngageLinkActionCode", 1);
          const int disengageCode
            = GOHWObject::getInt(pLinkage, "DisengageLinkActionCode", 2);

          if (
            (engageCode == 4 && disengageCode == 7)
            || (engageCode == 7 && disengageCode == 4)) {
            GOHWObject *pPipe = m_hw.GetFirstLinked(
              m_hw.GetObjectByRef("Switch", pLinkage, "DestSwitchID"),
              "Pipe_SoundEngine01");

            if (pPipe)
              AddManualNoisePipe(
                pipesByChannel, pPipe, midiNote, engageCode == 4);
          }
        }
      }
    }

    // one noise stop per audio channel
    for (auto &channel : pipesByChannel) {
      std::vector<GOHWObject *> mpAttackPipes;
      std::vector<GOHWObject *> mpReleasePipes;

      for (int note = firstNote; note < firstNote + nKeys; note++) {
        auto it = channel.second.find(note);

        mpAttackPipes.push_back(
          it != channel.second.end() ? it->second.p_Attack : nullptr);
        mpReleasePipes.push_back(
          it != channel.second.end() ? it->second.p_Release : nullptr);
      }

      std::optional<GOHauptwerkGoSection> stopAttrs
        = BuildStopNoisesAttributes(mpAttackPipes, mpReleasePipes);

      if (stopAttrs) {
        const std::string stopUid = GetFreeUidInManual(manualUid, "Stop");
        GOHauptwerkGoSection &stop = Section(stopUid);

        stop = std::move(*stopAttrs);
        stop.Set("Name", m_go[manualUid].Get("Name") + " keys noise");
        // engaged by default and not reset by the general cancel
        stop.Set("DefaultToEngaged", "Y");
        stop.Set("GCState", "-1");
        AddChild(manualUid, stopUid);

        // the rank of the first attack pipe and the ranks of the release pipes
        bool isAttackRankMarked = false;

        for (GOHWObject *pPipe : mpAttackPipes)
          if (pPipe && !isAttackRankMarked) {
            GOHWObject *pRank = m_hw.GetObjectByRef("Rank", pPipe, "RankID");

            if (pRank)
              pRank->SetGoUid(stopUid);
            isAttackRankMarked = true;
          }
        for (GOHWObject *pPipe : mpReleasePipes)
          if (pPipe) {
            GOHWObject *pRank = m_hw.GetObjectByRef("Rank", pPipe, "RankID");

            if (pRank)
              pRank->SetGoUid(stopUid);
          }
      }
    }
  }
}
