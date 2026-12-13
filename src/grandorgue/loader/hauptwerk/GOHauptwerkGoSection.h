/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-3.0 or later (https://www.gnu.org/licenses/gpl-3.0.html), as
 * a port of OdfEdit (https://github.com/GrandOrgue/OdfEdit).
 */

#ifndef GOHAUPTWERKGOSECTION_H
#define GOHAUPTWERKGOSECTION_H

#include <map>
#include <string>
#include <vector>

/**
 * One section of the GrandOrgue ODF being built from a Hauptwerk ODF: the
 * key=value attributes (UTF-8 strings) and some temporary data used while
 * building it (the "_xxx" keys of OdfEdit), which are not written.
 */
struct GOHauptwerkGoSection {
  /** the attributes to write */
  std::map<std::string, std::string> attributes;

  /** the uids of the child sections, NumberOfXxx/XxxNNN are written later */
  std::vector<std::string> childUids;
  /** the uid of the manual the object belongs to, empty if none */
  std::string manualUid;
  /** Rank, Tremulant: the uids of the manuals using it */
  std::vector<std::string> manualUids;
  /** Tremulant: the uids of the windchest groups it acts on */
  std::vector<std::string> windchestUids;
  /** Tremulant: the uids of the ranks it acts on */
  std::vector<std::string> rankUids;
  /** Combination: "set", "gc", "general" or "divisional" */
  std::string combinationType;
  /** Rank: the uid of the rank with the tremmed samples (separated mode) */
  std::string tremRankUid;
  /** WindchestGroup: the uid of the source Hauptwerk WindCompartment */
  std::string hwWindCompartmentUid;
  /** WindchestGroup: the enclosures from the continuous control */
  std::vector<std::string> ccEnclosureUids;
  /** WindchestGroup: the enclosures from the Hauptwerk enclosure */
  std::vector<std::string> encEnclosureUids;
  /** Panel element: a label text has already been merged into it */
  bool hasLabelText = false;
  /** Divisional panel element: the uid of the controlled divisional */
  std::string divisionalUid;

  /** @return true if the attribute exists */
  bool Has(const std::string &key) const { return attributes.count(key); }
  /** @return the attribute value or an empty string */
  std::string Get(const std::string &key) const;
  /** @return the attribute value as an integer or the default value */
  int GetInt(const std::string &key, int defValue = 0) const;
  /** Sets a string attribute */
  void Set(const std::string &key, const std::string &value) {
    attributes[key] = value;
  }
  /** Sets an integer attribute */
  void SetInt(const std::string &key, int value) {
    attributes[key] = std::to_string(value);
  }
  /** Sets a floating point attribute with the shortest representation */
  void SetFloat(const std::string &key, double value);
  /** Increments an integer attribute and returns the new value */
  int Inc(const std::string &key, int delta = 1);
  /** Removes an attribute if it exists */
  void Erase(const std::string &key) { attributes.erase(key); }
};

#endif /* GOHAUPTWERKGOSECTION_H */
