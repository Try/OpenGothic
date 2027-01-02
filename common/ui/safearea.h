#pragma once

#include <Tempest/Platform>
#include <Tempest/Rect>

#include <algorithm>
#include <cmath>

namespace SafeArea {
inline int position(int position, int size, int first, int end) {
  const int last = end-size;
  // Move only when clipped. Oversized content covers the safe interval.
  return std::clamp(position, std::min(first,last), std::max(first,last));
  }

inline int center(int extent, int size, int leading, int trailing) {
  return position((extent-size)/2,size,leading,extent-trailing);
  }

inline Tempest::Rect ui(Tempest::Size screen, int minWidth = 0) {
#if defined(__MOBILE_PLATFORM__)
  return screen.toRect();
#else
  const int width = std::max((screen.h * 16 + 8) / 9, minWidth);
  const int inset = std::max(0, screen.w - width) / 2;
  return {inset, 0, screen.w - 2 * inset, screen.h};
#endif
  }

inline Tempest::Rect fit(Tempest::Rect area, Tempest::Size source) {
  if(area.isEmpty() || source.isEmpty())
    return {};
  const double scale = std::min(double(area.w) / source.w, double(area.h) / source.h);
  const int    w     = int(std::round(source.w * scale));
  const int    h     = int(std::round(source.h * scale));
  return {area.x + (area.w - w) / 2, area.y + (area.h - h) / 2, w, h};
  }
}
