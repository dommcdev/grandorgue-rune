/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-3.0 or later (https://www.gnu.org/licenses/gpl-3.0.html), as
 * a port of OdfEdit (https://github.com/GrandOrgue/OdfEdit).
 */

/*
 * A C++ port of the Hauptwerk to GrandOrgue ODF converter of OdfEdit by Eric
 * Turpault (https://github.com/GrandOrgue/OdfEdit, class C_ODF_HW2GO). This
 * file contains the conversion driver (GO_ODF_build_from_HW_ODF), the organ,
 * panels, images and labels building and the final passes.
 */

#include "GOHauptwerkConverter.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <wx/file.h>
#include <wx/filename.h>
#include <wx/intl.h>

#include "GOBuffer.h"
#include "GOCompress.h"
#include "GOHash.h"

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

/** @return the number of the UTF-8 characters in the string */
unsigned utf8_length(const std::string &str) {
  unsigned n = 0;

  for (unsigned char c : str)
    if ((c & 0xC0) != 0x80)
      n++;
  return n;
}

/**
 * Approximates the size of a text in pixels. OdfEdit measures it with a tk
 * font of the given size in points; here the average character width of
 * Arial is used.
 */
void measure_text(
  const std::string &text, int fontSize, bool isBold, int &outW, int &outH) {
  const double emPixels = fontSize * 4.0 / 3.0;

  outW = (int)std::lround(emPixels * (isBold ? 0.6 : 0.55) * utf8_length(text));
  outH = (int)std::lround(emPixels * 1.15);
}

void replace_all(
  std::string &str, const std::string &from, const std::string &to) {
  for (size_t pos = str.find(from); pos != std::string::npos;
       pos = str.find(from, pos + to.size()))
    str.replace(pos, from.size(), to);
}

const std::string WX_ORGAN = "Organ";

} // namespace

void GOHauptwerkConverter::AddWarning(const std::string &message) {
  m_warnings.push_back(message);
}

bool GOHauptwerkConverter::isHauptwerkOdfPath(const wxString &path) {
  const wxString lower = path.Lower();

  return lower.EndsWith(wxT(".organ_hauptwerk_xml"))
    || lower.EndsWith(wxT(".organ.hauptwerk.xml"));
}

void GOHauptwerkConverter::readOdfFile(
  const wxString &path, std::string &outXml, wxString &outHash) {
  wxFile file;

  if (!wxFileExists(path) || !file.Open(path))
    throw wxString::Format(_("Failed to open file '%s'"), path);

  const wxFileOffset length = file.Length();
  GOBuffer<uint8_t> data(length > 0 ? (size_t)length : 0);

  if (length > 0 && file.Read(data.get(), data.GetSize()) != length)
    throw wxString::Format(_("Failed to read file '%s'"), path);
  file.Close();

  GOHash hash;

  hash.Update(data.get(), data.GetSize());
  outHash = hash.getStringHash();
  if (isBufferCompressed(data) && !uncompressBuffer(data))
    throw wxString::Format(_("Failed to decompress file '%s'"), path);
  outXml.assign((const char *)data.get(), data.GetSize());
}

bool GOHauptwerkConverter::AddChild(
  const std::string &parentUid, const std::string &childUid) {
  auto it = m_go.find(parentUid);
  bool isAdded = false;

  if (it != m_go.end() && !childUid.empty()) {
    auto &childUids = it->second.childUids;

    if (
      std::find(childUids.begin(), childUids.end(), childUid)
      == childUids.end()) {
      childUids.push_back(childUid);
      isAdded = true;
    }
  }
  return isAdded;
}

int GOHauptwerkConverter::CountChildren(
  const std::string &parentUid, const std::string &type) {
  auto it = m_go.find(parentUid);
  int n = 0;

  if (it != m_go.end())
    for (const std::string &childUid : it->second.childUids)
      if (
        childUid.size() > 3 && childUid.substr(0, childUid.size() - 3) == type)
        n++;
  return n;
}

void GOHauptwerkConverter::ApplyChildrenRefs(const std::string &parentUid) {
  GOHauptwerkGoSection &parent = m_go[parentUid];
  std::vector<std::string> childUids = parent.childUids;

  std::sort(childUids.begin(), childUids.end());
  for (const std::string &childUid : childUids) {
    const std::string childType = childUid.substr(0, childUid.size() - 3);
    const std::string nbAttr = childType == "Switch"
      ? std::string("NumberOfSwitches")
      : "NumberOf" + childType + "s";
    const int nb = parent.Inc(nbAttr);

    parent.Set(childType + zfill3(nb), last3(childUid));
  }
}

void GOHauptwerkConverter::ConvertDivisionalRefs() {
  for (auto &entry : m_go)
    if (entry.first.rfind("Divisional", 0) == 0) {
      GOHauptwerkGoSection &divisional = entry.second;
      auto itManual = m_go.find(divisional.manualUid);

      for (auto &attr : divisional.attributes)
        if (
          attr.first.size() == 9 && attr.first.rfind("Switch", 0) == 0
          && itManual != m_go.end()) {
          const bool isNegative = !attr.second.empty() && attr.second[0] == '-';
          const std::string switchId
            = isNegative ? attr.second.substr(1) : attr.second;
          std::string foundNb;

          for (const auto &manAttr : itManual->second.attributes)
            if (
              foundNb.empty() && manAttr.first.size() == 9
              && manAttr.first.rfind("Switch", 0) == 0
              && manAttr.second == switchId)
              foundNb = last3(manAttr.first);
          if (foundNb.empty())
            AddWarning(
              "Switch" + switchId + " controlled by " + entry.first
              + " is not mentioned in " + divisional.manualUid);
          else
            attr.second = (isNegative ? "-" : "") + foundNb;
        }
    }

  // the divisional buttons refer to the number of the divisional in its
  // manual (OdfEdit takes the two last digits of the divisional uid, which is
  // wrong with more than 9 manuals or 98 divisionals)
  for (auto &entry : m_go)
    if (!entry.second.divisionalUid.empty()) {
      auto itManual = m_go.find(entry.second.manualUid);
      const std::string divisionalId = last3(entry.second.divisionalUid);

      if (itManual != m_go.end())
        for (const auto &manAttr : itManual->second.attributes)
          if (
            manAttr.first.size() == 13
            && manAttr.first.rfind("Divisional", 0) == 0
            && manAttr.second == divisionalId)
            entry.second.Set("Divisional", last3(manAttr.first));
    }
}

std::string GOHauptwerkConverter::GetFreeUidInManual(
  const std::string &manualUid, const std::string &type) {
  const int manualId = std::atoi(last3(manualUid).c_str());
  const int objectId = CountChildren(manualUid, type) + 1;
  std::string uid;

  if (manualId <= 9 && objectId <= 98) {
    // the first digit of the uid is the manual id, the two other ones are for
    // the object number in the manual. 99 is left free as OdfEdit does.
    char buf[32];

    snprintf(buf, sizeof(buf), "%d%02d", manualId, objectId);
    uid = type + buf;
  }
  if (uid.empty() || m_ReservedUids.count(uid)) {
    // allocate an extended uid
    uid = type + zfill3(m_ExtObjectId);
    while ((m_go.count(uid) || m_ReservedUids.count(uid))
           && m_ExtObjectId < 998)
      uid = type + zfill3(++m_ExtObjectId);
  }
  m_ReservedUids.insert(uid);
  return uid;
}

void GOHauptwerkConverter::SetEnclosuresMidiInputNumbers() {
  std::map<std::string, int> positionSums;

  for (const auto &entry : m_go) {
    const std::string &uid = entry.first;
    const GOHauptwerkGoSection &section = entry.second;

    if (
      uid.size() == 18 && uid.rfind("Panel", 0) == 0
      && uid.substr(8, 7) == "Element" && section.Get("Type") == "Enclosure") {
      const std::string enclosureUid = "Enclosure" + section.Get("Enclosure");
      auto itEnclosure = m_go.find(enclosureUid);

      if (
        itEnclosure != m_go.end() && itEnclosure->second.Has("MIDIInputNumber"))
        // a real enclosure (not a voicing slider)
        positionSums[enclosureUid]
          += section.GetInt("PositionX") + section.GetInt("PositionY");
    }
  }

  std::vector<std::pair<int, std::string>> order;

  for (const auto &sum : positionSums)
    order.emplace_back(sum.second, sum.first);
  std::stable_sort(order.begin(), order.end());
  for (unsigned n = order.size(), i = 0; i < n; i++)
    m_go[order[i].second].SetInt("MIDIInputNumber", i + 1);
}

std::optional<std::string> GOHauptwerkConverter::ConvertFileName(
  const std::string *pHwFileName, std::optional<int> packageId) {
  std::optional<std::string> res;

  if (pHwFileName && !pHwFileName->empty()) {
    std::string name = *pHwFileName;

    replace_all(name, "\\", "/");
    replace_all(name, "//", "/");
    while (!name.empty() && name[0] == '/')
      name.erase(0, 1);

    const int pkgId = packageId.value_or(0);
    char pkgDir[16];

    snprintf(pkgDir, sizeof(pkgDir), "%06d", pkgId);

    const wxString relPath = wxT("OrganInstallationPackages/")
      + wxString(pkgDir) + wxT("/") + wxString::FromUTF8(name.c_str());
    const std::optional<wxString> actual
      = m_files.ResolveCaseInsensitive(m_SampleSetDir, relPath);

    if (actual) {
      wxString goPath = wxT("../") + *actual;

      goPath.Replace(wxT("/"), wxT("\\"));
      res = std::string(goPath.utf8_str());
    } else if (pkgId >= 10) {
      // the packages below 10 are the built-in Hauptwerk packages, their files
      // are not expected in the sample set
      m_NMissingFiles++;
      AddWarning(
        "in package ID " + std::to_string(pkgId)
        + ", file not found: " + *pHwFileName);
    }
  }
  return res;
}

wxString GOHauptwerkConverter::GetAbsolutePath(
  const std::string &goFileName) const {
  wxString path = wxString::FromUTF8(goFileName.c_str());

  path.Replace(wxT("\\"), wxString(wxFileName::GetPathSeparator()));
  return m_OdfDir + wxFileName::GetPathSeparator() + path;
}

std::optional<GOHauptwerkFiles::ImageSize> GOHauptwerkConverter::GetImageSize(
  const std::string &goFileName) {
  auto it = m_ImageSizes.find(goFileName);

  if (it == m_ImageSizes.end())
    it = m_ImageSizes
           .emplace(
             goFileName,
             GOHauptwerkFiles::readImageSize(GetAbsolutePath(goFileName)))
           .first;
  return it->second;
}

bool GOHauptwerkConverter::IsSameImageSize(
  const std::string &goFileName1, const std::string &goFileName2) {
  const std::optional<GOHauptwerkFiles::ImageSize> size1
    = GetImageSize(goFileName1);
  const std::optional<GOHauptwerkFiles::ImageSize> size2
    = GetImageSize(goFileName2);

  // the unknown sizes can't be checked
  return !size1 || !size2
    || (size1->width == size2->width && size1->height == size2->height);
}

void GOHauptwerkConverter::EnsureSameOnOffImageSizes(
  const std::string &elementUid,
  const std::string &onKey,
  const std::string &offKey,
  const std::string &onMaskKey,
  const std::string &offMaskKey,
  GOHauptwerkGoSection &ioElement) {
  // GrandOrgue requires the same sizes, Hauptwerk does not
  if (
    ioElement.Has(onKey) && ioElement.Has(offKey)
    && !IsSameImageSize(ioElement.Get(onKey), ioElement.Get(offKey))) {
    AddNote(
      elementUid + ": " + ioElement.Get(onKey)
      + " has not the size of the disengaged image, which is used instead");
    ioElement.Set(onKey, ioElement.Get(offKey));
    if (ioElement.Has(offMaskKey))
      ioElement.Set(onMaskKey, ioElement.Get(offMaskKey));
    else
      ioElement.Erase(onMaskKey);
  }
}

bool GOHauptwerkConverter::GetImageAttributes(
  GOHWObject *pObj,
  ImageAttributes &outAttrs,
  std::optional<int> imageIndex,
  unsigned layoutId) {
  GOHWObject *pImageSetInst = nullptr;
  GOHWObject *pImageSet = nullptr;
  const std::string layoutPrefix
    = "AlternateScreenLayout" + std::to_string(layoutId) + "_";

  outAttrs = ImageAttributes();
  if (pObj && pObj->type == "ImageSetInstance") {
    pImageSetInst = pObj;
    pImageSet = m_hw.GetObjectByRef(
      "ImageSet",
      pImageSetInst,
      layoutId == 0 ? std::string("ImageSetID") : layoutPrefix + "ImageSetID");
    if (pImageSet) {
      outAttrs.name = GOHWObject::getStr(pImageSetInst, "Name");
      outAttrs.leftX = GOHWObject::getInt(
        pImageSetInst,
        layoutId == 0 ? std::string("LeftXPosPixels")
                      : layoutPrefix + "LeftXPosPixels",
        0);
      outAttrs.topY = GOHWObject::getInt(
        pImageSetInst,
        layoutId == 0 ? std::string("TopYPosPixels")
                      : layoutPrefix + "TopYPosPixels",
        0);
      outAttrs.widthTiling = GOHWObject::getInt(
        pImageSetInst,
        layoutId == 0 ? std::string("RightXPosPixelsIfTiling")
                      : layoutPrefix + "RightXPosPixelsIfTiling");
      // some sample sets define 0 to mean None
      if (outAttrs.widthTiling == 0)
        outAttrs.widthTiling.reset();
      outAttrs.heightTiling = GOHWObject::getInt(
        pImageSetInst,
        layoutId == 0 ? std::string("BottomYPosPixelsIfTiling")
                      : layoutPrefix + "BottomYPosPixelsIfTiling");
      if (outAttrs.heightTiling == 0)
        outAttrs.heightTiling.reset();
    }
  } else if (pObj && pObj->type == "ImageSet") {
    pImageSet = pObj;
    outAttrs.name = GOHWObject::getStr(pImageSet, "Name");
  }

  if (pImageSet) {
    if (!imageIndex)
      imageIndex
        = GOHWObject::getInt(pImageSetInst, "DefaultImageIndexWithinSet", 1);
    outAttrs.width = outAttrs.widthTiling
      ? outAttrs.widthTiling
      : GOHWObject::getInt(pImageSet, "ImageWidthPixels");
    outAttrs.height = outAttrs.heightTiling
      ? outAttrs.heightTiling
      : GOHWObject::getInt(pImageSet, "ImageHeightPixels");
    outAttrs.clickLeft
      = GOHWObject::getInt(pImageSet, "ClickableAreaLeftRelativeXPosPixels");
    outAttrs.clickRight
      = GOHWObject::getInt(pImageSet, "ClickableAreaRightRelativeXPosPixels");
    outAttrs.clickTop
      = GOHWObject::getInt(pImageSet, "ClickableAreaTopRelativeYPosPixels");
    outAttrs.clickBottom
      = GOHWObject::getInt(pImageSet, "ClickableAreaBottomRelativeYPosPixels");
    if (
      outAttrs.width && outAttrs.clickRight
      && *outAttrs.clickRight > *outAttrs.width - 1)
      outAttrs.clickRight = *outAttrs.width - 1;
    if (
      outAttrs.height && outAttrs.clickBottom
      && *outAttrs.clickBottom > *outAttrs.height - 1)
      outAttrs.clickBottom = *outAttrs.height - 1;
    outAttrs.packageId = GOHWObject::getInt(pImageSet, "InstallationPackageID");
    outAttrs.maskFile = ConvertFileName(
      GOHWObject::findAttr(pImageSet, "TransparencyMaskBitmapFilename"),
      outAttrs.packageId);

    bool isFound = false;

    for (GOHWObject *pElement : m_hw.GetLinked(pImageSet, "ImageSetElement"))
      if (
        !isFound
        && GOHWObject::getInt(pElement, "ImageIndexWithinSet", 1)
          == *imageIndex) {
        outAttrs.bitmapFile = ConvertFileName(
          GOHWObject::findAttr(pElement, "BitmapFilename"), outAttrs.packageId);
        isFound = true;
      }
  }
  return pImageSet;
}

void GOHauptwerkConverter::GetTextAttributes(
  GOHWObject *pTextInst, TextAttributes &outAttrs) {
  GOHWObject *pStyle
    = m_hw.GetObjectByRef("TextStyle", pTextInst, "TextStyleID");

  outAttrs.text = GOHWObject::getStr(pTextInst, "Text", "?");
  outAttrs.x = GOHWObject::getInt(pTextInst, "XPosPixels", 0);
  outAttrs.y = GOHWObject::getInt(pTextInst, "YPosPixels", 0);
  outAttrs.posRelativeToImage = GOHWObject::getStr(
    pTextInst, "PosRelativeToTopLeftOfImageSetInstance", "N");
  outAttrs.boxWidth
    = GOHWObject::getInt(pTextInst, "BoundingBoxWidthPixelsIfWordWrap", 0);
  outAttrs.boxHeight
    = GOHWObject::getInt(pTextInst, "BoundingBoxHeightPixelsIfWordWrap", 0);
  outAttrs.fontName = GOHWObject::getStr(pStyle, "Face_WindowsName", "Arial");
  outAttrs.fontSize = GOHWObject::getInt(pStyle, "Font_SizePixels", 10);
  outAttrs.fontWeight = GOHWObject::getInt(pStyle, "Font_WeightCode", 2);
  outAttrs.red = GOHWObject::getInt(pStyle, "Colour_Red", 0);
  outAttrs.green = GOHWObject::getInt(pStyle, "Colour_Green", 0);
  outAttrs.blue = GOHWObject::getInt(pStyle, "Colour_Blue", 0);
  outAttrs.hAlign = GOHWObject::getInt(pStyle, "HorizontalAlignmentCode", 0);
  outAttrs.vAlign = GOHWObject::getInt(pStyle, "VerticalAlignmentCode", 1);
  outAttrs.p_ImageSetInstance = m_hw.GetObjectByRef(
    "ImageSetInstance", pTextInst, "AttachedToImageSetInstanceID");
  if (outAttrs.p_ImageSetInstance)
    GetImageAttributes(
      outAttrs.p_ImageSetInstance, outAttrs.image, std::nullopt, 0);
}

std::string GOHauptwerkConverter::NewPanelElement(const std::string &panelUid) {
  const int nb = Section(panelUid).Inc("NumberOfGUIElements");

  return panelUid + "Element" + zfill3(nb);
}

bool GOHauptwerkConverter::BuildOrgan() {
  for (GOHWObject *pPackage : m_hw.GetObjects("RequiredInstallationPackage")) {
    const std::optional<int> packageId
      = GOHWObject::getInt(pPackage, "InstallationPackageID");

    if (packageId) {
      char pkgDir[16];

      snprintf(pkgDir, sizeof(pkgDir), "%06d", *packageId);
      if (!wxDirExists(
            m_SampleSetDir + wxFileName::GetPathSeparator()
            + wxT("OrganInstallationPackages") + wxFileName::GetPathSeparator()
            + pkgDir))
        AddWarning(
          "the installation package ID " + std::to_string(*packageId) + " \""
          + GOHWObject::getStr(pPackage, "Name") + "\" provided by \""
          + GOHWObject::getStr(pPackage, "SupplierName")
          + "\" is not installed in the folder OrganInstallationPackages/"
          + pkgDir + ", some graphical or sound elements may be missing");
    }
  }

  GOHauptwerkGoSection &organ = Organ();

  organ.Set("ChurchName", GOHWObject::getStr(p_General, "Identification_Name"));
  organ.Set(
    "ChurchAddress", GOHWObject::getStr(p_General, "OrganInfo_Location"));
  organ.Set("OrganBuilder", GOHWObject::getStr(p_General, "OrganInfo_Builder"));
  organ.Set(
    "OrganBuildDate", GOHWObject::getStr(p_General, "OrganInfo_BuildDate"));
  organ.Set(
    "OrganComments",
    "Converted on the fly from a Hauptwerk organ definition by GrandOrgue "
    "(a port of the OdfEdit converter by Eric Turpault)");
  organ.Set(
    "RecordingDetails",
    GOHWObject::getStr(p_General, "Control_OrganDefinitionSupplierName"));
  organ.Set("HasPedals", "N");
  for (const char *key :
       {"NumberOfManuals",
        "NumberOfPanels",
        "NumberOfWindchestGroups",
        "NumberOfRanks",
        "NumberOfSwitches",
        "NumberOfEnclosures",
        "NumberOfTremulants",
        "NumberOfGenerals",
        "NumberOfDivisionalCouplers",
        "NumberOfReversiblePistons"})
    organ.SetInt(key, 0);
  organ.Set("GeneralsStoreDivisionalCouplers", "Y");
  organ.Set("DivisionalsStoreTremulants", "Y");
  organ.Set("DivisionalsStoreIntermanualCouplers", "Y");
  organ.Set("DivisionalsStoreIntramanualCouplers", "Y");
  organ.Set("CombinationsStoreNonDisplayedDrawstops", "N");

  p_DefaultDisplayPage = m_hw.GetObjectByRef(
    "DisplayPage", p_General, "SpecialObjects_DefaultDisplayPageID");

  m_OrganBasePitchHz
    = GOHWObject::getFloat(p_General, "AudioEngine_BasePitchHz", 440.0);
  if (m_OrganBasePitchHz <= 0)
    m_OrganBasePitchHz = 440.0;

  // The samples are played at their recorded pitch with the original
  // temperament, as Hauptwerk does at the organ base pitch. OdfEdit sets
  // PitchTuning here, which would detune the organ; the base pitch is only
  // the reference for retuning to the other temperaments.
  const int pitchCorrection
    = (int)(1200.0 * std::log2(m_OrganBasePitchHz / 440.0));

  if (pitchCorrection != 0)
    organ.SetInt("PitchCorrection", pitchCorrection);

  const double gain = GOHWObject::getFloat(
    p_General, "AudioOut_AmplitudeLevelAdjustDecibels", 0);

  if (gain != 0)
    organ.SetFloat("Gain", gain);
  p_General->SetGoUid(WX_ORGAN);
  return p_DefaultDisplayPage;
}

std::string GOHauptwerkConverter::BuildPanel(GOHWObject *pPage) {
  const std::string pageName = GOHWObject::getStr(pPage, "Name");
  std::string resPanelUid;
  std::map<int, std::vector<GOHWObject *>> mpImagesByLayer;
  unsigned nLayouts = 0;
  unsigned layoutNb = 0;

  if (m_hw.GetFirstLinked(pPage, "Keyboard"))
    // the page contains a keyboard: it is the console page
    p_ConsoleDisplayPage = pPage;

  // group the static images by layer number to build them in the same order
  for (GOHWObject *pImageSetInst : m_hw.GetLinked(pPage, "ImageSetInstance"))
    if (pImageSetInst->mpParents.size() == 1)
      mpImagesByLayer[GOHWObject::getInt(pImageSetInst, "ScreenLayerNumber", 1)]
        .push_back(pImageSetInst);

  for (unsigned layoutId = 0; layoutId <= m_MaxLayoutId; layoutId++)
    if (
      layoutId == 0
      || GOHWObject::getStr(
           pPage,
           "AlternateConsoleScreenLayout" + std::to_string(layoutId)
             + "_Include")
        == "Y")
      nLayouts++;

  for (unsigned layoutId = 0; layoutId <= m_MaxLayoutId; layoutId++)
    if (
      layoutId == 0
      || GOHWObject::getStr(
           pPage,
           "AlternateConsoleScreenLayout" + std::to_string(layoutId)
             + "_Include")
        == "Y") {
      std::string panelUid;

      layoutNb++;
      if (layoutId == 0 && pPage == p_DefaultDisplayPage)
        panelUid = "Panel000";
      else
        panelUid = "Panel" + zfill3(Organ().Inc("NumberOfPanels"));
      if (layoutId == 0)
        resPanelUid = panelUid;

      GOHauptwerkGoSection &panel = Section(panelUid);

      panel.Set(
        "Name",
        nLayouts == 1 ? pageName : pageName + " #" + std::to_string(layoutNb));
      panel.Set("HasPedals", "N");
      panel.SetInt("NumberOfGUIElements", 0);
      panel.SetInt("NumberOfImages", 0);
      if (layoutId == 0)
        pPage->SetGoUid(panelUid);
      pPage->goPanelUids[layoutId] = panelUid;

      if (pPage == p_ConsoleDisplayPage) {
        const std::string prefix = layoutId == 0
          ? std::string("Display_ConsoleScreen")
          : "Display_AlternateConsoleScreenLayout" + std::to_string(layoutId)
            + "_";

        panel.SetInt(
          "DispScreenSizeHoriz",
          GOHWObject::getInt(p_General, prefix + "WidthPixels", 0));
        panel.SetInt(
          "DispScreenSizeVert",
          GOHWObject::getInt(p_General, prefix + "HeightPixels", 0));
      } else {
        // updated later by UpdatePanelSize()
        panel.SetInt("DispScreenSizeHoriz", 0);
        panel.SetInt("DispScreenSizeVert", 0);
      }

      panel.Set("DispDrawstopBackgroundImageNum", "1");
      panel.Set("DispDrawstopInsetBackgroundImageNum", "1");
      panel.Set("DispConsoleBackgroundImageNum", "1");
      panel.Set("DispKeyHorizBackgroundImageNum", "1");
      panel.Set("DispKeyVertBackgroundImageNum", "1");
      panel.Set("DispControlLabelFont", "Arial");
      panel.Set("DispShortcutKeyLabelFont", "Arial");
      panel.Set("DispShortcutKeyLabelColour", "Black");
      panel.Set("DispGroupLabelFont", "Arial");
      panel.Set("DispDrawstopCols", "2");
      panel.Set("DispDrawstopRows", "1");
      panel.Set("DispDrawstopColsOffset", "N");
      panel.Set("DispPairDrawstopCols", "N");
      panel.Set("DispExtraDrawstopRows", "0");
      panel.Set("DispExtraDrawstopCols", "0");
      panel.Set("DispButtonCols", "1");
      panel.Set("DispExtraButtonRows", "0");
      panel.Set("DispExtraPedalButtonRow", "N");
      panel.Set("DispButtonsAboveManuals", "N");
      panel.Set("DispExtraDrawstopRowsAboveExtraButtonRows", "N");
      panel.Set("DispTrimAboveManuals", "N");
      panel.Set("DispTrimBelowManuals", "N");
      panel.Set("DispTrimAboveExtraRows", "N");

      for (auto &layerImages : mpImagesByLayer)
        for (GOHWObject *pImageSetInst : layerImages.second)
          BuildImage(pImageSetInst, layoutId, panelUid);
    }
  return resPanelUid;
}

void GOHauptwerkConverter::UpdatePanelSize(
  const std::string &panelUid, int x, int y) {
  GOHauptwerkGoSection &panel = Section(panelUid);

  if (x > panel.GetInt("DispScreenSizeHoriz"))
    panel.SetInt("DispScreenSizeHoriz", x);
  if (y > panel.GetInt("DispScreenSizeVert"))
    panel.SetInt("DispScreenSizeVert", y);
}

void GOHauptwerkConverter::BuildImage(
  GOHWObject *pImageSetInst, unsigned layoutId, const std::string &panelUid) {
  ImageAttributes image;

  if (
    GetImageAttributes(pImageSetInst, image, std::nullopt, layoutId)
    && image.bitmapFile) {
    if (!image.width || !image.height) {
      const std::optional<GOHauptwerkFiles::ImageSize> size
        = GOHauptwerkFiles::readImageSize(GetAbsolutePath(*image.bitmapFile));

      image.width.reset();
      image.height.reset();
      if (size) {
        image.width = size->width;
        image.height = size->height;
      }
    }

    const std::string imageUid
      = panelUid + "Image" + zfill3(Section(panelUid).Inc("NumberOfImages"));
    GOHauptwerkGoSection &goImage = Section(imageUid);
    int maxX = 0;
    int maxY = 0;

    if (image.leftX > 0)
      goImage.SetInt("PositionX", image.leftX);
    if (image.topY > 0)
      goImage.SetInt("PositionY", image.topY);
    if (image.width) {
      goImage.SetInt("Width", *image.width);
      maxX = image.leftX + *image.width;
    }
    if (image.height) {
      goImage.SetInt("Height", *image.height);
      maxY = image.topY + *image.height;
    }
    goImage.Set("Image", *image.bitmapFile);
    if (image.maskFile)
      goImage.Set("Mask", *image.maskFile);
    UpdatePanelSize(panelUid, maxX, maxY);
    pImageSetInst->SetGoUid(imageUid);
  }
}

void GOHauptwerkConverter::BuildLabel(
  GOHWObject *pTextInst, const std::string &panelUid) {
  TextAttributes text;

  GetTextAttributes(pTextInst, text);

  const std::string elementUid = NewPanelElement(panelUid);
  GOHauptwerkGoSection &label = Section(elementUid);
  std::string labelName = text.text;
  int textWidth;
  int textHeight;
  int textAbsX;
  int textAbsY;

  replace_all(labelName, "\r\n", " ");
  replace_all(labelName, "\n", " ");
  label.Set("Type", "Label");
  label.Set("Name", labelName);
  label.SetInt("DispLabelFontSize", text.fontSize);
  label.Set("DispLabelFontName", text.fontName);

  char colour[16];

  snprintf(
    colour,
    sizeof(colour),
    "#%02X%02X%02X",
    std::clamp(text.red, 0, 255),
    std::clamp(text.green, 0, 255),
    std::clamp(text.blue, 0, 255));
  label.Set("DispLabelColour", colour);

  measure_text(
    labelName, text.fontSize, text.fontWeight == 3, textWidth, textHeight);

  // move the position to the left/top of the text according to the alignment
  if (text.hAlign == 0 || text.hAlign == 3)
    text.x -= textWidth / 2;
  else if (text.hAlign == 2)
    text.x -= textWidth;
  if (text.x < 0)
    text.x = 0;
  if (text.vAlign == 0)
    text.y -= textHeight / 2;
  else if (text.vAlign == 2)
    text.y -= textHeight;
  if (text.y < 0)
    text.y = 0;

  if (!text.p_ImageSetInstance || text.posRelativeToImage == "N") {
    textAbsX = text.x;
    textAbsY = text.y;
  } else {
    textAbsX = text.image.leftX + text.x;
    textAbsY = text.image.topY + text.y;
  }

  if (!text.p_ImageSetInstance || !text.image.bitmapFile) {
    // no background image
    label.SetInt("DispImageNum", 0);
    label.SetInt("PositionX", textAbsX);
    label.SetInt("PositionY", textAbsY);
    label.SetInt("Width", textWidth);
    label.SetInt("Height", textHeight);
  } else {
    label.Set("Image", *text.image.bitmapFile);
    if (text.image.maskFile)
      label.Set("Mask", *text.image.maskFile);
    if (!text.image.width || !text.image.height) {
      const std::optional<GOHauptwerkFiles::ImageSize> size
        = GOHauptwerkFiles::readImageSize(
          GetAbsolutePath(*text.image.bitmapFile));

      if (size) {
        text.image.width = size->width;
        text.image.height = size->height;
      }
    }
    label.SetInt("PositionX", text.image.leftX);
    label.SetInt("PositionY", text.image.topY);
    if (text.image.width)
      label.SetInt("Width", *text.image.width);
    if (text.image.height)
      label.SetInt("Height", *text.image.height);
    label.SetInt("TextRectLeft", textAbsX - text.image.leftX);
    label.SetInt("TextRectTop", textAbsY - text.image.topY);
    label.SetInt(
      "TextRectWidth", text.boxWidth > 0 ? text.boxWidth : textWidth);
    label.SetInt(
      "TextRectHeight", text.boxHeight > 0 ? text.boxHeight : textHeight);
    if (
      label.Has("Width")
      && label.GetInt("TextRectLeft") + label.GetInt("TextRectWidth")
        > label.GetInt("Width")) {
      // the text is larger than the image: use the full image rectangle
      label.SetInt("TextRectLeft", 0);
      label.SetInt("TextRectTop", 0);
      label.SetInt("TextRectWidth", label.GetInt("Width"));
      if (label.Has("Height"))
        label.SetInt("TextRectHeight", label.GetInt("Height"));
      else
        label.Erase("TextRectHeight");
    }
  }

  // if the label overlaps another panel element (except a manual or a label)
  // then show the text in this element and remove the label
  const std::string elementPrefix = panelUid + "Element";
  const int labelX = label.GetInt("PositionX");
  const int labelY = label.GetInt("PositionY");
  std::string hostUid;

  for (auto &entry : m_go) {
    const std::string &uid = entry.first;
    GOHauptwerkGoSection &host = entry.second;

    if (
      hostUid.empty() && uid != elementUid && uid.size() == 18
      && uid.rfind(elementPrefix, 0) == 0) {
      const std::string hostType = host.Get("Type");

      if (hostType != "Manual" && hostType != "Label") {
        const bool isPiston = hostType == "General" || hostType == "Divisional"
          || hostType == "GC" || hostType == "Set";
        const int checkWidth
          = host.Has("Width") ? host.GetInt("Width") : (isPiston ? 32 : 65);
        const int checkHeight
          = host.Has("Height") ? host.GetInt("Height") : (isPiston ? 32 : 65);
        const int hostX = host.GetInt("PositionX");
        const int hostY = host.GetInt("PositionY");

        if (
          labelX >= hostX && labelX < hostX + checkWidth && labelY >= hostY
          && labelY < hostY + checkHeight)
          hostUid = uid;
      }
    }
  }

  if (!hostUid.empty()) {
    GOHauptwerkGoSection &host = m_go[hostUid];
    const int labelAbsX = labelX + label.GetInt("TextRectLeft");
    const int labelAbsY = labelY + label.GetInt("TextRectTop");
    const int labelRelX = labelAbsX - host.GetInt("PositionX");
    const int labelRelY = labelAbsY - host.GetInt("PositionY");

    if (!host.hasLabelText) {
      host.Set("DispLabelText", labelName);
      host.hasLabelText = true;
    } else
      host.Set("DispLabelText", host.Get("DispLabelText") + " " + labelName);
    host.SetInt("DispLabelFontSize", 11);
    host.Set("DispLabelColour", "Black");
    // TextBreakWidth=0 would hide the label text
    host.Erase("TextBreakWidth");
    if (host.Get("Type") == "Switch") {
      // remove the images of the switch, else they would hide the text, and
      // use the size of the default GrandOrgue drawstop
      host.Erase("ImageOn");
      host.Erase("ImageOff");
      host.Erase("MaskOn");
      host.Erase("MaskOff");
      for (const char *key :
           {"Width", "Height", "MouseRectWidth", "MouseRectHeight"})
        if (host.Has(key))
          host.SetInt(key, 65);
    }
    if (host.Has("ImageOn")) {
      // place the label inside the hosting element
      if (!host.Has("TextRectLeft") || host.GetInt("TextRectLeft") > labelRelX)
        host.SetInt("TextRectLeft", labelRelX);
      if (!host.Has("TextRectTop") || host.GetInt("TextRectTop") > labelRelY)
        host.SetInt("TextRectTop", labelRelY);
    } else {
      host.Erase("TextRectLeft");
      host.Erase("TextRectTop");
    }
    m_go.erase(elementUid);
    Section(panelUid).Inc("NumberOfGUIElements", -1);
    pTextInst->SetGoUid(hostUid);
  } else {
    pTextInst->SetGoUid(elementUid);
    if (text.p_ImageSetInstance)
      text.p_ImageSetInstance->SetGoUid(elementUid);
  }
}

void GOHauptwerkConverter::Convert(
  const std::string &xml, const wxString &odfPath) {
  wxFileName odfFileName(odfPath);

  odfFileName.MakeAbsolute();
  m_OdfDir = odfFileName.GetPath();
  m_SampleSetDir = wxFileName(m_OdfDir).GetPath();
  m_MaxLayoutId = m_options.areAltLayoutsConverted ? GO_HW_MAX_LAYOUT_ID : 0;

  m_hw.Load(xml);
  m_hw.Link();
  for (const std::string &warning : m_hw.GetWarnings())
    AddWarning(warning);
  p_General = m_hw.GetGeneral();

  const std::vector<GOHWObject *> mpDivisions
    = m_hw.GetObjects("Division", "ID");
  std::vector<GOHWObject *> mpDisplayPages;

  // the crescendo pages are not converted
  for (GOHWObject *pPage : m_hw.GetObjects("DisplayPage", "ID"))
    if (
      to_upper(GOHWObject::getStr(pPage, "Name")).find("CRESC")
      == std::string::npos)
      mpDisplayPages.push_back(pPage);

  if (!BuildOrgan())
    throw wxString(
      _("The Hauptwerk organ definition has no default display page"));

  // each building step is protected as OdfEdit does: a problem with one
  // object does not prevent the conversion of the other ones
  auto fTryBuild = [this](const std::string &what, auto fBuild) {
    try {
      fBuild();
    } catch (const std::exception &e) {
      AddWarning(
        "an issue has occurred when converting " + what + ": " + e.what());
    }
  };

  for (GOHWObject *pPage : mpDisplayPages)
    fTryBuild("the panel " + pPage->uid, [&]() { BuildPanel(pPage); });
  for (GOHWObject *pKeyboard : m_hw.GetObjects("Keyboard", "ID"))
    fTryBuild(
      "the manual " + pKeyboard->uid, [&]() { BuildManual(pKeyboard); });
  for (GOHWObject *pDivision : mpDivisions)
    if (!pDivision->isGoProcessed)
      fTryBuild(
        "the manual " + pDivision->uid, [&]() { BuildManual(pDivision); });
  for (GOHWObject *pCombination : m_hw.GetObjects("Combination"))
    fTryBuild("the combination " + pCombination->uid, [&]() {
      BuildDrawstopControlledObject(pCombination);
    });
  fTryBuild("the master capture combination", [&]() {
    BuildDrawstopControlledObject(p_General);
  });
  for (GOHWObject *pKeyAction :
       m_hw.GetObjects("KeyAction", "SourceKeyboardID"))
    fTryBuild("the coupler " + pKeyAction->uid, [&]() {
      BuildDrawstopControlledObject(pKeyAction);
    });
  for (GOHWObject *pDivision : mpDivisions)
    for (GOHWObject *pStop :
         m_hw.GetLinked(pDivision, "Stop", GOHauptwerkOdf::TO_CHILD, "ID"))
      fTryBuild("the stop " + pStop->uid, [&]() {
        BuildDrawstopControlledObject(pStop);
      });
  for (GOHWObject *pTremulant : m_hw.GetObjects("Tremulant"))
    fTryBuild("the tremulant " + pTremulant->uid, [&]() {
      BuildDrawstopControlledObject(pTremulant);
    });
  for (GOHWObject *pSwitch : m_hw.GetObjects("Switch", "ID"))
    fTryBuild(
      "the switch " + pSwitch->uid, [&]() { BuildSwitchEffects(pSwitch); });
  if (!m_options.areKeyNoisesSkipped)
    for (GOHWObject *pKeyboard : m_hw.GetObjects("Keyboard", "ID"))
      fTryBuild("the key noises of " + pKeyboard->uid, [&]() {
        BuildManualNoise(pKeyboard);
      });
  for (GOHWObject *pPage : mpDisplayPages)
    if (!pPage->goUid.empty())
      for (GOHWObject *pTextInst : m_hw.GetLinked(pPage, "TextInstance"))
        fTryBuild("the label " + pTextInst->uid, [&]() {
          BuildLabel(pTextInst, pPage->goUid);
        });
  if (m_options.areUnusedRanksConverted)
    for (GOHWObject *pRank : m_hw.GetObjects("Rank", "Name"))
      if (!pRank->isGoProcessed)
        fTryBuild("the unused rank " + pRank->uid, [&]() {
          const std::string rankUid = BuildRank(pRank);

          if (!rankUid.empty())
            m_go[rankUid].Set("Name", m_go[rankUid].Get("Name") + " UNUSED");
        });

  std::vector<std::string> uids;

  for (const auto &entry : m_go)
    uids.push_back(entry.first);
  for (const std::string &uid : uids)
    ApplyChildrenRefs(uid);
  ConvertDivisionalRefs();
  SetEnclosuresMidiInputNumbers();
}

GOHauptwerkConverter::OdfContent GOHauptwerkConverter::GetContent() const {
  OdfContent content;

  for (const auto &entry : m_go) {
    auto &group = content[wxString::FromUTF8(entry.first.c_str())];

    for (const auto &attr : entry.second.attributes) {
      wxString value = wxString::FromUTF8(attr.second.c_str());

      value.Replace(wxT("\r"), wxT(" "));
      value.Replace(wxT("\n"), wxT(" "));
      group[wxString::FromUTF8(attr.first.c_str())] = value;
    }
  }
  return content;
}
