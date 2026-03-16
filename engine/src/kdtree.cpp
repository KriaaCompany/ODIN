#include "kdtree.hpp"
#include <algorithm>
#include <queue>
#include <cmath>

namespace odin {

void KDTree::build(const std::vector<Vec3>& points) {
    nodes_.clear();
    if (points.empty()) return;
    std::vector<std::pair<Vec3,int>> pts;
    pts.reserve(points.size());
    for (int i = 0; i < (int)points.size(); ++i)
        pts.push_back({points[i], i});
    nodes_.resize(pts.size());
    build_recursive(pts, 0, (int)pts.size(), 0);
}

int KDTree::build_recursive(std::vector<std::pair<Vec3,int>>& pts, int lo, int hi, int depth) {
    if (lo >= hi) return -1;
    int axis = depth % 3;
    int mid  = (lo + hi) / 2;
    std::nth_element(pts.begin() + lo, pts.begin() + mid, pts.begin() + hi,
        [axis](const std::pair<Vec3,int>& a, const std::pair<Vec3,int>& b) {
            const double* pa = &a.first.x;
            const double* pb = &b.first.x;
            return pa[axis] < pb[axis];
        });
    int node_idx = mid;
    nodes_[node_idx] = { pts[mid].first, pts[mid].second, -1, -1, axis };
    nodes_[node_idx].left  = build_recursive(pts, lo,    mid,  depth + 1);
    nodes_[node_idx].right = build_recursive(pts, mid+1, hi,   depth + 1);
    return node_idx;
}

std::vector<int> KDTree::radius_search(const Vec3& query, double radius) const {
    std::vector<int> results;
    if (nodes_.empty()) return results;
    radius_search_recursive((int)nodes_.size() / 2, query, radius * radius, results);
    return results;
}

void KDTree::radius_search_recursive(int node_idx, const Vec3& query,
                                      double r2, std::vector<int>& results) const {
    if (node_idx < 0 || node_idx >= (int)nodes_.size()) return;
    const KDNode& node = nodes_[node_idx];

    Vec3 diff = query - node.point;
    double dist2 = diff.norm2();
    if (dist2 <= r2) results.push_back(node.idx);

    int axis = node.axis;
    // Access x/y/z via pointer arithmetic based on axis
    const double* dptr = &diff.x;
    double dx = dptr[axis];

    int near = (dx <= 0) ? node.left : node.right;
    int far  = (dx <= 0) ? node.right : node.left;

    radius_search_recursive(near, query, r2, results);
    if (dx * dx <= r2)
        radius_search_recursive(far, query, r2, results);
}

std::vector<int> KDTree::knn(const Vec3& query, int k) const {
    // Use doubling radius search; not optimal but correct and sufficient
    std::vector<int> result;
    for (double r = KNN_INIT_RADIUS_KM; r < KNN_MAX_RADIUS_KM && (int)result.size() < k; r *= 2.0)
        result = radius_search(query, r);
    if ((int)result.size() > k) result.resize(k);
    return result;
}

} // namespace odin
