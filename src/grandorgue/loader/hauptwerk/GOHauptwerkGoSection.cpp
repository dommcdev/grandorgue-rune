/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-3.0 or later (https://www.gnu.org/licenses/gpl-3.0.html), as
 * a port of OdfEdit (https://github.com/GrandOrgue/OdfEdit).
 */

#include "GOHauptwerkGoSection.h"

#include <cstdio>
#include <cstdlib>

std::string GOHauptwerkGoSection::Get(const std::string &key) const {
  auto it = attributes.find(key);

  return it != attributes.end() ? it->second : std::string();
}

int GOHauptwerkGoSection::GetInt(const std::string &key, int defValue) const {
  auto it = attributes.find(key);
  int res = defValue;

  if (it != attributes.end() && !it->second.empty()) {
    char *pEnd = nullptr;
    const long value = std::strtol(it->second.c_str(), &pEnd, 10);

    if (pEnd && *pEnd == '\0')
      res = (int)value;
  }
  return res;
}

void GOHauptwerkGoSection::SetFloat(const std::string &key, double value) {
  char buf[32];

  snprintf(buf, sizeof(buf), "%.6g", value);
  attributes[key] = buf;
}

int GOHauptwerkGoSection::Inc(const std::string &key, int delta) {
  const int value = GetInt(key) + delta;

  SetInt(key, value);
  return value;
}
