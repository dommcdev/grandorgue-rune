/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-3.0 or later (https://www.gnu.org/licenses/gpl-3.0.html), as
 * a port of OdfEdit (https://github.com/GrandOrgue/OdfEdit).
 */

#include "GOHauptwerkAttributeDict.h"

#include <cctype>

static bool is_equal_ignore_case(const std::string &str1, const char *str2) {
  unsigned charI = 0;
  bool isEqual = true;

  for (; isEqual && charI < str1.size() && str2[charI]; ++charI)
    isEqual = std::tolower((unsigned char)str1[charI])
      == std::tolower((unsigned char)str2[charI]);
  return isEqual && charI == str1.size() && !str2[charI];
}

const GOHauptwerkAttributeDict::Type *GOHauptwerkAttributeDict::findType(
  const std::string &typeName) {
  const Type *pFound = nullptr;

  for (unsigned typeI = 0; typeI < N_TYPES && !pFound; ++typeI)
    if (typeName == TYPES[typeI].name)
      pFound = &TYPES[typeI];
  for (unsigned typeI = 0; typeI < N_TYPES && !pFound; ++typeI)
    if (is_equal_ignore_case(typeName, TYPES[typeI].name))
      pFound = &TYPES[typeI];
  return pFound;
}

const char *GOHauptwerkAttributeDict::findAttributeName(
  const Type &type, const std::string &tag) {
  const char *name = nullptr;

  for (unsigned tagI = 0; tagI < type.nTags && !name; ++tagI)
    if (tag == type.tags[tagI].tag)
      name = type.tags[tagI].name;
  return name;
}
