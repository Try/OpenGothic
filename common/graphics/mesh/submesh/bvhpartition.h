#pragma once

#include <Tempest/Vec>
#include <algorithm>
#include <array>
#include <limits>
#include <vector>

// Shared SAH partition for triangle fragments and top-level CLAS bounds.
template <class Fragment>
struct BvhPartition {
  using Vec3 = Tempest::Vec3;
  Vec3      bbmin, bbmax;
  Fragment* frag;
  size_t    size;

  static auto split(Fragment* frag, size_t size) -> std::array<BvhPartition, 2> {
    const size_t mid = findNodeSplitSah(frag, size);
    std::array<BvhPartition, 2> blocks = {};
    blocks[0].frag   = frag;
    blocks[0].size   = mid;
    blocks[1].frag   = frag + mid;
    blocks[1].size   = size - mid;
    for(auto& b : blocks)
      computeBbox(b.bbmin, b.bbmax, b.frag, b.size);
    if(blocks[1].cost() < blocks[0].cost())
      std::swap(blocks[0], blocks[1]);
    return blocks;
    }

  static void computeBbox(Tempest::Vec3& bbmin, Tempest::Vec3& bbmax, const Fragment* frag, size_t size) {
    bbmin = frag[0].bbmin;
    bbmax = frag[0].bbmax;
    for(size_t i=1; i<size; ++i) {
      extend(bbmin, bbmax, frag[i]);
      }
    }

  private:
  static void extend(Vec3& lo, Vec3& hi, const Fragment& f) {
    lo.x = std::min(lo.x, f.bbmin.x);
    lo.y = std::min(lo.y, f.bbmin.y);
    lo.z = std::min(lo.z, f.bbmin.z);
    hi.x = std::max(hi.x, f.bbmax.x);
    hi.y = std::max(hi.y, f.bbmax.y);
    hi.z = std::max(hi.z, f.bbmax.z);
    }

  float cost() const {
    return areaOf(bbmin, bbmax) * float(size);
    }

  static float areaOf(const Vec3 sahMin, const Vec3 sahMax) {
    auto sz = sahMax - sahMin;
    return 2 * (sz.x * sz.y + sz.x * sz.z + sz.y * sz.z);
    }

  static auto findNodeSplit(const Fragment* frag, size_t size) -> std::pair<size_t, float> {
    size_t split    = size / 2;
    float  bestCost = std::numeric_limits<float>::max();

    std::vector<float> sahB(size);
    Vec3               sahMin = frag[size - 1].bbmin;
    Vec3               sahMax = frag[size - 1].bbmax;
    for(size_t i=size; i>1; ) {
      --i;
      extend(sahMin, sahMax, frag[i]);

      sahB[i - 1] = areaOf(sahMin, sahMax);
      }

    sahMin = frag[0].bbmin;
    sahMax = frag[0].bbmax;
    for(size_t i=0; i+1<size; ++i) {
      extend(sahMin, sahMax, frag[i]);

      const float sahA = areaOf(sahMin, sahMax);
      const float cost = sahA * float(i) + sahB[i] * float(size - i);
      if(cost<bestCost) {
        bestCost = cost;
        split    = i + 1;
        }
      }

    return std::make_pair(split, bestCost);
    }

  static size_t findNodeSplitSah(Fragment* frag, size_t size) {
    std::sort(frag, frag+size, [](const Fragment& l, const Fragment& r){ return l.centroid.x < r.centroid.x; });
    const auto retX = findNodeSplit(frag, size);

    std::sort(frag, frag+size, [](const Fragment& l, const Fragment& r){ return l.centroid.y < r.centroid.y; });
    const auto retY = findNodeSplit(frag, size);

    std::sort(frag, frag+size, [](const Fragment& l, const Fragment& r){ return l.centroid.z < r.centroid.z; });
    const auto retZ = findNodeSplit(frag, size);

    if(retZ.second <= retX.second && retZ.second <= retY.second)
      return retZ.first;
    if(retY.second <= retX.second && retY.second <= retZ.second) {
      std::sort(frag, frag+size, [](const Fragment& l, const Fragment& r){ return l.centroid.y < r.centroid.y; });
      return retY.first;
      }
    std::sort(frag, frag+size, [](const Fragment& l, const Fragment& r){ return l.centroid.x < r.centroid.x; });
    return retX.first;
    }
  };
