/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-3.0 or later (https://www.gnu.org/licenses/gpl-3.0.html), as
 * a port of OdfEdit (https://github.com/GrandOrgue/OdfEdit).
 */

/*
 * A C++ port of the Hauptwerk ODF loading and linking part of OdfEdit by
 * Eric Turpault (https://github.com/GrandOrgue/OdfEdit, class C_ODF_HW2GO,
 * methods HW_ODF_load_from_file, HW_ODF_do_links_between_objects and the
 * HW_ODF_get_xxx helpers).
 */

#include "GOHauptwerkObjects.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>

#include <wx/intl.h>
#include <wx/string.h>

#include "pugixml/pugixml.hpp"

#include "GOHauptwerkAttributeDict.h"

namespace {

/**
 * The values of the attributes omitted in a compact Hauptwerk ODF (Hauptwerk
 * writes only the values different from these defaults). Switch.Clickable is
 * not here: its default is N (the visible switches of the compact AVO Lemmer
 * set all have an explicit Clickable=Y, the invisible ones omit it), as the
 * converter assumes for a missing value.
 */
struct AttributeDefault {
  const char *type;
  const char *name;
  const char *value;
};

const AttributeDefault ATTRIBUTE_DEFAULTS[] = {
  {"DivisionInput", "NormalMIDINoteNumber", "60"},
  {"KeyboardKey", "NormalMIDINoteNumber", "60"},
  {"Pipe_SoundEngine01", "NormalMIDINoteNumber", "60"},
  {"KeyAction", "MIDINoteNumOfFirstSourceKey", "36"},
  {"KeyAction", "NumberOfKeys", "61"},
  {"KeyAction", "ConditionSwitchLinkIfEngaged", "Y"},
  {"SwitchLinkage", "ConditionSwitchLinkIfEngaged", "Y"},
  {"ContinuousControlLinkage", "ConditionSwitchLinkIfEngaged", "Y"},
  {"Pipe_SoundEngine01_ReleaseSample", "ReleaseCrossfadeLengthMs", "45"},
  {"Pipe_SoundEngine01_ReleaseSample", "PhaseAlignAutomatically", "Y"},
  {"Pipe_SoundEngine01_ReleaseSample",
   "LoadSampleRange_EndPositionTypeCode",
   "6"},
  {"Pipe_SoundEngine01_AttackSample",
   "LoadSampleRange_EndPositionTypeCode",
   "6"},
  {"Sample", "Pitch_SpecificationMethodCode", "1"},
  {"WindCompartmentLinkage", "ValveControlTypeCode", "1"},
  {"ContinuousControlDoubleLinkage", "BinaryOperationCode", "3"},
};

const std::string WX_GENERAL = "_General";

std::string trim(const std::string &str) {
  const char *const ws = " \t\r\n";
  const size_t first = str.find_first_not_of(ws);

  return first == std::string::npos
    ? std::string()
    : str.substr(first, str.find_last_not_of(ws) - first + 1);
}

std::string to_lower(const std::string &str) {
  std::string res = str;

  for (char &c : res)
    c = (char)std::tolower((unsigned char)c);
  return res;
}

bool ends_with_ignore_case(const std::string &str, const std::string &suffix) {
  return str.size() >= suffix.size()
    && to_lower(str.substr(str.size() - suffix.size())) == suffix;
}

} // namespace

void GOHWObject::SetGoUid(const std::string &uid) {
  goUid = uid;
  isGoProcessed = true;
}

const std::string *GOHWObject::findAttr(
  const GOHWObject *pObj, const std::string &name) {
  const std::string *pValue = nullptr;

  if (pObj) {
    auto it = pObj->attributes.find(name);

    if (it != pObj->attributes.end())
      pValue = &it->second;
  }
  return pValue;
}

std::string GOHWObject::getStr(
  const GOHWObject *pObj,
  const std::string &name,
  const std::string &defValue) {
  const std::string *pValue = findAttr(pObj, name);

  return pValue ? *pValue : defValue;
}

std::optional<double> GOHWObject::parseFloat(const std::string &str) {
  const std::string trimmed = trim(str);
  std::optional<double> res;

  if (!trimmed.empty()) {
    char *pEnd = nullptr;
    const double value = std::strtod(trimmed.c_str(), &pEnd);

    if (pEnd && *pEnd == '\0' && std::isfinite(value))
      res = value;
  }
  return res;
}

std::optional<int> GOHWObject::parseInt(const std::string &str) {
  const std::string trimmed = trim(str);
  std::optional<int> res;

  if (!trimmed.empty()) {
    char *pEnd = nullptr;
    const long value = std::strtol(trimmed.c_str(), &pEnd, 10);

    if (pEnd && *pEnd == '\0') {
      if (value >= INT_MIN && value <= INT_MAX)
        res = (int)value;
    } else {
      // the compact format may contain numbers like 1.27e+2
      const std::optional<double> fValue = parseFloat(trimmed);

      if (fValue && *fValue >= INT_MIN && *fValue <= INT_MAX)
        res = (int)std::lround(*fValue);
    }
  }
  return res;
}

std::optional<int> GOHWObject::getInt(
  const GOHWObject *pObj, const std::string &name) {
  const std::string *pValue = findAttr(pObj, name);

  return pValue ? parseInt(*pValue) : std::nullopt;
}

int GOHWObject::getInt(
  const GOHWObject *pObj, const std::string &name, int defValue) {
  return getInt(pObj, name).value_or(defValue);
}

std::optional<double> GOHWObject::getFloat(
  const GOHWObject *pObj, const std::string &name) {
  const std::string *pValue = findAttr(pObj, name);

  return pValue ? parseFloat(*pValue) : std::nullopt;
}

double GOHWObject::getFloat(
  const GOHWObject *pObj, const std::string &name, double defValue) {
  return getFloat(pObj, name).value_or(defValue);
}

void GOHauptwerkOdf::AddObject(std::unique_ptr<GOHWObject> oObj) {
  TypeObjects &typeObjects = m_ObjectsByType[oObj->type];
  auto it = typeObjects.mpObjectsById.find(oObj->id);
  GOHWObject *pObj = oObj.get();

  if (it == typeObjects.mpObjectsById.end())
    typeObjects.moObjects.push_back(std::move(oObj));
  else {
    // the same id is defined twice: the last definition replaces the first
    // one at its position as a python dictionary assignment does
    m_warnings.push_back(
      "object " + pObj->uid + " is defined twice, the last one is used");
    for (auto &oExisting : typeObjects.moObjects)
      if (oExisting.get() == it->second)
        oExisting = std::move(oObj);
  }
  typeObjects.mpObjectsById[pObj->id] = pObj;
  if (pObj->type == WX_GENERAL)
    p_General = pObj;
}

void GOHauptwerkOdf::ApplyDefaults(GOHWObject &obj) {
  for (const AttributeDefault &def : ATTRIBUTE_DEFAULTS)
    if (obj.type == def.type && !obj.attributes.count(def.name))
      obj.attributes[def.name] = def.value;
}

void GOHauptwerkOdf::Load(const std::string &data) {
  size_t pos = 0;

  if (
    data.size() >= 3 && (unsigned char)data[0] == 0xEF
    && (unsigned char)data[1] == 0xBB && (unsigned char)data[2] == 0xBF)
    pos = 3;
  while (pos < data.size() && std::isspace((unsigned char)data[pos]))
    pos++;
  if (
    data.compare(pos, 5, "<?xml") != 0
    && data.compare(pos, 10, "<Hauptwerk") != 0)
    throw wxString(
      _("The file is encrypted or is not a Hauptwerk organ definition file"));

  pugi::xml_document doc;
  const pugi::xml_parse_result parseResult
    = doc.load_buffer(data.data(), data.size());

  if (!parseResult)
    throw wxString::Format(
      _("Invalid Hauptwerk organ definition XML: %s at offset %ld"),
      wxString::FromUTF8(parseResult.description()),
      (long)parseResult.offset);

  const pugi::xml_node root = doc.child("Hauptwerk");

  if (!root)
    throw wxString(_("The file is not a Hauptwerk organ definition file"));

  const std::string fileFormat = root.attribute("FileFormat").as_string();

  if (fileFormat == "CustomOrgan")
    throw wxString(
      _("The file is a Hauptwerk custom organ file (organ settings); only "
        "Hauptwerk organ definition files (FileFormat=\"Organ\") are "
        "supported"));
  if (fileFormat != "Organ")
    throw wxString::Format(
      _("The file is not a Hauptwerk organ definition file "
        "(FileFormat=\"%s\")"),
      wxString::FromUTF8(fileFormat.c_str()));
  m_FileFormatVersion = root.attribute("FileFormatVersion").as_string();

  for (const pugi::xml_node typeNode : root.children("ObjectList")) {
    const std::string typeName = typeNode.attribute("ObjectType").as_string();
    const GOHauptwerkAttributeDict::Type *pType
      = GOHauptwerkAttributeDict::findType(typeName);

    if (pType) {
      const std::string type = pType->name;
      const std::string idAttrName = pType->idAttribute;
      int nObjectsInType = 0;

      for (const pugi::xml_node objNode : typeNode.children())
        if (objNode.type() == pugi::node_element) {
          auto oObj = std::make_unique<GOHWObject>();
          std::optional<int> id;

          nObjectsInType++;
          m_NObjects++;
          oObj->type = type;
          for (const pugi::xml_node attrNode : objNode.children())
            if (attrNode.type() == pugi::node_element) {
              std::string attrName = attrNode.name();
              const std::string value = attrNode.child_value();

              if (!value.empty()) {
                if (attrName.size() <= 2) {
                  // the compact format
                  const char *fullName
                    = GOHauptwerkAttributeDict::findAttributeName(
                      *pType, attrName);

                  attrName
                    = fullName ? std::string(fullName) : attrName + "???";
                }
                oObj->attributes[attrName] = value;
                if (!id && attrName == idAttrName) {
                  id = GOHWObject::parseInt(value);
                  if (!id)
                    m_warnings.push_back(
                      "attribute " + attrName + "=" + value
                      + " is not a number in the object " + type + " #"
                      + std::to_string(nObjectsInType));
                }
              }
            }
          if (!id) {
            if (!idAttrName.empty())
              m_warnings.push_back(
                "attribute " + idAttrName + " not found in the object " + type
                + " #" + std::to_string(nObjectsInType));
            id = nObjectsInType;
          }
          oObj->id = *id;
          if (type == WX_GENERAL)
            oObj->uid = WX_GENERAL;
          else {
            char buf[16];

            snprintf(buf, sizeof(buf), "%06d", *id);
            oObj->uid = type + buf;
          }
          ApplyDefaults(*oObj);
          AddObject(std::move(oObj));
        }
    } else
      m_warnings.push_back("unknown object type " + typeName + " ignored");
  }

  if (!p_General)
    throw wxString(
      _("The Hauptwerk organ definition file has no _General object"));

  unsigned nLicensedSamples = 0;

  for (GOHWObject *pSample : GetObjects("Sample")) {
    const std::string fileName = GOHWObject::getStr(pSample, "SampleFilename");

    if (
      ends_with_ignore_case(fileName, ".hbw")
      || ends_with_ignore_case(fileName, ".hbx"))
      throw wxString(
        _("This Hauptwerk sample set is encrypted; only Hauptwerk can play "
          "it"));
    if (
      GOHWObject::getInt(pSample, "LicenceSerialNumRequiredForSampleFile", 0)
      != 0)
      nLicensedSamples++;
  }
  if (nLicensedSamples > 0)
    m_warnings.insert(
      m_warnings.begin(),
      std::to_string(nLicensedSamples)
        + " samples require a Hauptwerk licence serial number; they may be "
          "unusable outside Hauptwerk");
}

GOHWObject *GOHauptwerkOdf::GetObject(const std::string &type, int id) const {
  GOHWObject *pObj = nullptr;
  auto itType = m_ObjectsByType.find(type);

  if (itType != m_ObjectsByType.end()) {
    auto itObj = itType->second.mpObjectsById.find(id);

    if (itObj != itType->second.mpObjectsById.end())
      pObj = itObj->second;
  }
  return pObj;
}

GOHWObject *GOHauptwerkOdf::GetObjectByRef(
  const std::string &type,
  const GOHWObject *pRefObj,
  const std::string &refAttrName) const {
  const std::optional<int> id = GOHWObject::getInt(pRefObj, refAttrName);

  return id ? GetObject(type, *id) : nullptr;
}

void GOHauptwerkOdf::SortObjects(
  std::vector<GOHWObject *> &ioMpObjects,
  const std::string &type,
  const std::string &sortedBy) const {
  if (ioMpObjects.size() > 1 && !sortedBy.empty()) {
    if (sortedBy == "ID")
      std::stable_sort(
        ioMpObjects.begin(),
        ioMpObjects.end(),
        [](const GOHWObject *p1, const GOHWObject *p2) {
          return p1->id < p2->id;
        });
    else {
      // OdfEdit sorts the strings "<value>|<6 digits id>" and drops the
      // objects without the attribute
      std::vector<std::pair<std::string, GOHWObject *>> keys;

      for (GOHWObject *pObj : ioMpObjects) {
        const std::string *pValue = GOHWObject::findAttr(pObj, sortedBy);

        if (pValue)
          keys.emplace_back(
            *pValue + "|" + pObj->uid.substr(type.size()), pObj);
      }
      std::stable_sort(
        keys.begin(), keys.end(), [](const auto &k1, const auto &k2) {
          return k1.first < k2.first;
        });
      ioMpObjects.clear();
      for (auto &key : keys)
        ioMpObjects.push_back(key.second);
    }
  }
}

std::vector<GOHWObject *> GOHauptwerkOdf::GetObjects(
  const std::string &type, const std::string &sortedBy) const {
  std::vector<GOHWObject *> res;
  auto itType = m_ObjectsByType.find(type);

  if (itType != m_ObjectsByType.end())
    for (auto &oObj : itType->second.moObjects)
      res.push_back(oObj.get());
  SortObjects(res, type, sortedBy);
  return res;
}

std::vector<GOHWObject *> GOHauptwerkOdf::GetLinked(
  const GOHWObject *pObj,
  const std::string &type,
  LinkType linkType,
  const std::string &sortedBy) const {
  std::vector<GOHWObject *> res;

  if (pObj)
    for (GOHWObject *pLinked :
         linkType == TO_PARENT ? pObj->mpParents : pObj->mpChildren)
      if (pLinked->type == type)
        res.push_back(pLinked);
  SortObjects(res, type, sortedBy);
  return res;
}

GOHWObject *GOHauptwerkOdf::GetFirstLinked(
  const GOHWObject *pObj, const std::string &type, LinkType linkType) const {
  GOHWObject *pFound = nullptr;

  if (pObj)
    for (GOHWObject *pLinked :
         linkType == TO_PARENT ? pObj->mpParents : pObj->mpChildren)
      if (!pFound && pLinked->type == type)
        pFound = pLinked;
  return pFound;
}

void GOHauptwerkOdf::link(
  GOHWObject *pObj, GOHWObject *pLinked, LinkType linkType) {
  if (pObj && pLinked) {
    GOHWObject *pParent = linkType == TO_CHILD ? pObj : pLinked;
    GOHWObject *pChild = linkType == TO_CHILD ? pLinked : pObj;
    auto &mpChildren = pParent->mpChildren;
    auto &mpParents = pChild->mpParents;

    if (
      std::find(mpChildren.begin(), mpChildren.end(), pChild)
      == mpChildren.end())
      mpChildren.push_back(pChild);
    if (
      std::find(mpParents.begin(), mpParents.end(), pParent) == mpParents.end())
      mpParents.push_back(pParent);
  }
}

void GOHauptwerkOdf::LinkById(
  GOHWObject *pObj,
  const std::string &attrName,
  const std::string &linkedType,
  LinkType linkType) {
  const int id = GOHWObject::getInt(pObj, attrName, 0);

  if (id != 0) {
    GOHWObject *pLinked = GetObject(linkedType, id);

    if (pLinked)
      link(pObj, pLinked, linkType);
    else
      m_warnings.push_back(
        pObj->uid + " - not found reference to object type " + linkedType
        + " with ID " + std::to_string(id));
  }
}

void GOHauptwerkOdf::Link() {
  GOHWObject *pGeneral = p_General;
  const std::string *pName
    = GOHWObject::findAttr(pGeneral, "Identification_Name");

  LinkById(
    pGeneral, "SpecialObjects_DefaultDisplayPageID", "DisplayPage", TO_CHILD);
  LinkById(
    pGeneral, "SpecialObjects_MasterCaptureSwitchID", "Switch", TO_CHILD);
  if (pName)
    pGeneral->attributes["Name"] = *pName;

  for (GOHWObject *pObj : GetObjects("RequiredInstallationPackage"))
    link(pObj, pGeneral, TO_PARENT);
  for (GOHWObject *pObj : GetObjects("DivisionInput")) {
    LinkById(pObj, "DivisionID", "Division", TO_PARENT);
    LinkById(pObj, "SwitchID", "Switch", TO_CHILD);
  }
  for (GOHWObject *pObj : GetObjects("Keyboard")) {
    LinkById(pObj, "KeyGen_DisplayPageID", "DisplayPage", TO_PARENT);
    LinkById(pObj, "Hint_PrimaryAssociatedDivisionID", "Division", TO_CHILD);
    for (unsigned layoutId = 0; layoutId <= GO_HW_MAX_LAYOUT_ID; layoutId++)
      LinkById(
        pObj,
        layoutId == 0 ? std::string("KeyGen_KeyImageSetID")
                      : "KeyGen_AlternateScreenLayout"
            + std::to_string(layoutId) + "_KeyImageSetID",
        "KeyImageSet",
        TO_CHILD);
  }
  for (GOHWObject *pObj : GetObjects("KeyAction")) {
    LinkById(pObj, "SourceKeyboardID", "Keyboard", TO_PARENT);
    LinkById(pObj, "DestKeyboardID", "Keyboard", TO_CHILD);
    LinkById(pObj, "DestDivisionID", "Division", TO_CHILD);
    LinkById(pObj, "ConditionSwitchID", "Switch", TO_PARENT);
  }
  for (GOHWObject *pObj : GetObjects("KeyboardKey")) {
    LinkById(pObj, "KeyboardID", "Keyboard", TO_PARENT);
    LinkById(pObj, "SwitchID", "Switch", TO_PARENT);
  }
  for (GOHWObject *pObj : GetObjects("KeyImageSet")) {
    std::vector<std::string> attrNames;

    for (const auto &attr : pObj->attributes)
      if (attr.first.rfind("KeyShapeImageSetID", 0) == 0)
        attrNames.push_back(attr.first);
    for (const std::string &attrName : attrNames)
      LinkById(pObj, attrName, "ImageSet", TO_CHILD);
  }
  for (GOHWObject *pObj : GetObjects("ImageSetElement"))
    LinkById(pObj, "ImageSetID", "ImageSet", TO_PARENT);
  for (GOHWObject *pObj : GetObjects("TextInstance")) {
    LinkById(pObj, "DisplayPageID", "DisplayPage", TO_PARENT);
    LinkById(pObj, "TextStyleID", "TextStyle", TO_CHILD);
    LinkById(
      pObj, "AttachedToImageSetInstanceID", "ImageSetInstance", TO_CHILD);
  }

  const std::vector<GOHWObject *> mpCombinations = GetObjects("Combination");

  for (GOHWObject *pObj : GetObjects("Switch")) {
    LinkById(pObj, "Disp_ImageSetInstanceID", "ImageSetInstance", TO_CHILD);

    // link the switch to the display page in which it is displayed
    GOHWObject *pImageSetInst
      = GetObjectByRef("ImageSetInstance", pObj, "Disp_ImageSetInstanceID");

    if (pImageSetInst)
      link(
        pObj,
        GetObjectByRef("DisplayPage", pImageSetInst, "DisplayPageID"),
        TO_PARENT);

    const int asgnCode
      = GOHWObject::getInt(pObj, "DefaultInputOutputSwitchAsgnCode", 0);

    if (asgnCode >= 12 && asgnCode < 900)
      // the switch is controlling a setter
      for (GOHWObject *pComb : mpCombinations)
        if (GOHWObject::getInt(pComb, "CombinationTypeCode", 0) == asgnCode)
          link(pObj, pComb, TO_CHILD);
  }
  for (GOHWObject *pObj : GetObjects("SwitchLinkage")) {
    LinkById(pObj, "SourceSwitchID", "Switch", TO_PARENT);
    LinkById(pObj, "DestSwitchID", "Switch", TO_CHILD);
    LinkById(pObj, "ConditionSwitchID", "Switch", TO_PARENT);
  }
  for (GOHWObject *pObj : GetObjects("SwitchExclusiveSelectGroupElement")) {
    LinkById(pObj, "SwitchID", "Switch", TO_CHILD);
    LinkById(pObj, "GroupID", "SwitchExclusiveSelectGroup", TO_PARENT);
  }
  for (GOHWObject *pObj : GetObjects("Stop")) {
    LinkById(pObj, "DivisionID", "Division", TO_PARENT);
    LinkById(pObj, "ControllingSwitchID", "Switch", TO_PARENT);
    LinkById(pObj, "Hint_PrimaryAssociatedRankID", "Rank", TO_CHILD);
  }
  for (GOHWObject *pObj : GetObjects("StopRank")) {
    LinkById(pObj, "StopID", "Stop", TO_PARENT);
    LinkById(pObj, "RankID", "Rank", TO_CHILD);
    LinkById(pObj, "SwitchIDToSwitchToAlternateRank", "Switch", TO_PARENT);
    LinkById(pObj, "AlternateRankID", "Rank", TO_CHILD);
  }
  for (GOHWObject *pObj : mpCombinations) {
    LinkById(pObj, "ActivatingSwitchID", "Switch", TO_PARENT);
    if (GOHWObject::getStr(pObj, "CombinationTypeCode") == "1")
      // master capture: link the master capture switch of _General
      link(
        pObj,
        GetObjectByRef(
          "Switch", pGeneral, "SpecialObjects_MasterCaptureSwitchID"),
        TO_PARENT);
  }
  for (GOHWObject *pObj : GetObjects("CombinationElement")) {
    LinkById(pObj, "CombinationID", "Combination", TO_PARENT);
    LinkById(pObj, "ControlledSwitchID", "Switch", TO_CHILD);
  }
  for (GOHWObject *pObj : GetObjects("Pipe_SoundEngine01")) {
    LinkById(pObj, "RankID", "Rank", TO_PARENT);
    LinkById(
      pObj, "WindSupply_SourceWindCompartmentID", "WindCompartment", TO_PARENT);
    LinkById(pObj, "ControllingPalletSwitchID", "Switch", TO_PARENT);
  }
  for (GOHWObject *pObj : GetObjects("Pipe_SoundEngine01_Layer")) {
    LinkById(pObj, "PipeID", "Pipe_SoundEngine01", TO_PARENT);
    LinkById(
      pObj,
      "AmpLvl_ScalingContinuousControlID",
      "ContinuousControl",
      TO_PARENT);
    LinkById(
      pObj,
      "Main_AttackSelCriteria_ContinuousControlID",
      "ContinuousControl",
      TO_PARENT);
  }
  for (GOHWObject *pObj : GetObjects("Pipe_SoundEngine01_AttackSample")) {
    LinkById(pObj, "LayerID", "Pipe_SoundEngine01_Layer", TO_PARENT);
    LinkById(pObj, "SampleID", "Sample", TO_CHILD);
  }
  for (GOHWObject *pObj : GetObjects("Pipe_SoundEngine01_ReleaseSample")) {
    LinkById(pObj, "LayerID", "Pipe_SoundEngine01_Layer", TO_PARENT);
    LinkById(pObj, "SampleID", "Sample", TO_CHILD);
  }
  for (GOHWObject *pObj : GetObjects("ContinuousControlStageSwitch")) {
    LinkById(pObj, "ContinuousControlID", "ContinuousControl", TO_PARENT);
    LinkById(pObj, "ControlledSwitchID", "Switch", TO_CHILD);
  }
  for (GOHWObject *pObj : GetObjects("ContinuousControlLinkage")) {
    LinkById(pObj, "SourceControlID", "ContinuousControl", TO_PARENT);
    LinkById(pObj, "DestControlID", "ContinuousControl", TO_CHILD);
    LinkById(pObj, "ConditionSwitchID", "Switch", TO_PARENT);
  }
  for (GOHWObject *pObj : GetObjects("ContinuousControl")) {
    LinkById(pObj, "ImageSetInstanceID", "ImageSetInstance", TO_CHILD);

    GOHWObject *pImageSetInst
      = GetObjectByRef("ImageSetInstance", pObj, "ImageSetInstanceID");

    if (pImageSetInst)
      link(
        pObj,
        GetObjectByRef("DisplayPage", pImageSetInst, "DisplayPageID"),
        TO_PARENT);
  }
  for (GOHWObject *pObj : GetObjects("ContinuousControlImageSetStage"))
    LinkById(pObj, "ImageSetID", "ImageSet", TO_PARENT);
  for (GOHWObject *pObj : GetObjects("ContinuousControlDoubleLinkage")) {
    LinkById(pObj, "FirstSourceControl_ID", "ContinuousControl", TO_PARENT);
    LinkById(pObj, "SecondSourceControl_ID", "ContinuousControl", TO_PARENT);
    LinkById(pObj, "DestControl_ID", "ContinuousControl", TO_CHILD);
  }
  for (GOHWObject *pObj : GetObjects("Enclosure"))
    LinkById(
      pObj,
      "ShutterPositionContinuousControlID",
      "ContinuousControl",
      TO_PARENT);
  for (GOHWObject *pObj : GetObjects("EnclosurePipe")) {
    LinkById(pObj, "EnclosureID", "Enclosure", TO_PARENT);
    LinkById(pObj, "PipeID", "Pipe_SoundEngine01", TO_CHILD);
  }
  for (GOHWObject *pObj : GetObjects("TremulantWaveformPipe")) {
    LinkById(pObj, "PipeID", "Pipe_SoundEngine01", TO_CHILD);
    LinkById(pObj, "TremulantWaveformID", "TremulantWaveform", TO_PARENT);
  }
  for (GOHWObject *pObj : GetObjects("Tremulant"))
    LinkById(pObj, "ControllingSwitchID", "Switch", TO_PARENT);
  for (GOHWObject *pObj : GetObjects("TremulantWaveform")) {
    LinkById(pObj, "TremulantID", "Tremulant", TO_PARENT);
    LinkById(pObj, "PitchAndFundamentalWaveformSampleID", "Sample", TO_CHILD);
  }
  for (GOHWObject *pObj : GetObjects("ImageSetInstance")) {
    if (pObj->mpParents.empty())
      // no parent yet: link it to its display page
      LinkById(pObj, "DisplayPageID", "DisplayPage", TO_PARENT);
    for (unsigned layoutId = 0; layoutId <= GO_HW_MAX_LAYOUT_ID; layoutId++)
      LinkById(
        pObj,
        layoutId == 0
          ? std::string("ImageSetID")
          : "AlternateScreenLayout" + std::to_string(layoutId) + "_ImageSetID",
        "ImageSet",
        TO_CHILD);
  }
  for (GOHWObject *pObj : GetObjects("Division"))
    link(pObj, pGeneral, TO_PARENT);
  for (GOHWObject *pObj : GetObjects("Keyboard"))
    if (GOHWObject::getInt(pObj, "DefaultInputOutputKeyboardAsgnCode", 0) > 0)
      link(pObj, pGeneral, TO_PARENT);
  for (GOHWObject *pObj : GetObjects("DisplayPage"))
    link(pObj, pGeneral, TO_PARENT);
  for (GOHWObject *pObj : GetObjects("Tremulant"))
    link(pObj, pGeneral, TO_PARENT);
  for (GOHWObject *pObj : GetObjects("WindCompartment"))
    if (pObj->mpParents.empty())
      link(pObj, pGeneral, TO_PARENT);
}
