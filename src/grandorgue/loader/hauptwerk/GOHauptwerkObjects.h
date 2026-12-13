/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-3.0 or later (https://www.gnu.org/licenses/gpl-3.0.html), as
 * a port of OdfEdit (https://github.com/GrandOrgue/OdfEdit).
 */

#ifndef GOHAUPTWERKOBJECTS_H
#define GOHAUPTWERKOBJECTS_H

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

/*
 * The object graph of a Hauptwerk organ definition file. This is a C++ port
 * of the Hauptwerk ODF loading part of the class C_ODF_HW2GO of OdfEdit by
 * Eric Turpault (https://github.com/GrandOrgue/OdfEdit).
 */

/** The maximal screen layout id of Hauptwerk (0 is the default layout) */
static constexpr unsigned GO_HW_MAX_LAYOUT_ID = 3;

/**
 * One Hauptwerk object (one row of an <ObjectList>) with its attributes, its
 * links to the other objects and the state of its conversion to GrandOrgue.
 */
struct GOHWObject {
  /** the object type, for example "Stop" or "_General" */
  std::string type;
  /** the object id, from its id attribute or from its position */
  int id = 0;
  /** the type followed by the id on 6 digits, or "_General" */
  std::string uid;
  /** the attributes with non-empty values */
  std::map<std::string, std::string> attributes;
  /** the parent objects, in the order of linking */
  std::vector<GOHWObject *> mpParents;
  /** the child objects, in the order of linking */
  std::vector<GOHWObject *> mpChildren;

  /*
   * The conversion state (the "_xxx" keys of OdfEdit)
   */

  /**
   * The uid of the GrandOrgue object the object has been converted to.
   * Empty if the object has not been converted or has been processed without
   * creating a GrandOrgue object (then isGoProcessed is true).
   */
  std::string goUid;
  /** true if the object has been processed (OdfEdit _GO_uid != '') */
  bool isGoProcessed = false;
  /** "inverted", "condition", "not_supported_linkage" or empty */
  std::string hint;
  /** DisplayPage: the GO panel uid for each screen layout */
  std::array<std::string, GO_HW_MAX_LAYOUT_ID + 1> goPanelUids;
  /** Switch, ImageSetInstance: the GO panel element uid for each layout */
  std::array<std::string, GO_HW_MAX_LAYOUT_ID + 1> goPanelElementUids;
  /** Keyboard: the division played by the keyboard */
  GOHWObject *p_Division = nullptr;
  /** KeyImageSet: the image indexes of the released and pressed keys */
  int keyUpImageIndex = 1;
  int keyDownImageIndex = 2;
  /** Stop: the uids of the GO windchest groups of its ranks */
  std::vector<std::string> goWindchestUids;
  /** Rank, StopRank: the uid of the GO windchest group */
  std::string goWindchestUid;
  /** Switch: the uid of the wave tremulant it controls */
  std::string goWaveTremulantUid;
  /** Switch: the uid of the GO manual the GO switch belongs to */
  std::string goManualUid;
  /** Switch: the uid of the GO switch inverting this switch */
  std::string goInvertedUid;
  /** Switch: has already been visited by BuildSwitchControllingObjects */
  bool isSwitchBuilt = false;
  /** Switch: has already been checked by BuildSwitchEffects */
  bool isControlChecked = false;

  /** Marks the object as processed and sets the GO uid (may be empty) */
  void SetGoUid(const std::string &uid);

  /**
   * @return a pointer to the value of the attribute or nullptr if the
   *   object is null or has no such attribute
   */
  static const std::string *findAttr(
    const GOHWObject *pObj, const std::string &name);
  /** @return true if the object is not null and has the attribute */
  static bool hasAttr(const GOHWObject *pObj, const std::string &name) {
    return findAttr(pObj, name);
  }
  /**
   * @return the attribute value as a string or the default value if the
   *   object is null or has no such attribute
   */
  static std::string getStr(
    const GOHWObject *pObj,
    const std::string &name,
    const std::string &defValue = std::string());
  /**
   * Parses an attribute as an integer. Values in the floating point or the
   * scientific notation (1.27e+2) are rounded.
   * @return the value or nullopt if absent or not a number
   */
  static std::optional<int> getInt(
    const GOHWObject *pObj, const std::string &name);
  /** @return the integer value of the attribute or the default value */
  static int getInt(
    const GOHWObject *pObj, const std::string &name, int defValue);
  /** @return the floating point value or nullopt if absent or invalid */
  static std::optional<double> getFloat(
    const GOHWObject *pObj, const std::string &name);
  /** @return the floating point value of the attribute or the default */
  static double getFloat(
    const GOHWObject *pObj, const std::string &name, double defValue);
  /** @return the parsed integer or nullopt if the string is not a number */
  static std::optional<int> parseInt(const std::string &str);
  /** @return the parsed number or nullopt if the string is not a number */
  static std::optional<double> parseFloat(const std::string &str);
};

/**
 * The parsed Hauptwerk organ definition: all objects by type and id and the
 * parent/child links between them.
 */
class GOHauptwerkOdf {
public:
  enum LinkType { TO_PARENT, TO_CHILD };

private:
  struct TypeObjects {
    /** the objects in the file order */
    std::vector<std::unique_ptr<GOHWObject>> moObjects;
    /** the objects by id */
    std::unordered_map<int, GOHWObject *> mpObjectsById;
  };

  std::map<std::string, TypeObjects> m_ObjectsByType;
  GOHWObject *p_General = nullptr;
  std::string m_FileFormatVersion;
  unsigned m_NObjects = 0;
  std::vector<std::string> m_warnings;

  void AddObject(std::unique_ptr<GOHWObject> oObj);
  void ApplyDefaults(GOHWObject &obj);
  void LinkById(
    GOHWObject *pObj,
    const std::string &attrName,
    const std::string &linkedType,
    LinkType linkType);
  void SortObjects(
    std::vector<GOHWObject *> &ioMpObjects,
    const std::string &type,
    const std::string &sortedBy) const;

public:
  /**
   * Parses the XML of a Hauptwerk organ definition file and fills the
   * objects. Throws a wxString if the data is not a valid unencrypted
   * Hauptwerk organ definition.
   * @param data the XML text (already decompressed)
   */
  void Load(const std::string &data);

  /** Builds the parent/child links between the objects */
  void Link();

  /** @return the _General object (never null after Load()) */
  GOHWObject *GetGeneral() const { return p_General; }
  /** @return the file format version from the <Hauptwerk> element */
  const std::string &GetFileFormatVersion() const {
    return m_FileFormatVersion;
  }
  /** @return the total number of the objects */
  unsigned GetNObjects() const { return m_NObjects; }
  /** @return the problems found while loading */
  const std::vector<std::string> &GetWarnings() const { return m_warnings; }

  /** @return true if there is at least one object of the type */
  bool HasType(const std::string &type) const {
    return m_ObjectsByType.find(type) != m_ObjectsByType.end();
  }

  /** @return the object with the type and the id or nullptr */
  GOHWObject *GetObject(const std::string &type, int id) const;

  /**
   * @return the object of the type which id is the value of the given
   *   attribute of pRefObj, or nullptr
   */
  GOHWObject *GetObjectByRef(
    const std::string &type,
    const GOHWObject *pRefObj,
    const std::string &refAttrName) const;

  /**
   * @param type the object type
   * @param sortedBy "" for the file order, "ID" for the id order or an
   *   attribute name for the string order of this attribute (objects without
   *   the attribute are dropped as OdfEdit does)
   * @return all the objects of the type
   */
  std::vector<GOHWObject *> GetObjects(
    const std::string &type, const std::string &sortedBy = std::string()) const;

  /**
   * @param pObj the object (may be null)
   * @param type the type of the linked objects to return
   * @param linkType TO_PARENT or TO_CHILD
   * @param sortedBy as for GetObjects()
   * @return the parents or the children of pObj having the type
   */
  std::vector<GOHWObject *> GetLinked(
    const GOHWObject *pObj,
    const std::string &type,
    LinkType linkType = TO_CHILD,
    const std::string &sortedBy = std::string()) const;

  /** @return the first parent or child of pObj having the type or nullptr */
  GOHWObject *GetFirstLinked(
    const GOHWObject *pObj,
    const std::string &type,
    LinkType linkType = TO_CHILD) const;

  /** Links two objects. pLinked becomes a child or a parent of pObj */
  static void link(GOHWObject *pObj, GOHWObject *pLinked, LinkType linkType);
};

#endif /* GOHAUPTWERKOBJECTS_H */
