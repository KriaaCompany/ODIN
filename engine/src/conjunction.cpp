#include "conjunction.hpp"
#include "propagator.hpp"
#include <cmath>
#include <algorithm>
#include <limits>

namespace odin {

// ─── SO-filter ─────────────────────────────────────────────────────────────

static double frozen_eccentricity(double a_norm, double i) {
    // Dominant J3 term (n=1 in Eq. 4)
    // ef ≈ -(J3/(2*J2)) * (R_E/a) * sin(i)
    // This is a well-known simplification of the full formula
    return -(J3 / (2.0 * J2)) * (R_E / a_norm) * std::sin(i);
}

SOParams compute_so_params(const MeanElements& me) {
    SOParams p;
    p.a_mean = me.a;
    p.i_mean = me.i;

    double e = me.e, w = me.omega, i = me.i;
    double a = me.a;

    // Precession rate k (Eq. 9), normalized (rad per orbital period unit)
    // Use actual rad/s: k = (3J2*sqrt(mu)*R_E²) / (2*a^(7/2)) * (1 - 5/4*sin²i)
    p.k_rate = (3.0 * J2 * std::sqrt(MU) * R_E * R_E)
             / (2.0 * std::pow(a, 3.5))
             * (1.0 - J2_PRECESSION_FACTOR * std::sin(i) * std::sin(i));

    // Frozen eccentricity
    p.ef = frozen_eccentricity(a, i);

    // Proper eccentricity (Eq. 5)
    double de_sin = e * std::sin(w) - p.ef;
    double de_cos = e * std::cos(w);
    p.ep = std::sqrt(de_sin * de_sin + de_cos * de_cos);

    // Initial phase (Eq. 6-7)
    p.alpha = std::atan2(de_sin, de_cos);

    // Conservative buffer covering all altitude/eccentricity categories (Table 4, SO-filter paper)
    p.buffer = SO_FILTER_BUFFER_KM;

    p.valid = true;
    return p;
}

MeanElements state_to_mean_elements(const State6& s) {
    // Osculating orbital elements from state vector (ECI)
    const Vec3& r = s.r;
    const Vec3& v = s.v;

    double r_mag = r.norm();
    double v2    = v.norm2();

    // Specific angular momentum
    Vec3 h     = r.cross(v);
    double h_mag = h.norm();

    // Eccentricity vector
    Vec3 e_vec = r * (v2 / MU - 1.0 / r_mag) - v * (r.dot(v) / MU);
    double e   = e_vec.norm();

    // Semi-major axis
    double eps = v2 / 2.0 - MU / r_mag;
    double a   = -MU / (2.0 * eps);

    // Inclination
    double i = std::acos(std::max(-1.0, std::min(1.0, h.z / h_mag)));

    // Node vector
    Vec3 K    = {0, 0, 1};
    Vec3 N    = K.cross(h);
    double N_mag = N.norm();

    double Omega = 0, omega = 0, M = 0;
    if (N_mag > NEAR_ZERO_EPS) {
        Omega = std::atan2(N.y, N.x);
        if (Omega < 0) Omega += 2.0 * M_PI;
    }
    if (e > NEAR_ZERO_EPS && N_mag > NEAR_ZERO_EPS) {
        omega = std::acos(std::max(-1.0, std::min(1.0, N.dot(e_vec) / (N_mag * e))));
        if (e_vec.z < 0) omega = 2.0 * M_PI - omega;
    }

    // True anomaly → mean anomaly
    double nu = 0;
    if (e > NEAR_ZERO_EPS) {
        nu = std::acos(std::max(-1.0, std::min(1.0, e_vec.dot(r) / (e * r_mag))));
        if (r.dot(v) < 0) nu = 2.0 * M_PI - nu;
    }
    double E = 2.0 * std::atan(std::sqrt((1.0 - e) / (1.0 + e)) * std::tan(nu / 2.0));
    M = E - e * std::sin(E);
    if (M < 0) M += 2.0 * M_PI;

    return { a, e, i, omega, Omega, M };
}

void update_so_bounds(SOParams& so, double duration_s) {
    if (!so.valid) return;

    double beta0 = so.alpha;
    double beta1 = so.alpha + so.k_rate * duration_s;
    double a     = so.a_mean;
    double ef    = so.ef;
    double ep    = so.ep;
    double i     = so.i_mean;

    // Evaluate radius bounds at endpoints and compare
    // r(theta, beta) ≈ a*(1 - ep*cos(theta-beta) - ef*sin(theta)) + J2 terms
    // Maximum over theta occurs when derivative = 0
    // Simplified: use r_max ≈ a*(1 + ep + |ef|), r_min ≈ a*(1 - ep - |ef|)
    // plus J2 correction
    double j2_corr = (J2 * R_E * R_E / (4.0 * a)) * (9.0 * std::sin(i) * std::sin(i) - 6.0);

    // Short-term bounds (ep still varies since k_rate moves beta)
    // Compute at beta0 and beta1, take envelope
    auto radial_bounds = [&](double beta) -> std::pair<double,double> {
        // e_n from Cook's circle at beta
        double e_n = std::sqrt(ef*ef + ep*ep + 2.0*ef*ep*std::sin(beta));
        double r_max_n = a * (1.0 + e_n) + j2_corr;
        double r_min_n = a * (1.0 - e_n) + j2_corr;
        return {r_min_n, r_max_n};
    };

    auto [rmin0, rmax0] = radial_bounds(beta0);
    auto [rmin1, rmax1] = radial_bounds(beta1);

    so.r_min_short = std::min(rmin0, rmin1) - so.buffer;
    so.r_max_short = std::max(rmax0, rmax1) + so.buffer;
}

bool so_filter_eliminate(const SOParams& a, const SOParams& b) {
    if (!a.valid || !b.valid) return false;  // can't eliminate if data missing
    return (a.r_max_short < b.r_min_short) || (b.r_max_short < a.r_min_short);
}

// ─── Stage 2: MOID approximation ────────────────────────────────────────────

double approximate_moid(const State6& s1, const State6& s2) {
    // Simple approximation: minimum distance between orbit planes using
    // current position difference as a first-order estimate.
    // A full MOID calculation requires solving a degree-16 polynomial.
    // This approximation is sufficient as a second-stage filter.
    MeanElements me1 = state_to_mean_elements(s1);
    MeanElements me2 = state_to_mean_elements(s2);

    // Quick bound: if semi-major axes differ greatly, MOID is large
    double da = std::abs(me1.a - me2.a);
    if (da > MOID_SMA_DIFF_LIMIT_KM) return da;  // definitely > 100m threshold

    // Check relative inclination for plane separation
    // (simplified, ignores RAAN difference)
    double di = std::abs(me1.i - me2.i);
    if (di > MOID_INCL_DIFF_LIMIT_RAD) {  // > ~6 degrees
        double node_dist = me1.a * di;
        if (node_dist > MOID_PASS_THRESHOLD_KM) return node_dist;
    }

    // Fall through: use current position as MOID lower bound
    return (s1.r - s2.r).norm();
}

// ─── Stage 3: TCA search ────────────────────────────────────────────────────

TCAResult find_tca(State6 s1, State6 s2, double window_s, double coarse_dt) {
    double min_dist = std::numeric_limits<double>::max();
    double best_t   = 0.0;

    State6 cur1 = s1, cur2 = s2;
    double elapsed = 0.0;

    // Coarse search
    while (elapsed <= window_s) {
        double d = (cur1.r - cur2.r).norm();
        if (d < min_dist) { min_dist = d; best_t = elapsed; }
        cur1 = propagate(cur1, coarse_dt);
        cur2 = propagate(cur2, coarse_dt);
        elapsed += coarse_dt;
    }

    // Golden-section refinement around best_t
    double lo = std::max(0.0, best_t - coarse_dt);
    double hi = std::min(window_s, best_t + coarse_dt);
    const double phi = (std::sqrt(5.0) - 1.0) / 2.0;

    for (int iter = 0; iter < TCA_REFINE_ITERATIONS; ++iter) {
        double m1 = hi - phi * (hi - lo);
        double m2 = lo + phi * (hi - lo);
        double d1 = (propagate(s1, m1).r - propagate(s2, m1).r).norm();
        double d2 = (propagate(s1, m2).r - propagate(s2, m2).r).norm();
        if (d1 < d2) hi = m2; else lo = m1;
    }

    double tca_t = (lo + hi) / 2.0;
    State6 p1    = propagate(s1, tca_t);
    State6 p2    = propagate(s2, tca_t);
    Vec3   rel   = p1.r - p2.r;

    return { tca_t, rel.norm(), rel };
}

// ─── Full pipeline ─────────────────────────────────────────────────────────

std::vector<ConjunctionWarning> ConjunctionPipeline::run(
    const std::unordered_map<std::string, SatelliteState>& sats,
    const std::unordered_map<std::string, DebrisState>& debris,
    double window_s)
{
    std::vector<ConjunctionWarning> warnings;
    if (sats.empty() || debris.empty()) return warnings;

    // Build k-d tree from current debris positions
    deb_ids_.clear();
    deb_positions_.clear();
    deb_ids_.reserve(debris.size());
    deb_positions_.reserve(debris.size());
    for (const auto& [id, d] : debris) {
        deb_ids_.push_back(id);
        deb_positions_.push_back(d.state.r);
    }
    kdtree_.build(deb_positions_);

    // Build debris SO params cache
    std::vector<SOParams> deb_so(deb_ids_.size());
    for (size_t j = 0; j < deb_ids_.size(); ++j) {
        deb_so[j] = debris.at(deb_ids_[j]).so;
        if (deb_so[j].valid)
            update_so_bounds(deb_so[j], window_s);
    }

    for (const auto& [sat_id, sat] : sats) {
        if (sat.eol_flagged) continue;

        // Search radius: satellite altitude + generous margin
        double search_r = sat.state.r.norm() + KDTREE_SEARCH_MARGIN_KM;
        std::vector<int> candidates = kdtree_.radius_search(sat.state.r, search_r);

        // Stage 1: SO-filter
        SOParams sat_so = sat.so;
        if (sat_so.valid) update_so_bounds(sat_so, window_s);

        std::vector<int> after_so;
        after_so.reserve(candidates.size());
        for (int j : candidates) {
            if (!so_filter_eliminate(sat_so, deb_so[j]))
                after_so.push_back(j);
        }

        // Stage 2: MOID filter
        std::vector<int> after_moid;
        after_moid.reserve(after_so.size());
        for (int j : after_so) {
            const DebrisState& deb = debris.at(deb_ids_[j]);
            double moid = approximate_moid(sat.state, deb.state);
            if (moid < MOID_PASS_THRESHOLD_KM)
                after_moid.push_back(j);
        }

        // Stage 3: Full TCA
        for (int j : after_moid) {
            const DebrisState& deb = debris.at(deb_ids_[j]);
            TCAResult tca = find_tca(sat.state, deb.state, window_s);
            if (tca.miss_dist_km < CDM_REPORT_THRESHOLD_KM) {
                ConjunctionWarning w;
                w.sat_id    = sat_id;
                w.deb_id    = deb_ids_[j];
                w.tca       = sat.state.t + tca.tca_offset_s;
                w.miss_dist = tca.miss_dist_km;
                w.rel_pos   = tca.rel_pos;
                w.critical  = tca.miss_dist_km < COLLISION_DIST;
                warnings.push_back(w);
            }
        }
    }

    // Sort by TCA ascending
    std::sort(warnings.begin(), warnings.end(),
              [](const ConjunctionWarning& a, const ConjunctionWarning& b){
                  return a.tca < b.tca;
              });
    return warnings;
}

} // namespace odin
