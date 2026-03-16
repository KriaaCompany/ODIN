#pragma once
#include "types.hpp"
#include <vector>
#include <memory>

namespace odin {

struct KDNode {
    Vec3   point;
    int    idx;      // index into the debris array
    int    left = -1, right = -1;
    int    axis = 0;
};

class KDTree {
public:
    void build(const std::vector<Vec3>& points);
    // Returns indices of all points within radius of query
    std::vector<int> radius_search(const Vec3& query, double radius) const;
    // Returns k nearest neighbors
    std::vector<int> knn(const Vec3& query, int k) const;

private:
    std::vector<KDNode> nodes_;
    int build_recursive(std::vector<std::pair<Vec3,int>>& pts, int lo, int hi, int depth);
    void radius_search_recursive(int node_idx, const Vec3& query,
                                  double r2, std::vector<int>& results) const;
};

} // namespace odin
