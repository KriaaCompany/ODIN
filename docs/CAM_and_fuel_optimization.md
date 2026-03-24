# Collision Avoidance Maneuver (CAM) & Fuel Optimization
## Hackathon Reference — All Formulae & Theory

> **Sources:**
> - Bombardelli & Hernando-Ayuso, "Optimal Impulsive Collision Avoidance in LEO", JGCD 2015. DOI: 10.2514/1.G000742
> - Gonzalo, Colombo, Di Lizia, "Analytical Framework for Space Debris CAM Design", JGCD 2021. arXiv: 2012.12651
> - Pavanello et al., "CAM Optimization in the Presence of Multiple Encounters", JGCD 2025. arXiv: 2406.03654
> - Hernando-Ayuso & Bombardelli, "Low-Thrust CAM in Circular Orbits", JGCD 2021. DOI: 10.2514/1.G005547
>
> **Pipeline position:** Runs after Level 3 TCA filter. Input = state vectors at TCA + miss distance + Pc. Output = ΔV burn sequence for evasion + recovery.

---

## 0. Notation & Reference Units

| Symbol | Meaning | Unit |
|---|---|---|
| `r` | Position vector in ECI | km |
| `v` | Velocity vector in ECI | km/s |
| `µ` | Earth gravitational parameter | 398600.4418 km³/s² |
| `R⊕` | Earth equatorial radius | 6378.137 km |
| `J₂` | Second zonal harmonic | 1.08263 × 10⁻³ |
| `g₀` | Standard gravity | 9.80665 × 10⁻³ km/s² |
| `Isp` | Specific impulse | seconds |
| `m` | Current satellite mass | kg |
| `m_dry` | Dry mass (no fuel) | kg |
| `HBR` | Hard body radius (combined) | km (use 0.003 = 3m) |
| `Pc` | Probability of collision | dimensionless |
| `TPoC` | Total probability of collision (multiple conjunctions) | dimensionless |
| `t_TCA` | Time of closest approach | s |
| `t_b` | Burn execution time | s |
| `Δt` | Time from burn to TCA = t_TCA - t_b | s |
| `ΔV` | Velocity impulse vector | km/s |
| `B-plane` | Plane perpendicular to relative velocity at TCA | — |
| `SMD` | Squared Mahalanobis Distance | dimensionless |
| `KOZ` | Keep-Out Zone ellipse in B-plane | — |
| `STM` | State Transition Matrix | — |
| `RTN` | Radial-Transverse-Normal local frame | — |
| `n` | Mean motion of satellite orbit | rad/s |

---

## 1. The RTN Frame — Local Satellite Coordinate System

Before any CAM calculation, all burn vectors are expressed in RTN then converted to ECI.

### 1.1 Basis Vector Definitions

```
R̂ = r / |r|                          (Radial — points from Earth center through satellite)
N̂ = (r × v) / |r × v|               (Normal — perpendicular to orbital plane)
T̂ = N̂ × R̂                          (Transverse — along velocity direction for circular orbits)
```

### 1.2 Rotation Matrix RTN → ECI

```
M_RTN_to_ECI = [R̂ | T̂ | N̂]         (3×3 matrix, columns are basis vectors)

ΔV_ECI = M_RTN_to_ECI · ΔV_RTN
```

**Physical meaning of each direction:**
- **Radial (R):** Alters eccentricity and argument of perigee. Small B-plane displacement per unit ΔV. Generally inefficient for evasion.
- **Transverse (T):** Changes semimajor axis → orbital period → satellite arrives early or late at conjunction point. **Most fuel-efficient direction for evasion** when burn time is ≥ 1 orbit before TCA.
- **Normal (N):** Changes inclination and RAAN. Geometrically expensive — avoid unless forced by conjunction geometry.

**Key result from Pavanello et al.:** The optimizer converges to nearly pure tangential burns in >90% of LEO short-term conjunction cases across all test scenarios. A pure-T burn is 85–95% of optimal fuel cost with zero optimization overhead.

---

## 2. The B-Plane — Conjunction Geometry Framework

### 2.1 Definition

The B-plane is centered on the debris object at TCA, perpendicular to the relative velocity vector. It is where miss distance is measured and where the keep-out zone is defined.

```
Relative position:   Δr = r_sat - r_deb              (ECI, at TCA)
Relative velocity:   Δv = v_sat - v_deb              (ECI, at TCA)
```

### 2.2 B-Plane Basis Vectors

```
t̂ = Δv / |Δv|                        (along relative velocity — normal to B-plane)
ξ̂ = (Δv × ẑ_ECI) / |Δv × ẑ_ECI|   (in B-plane, ẑ_ECI = [0,0,1])
η̂ = t̂ × ξ̂                          (in B-plane, completes right-handed frame)
```

### 2.3 Miss Vector

The miss vector b is the projection of Δr onto the B-plane — the component perpendicular to relative velocity:

```
b = Δr - (Δr · t̂) t̂               (remove component along relative velocity)

b_ξ = b · ξ̂                         (B-plane ξ component)
b_η = b · η̂                         (B-plane η component)

miss_distance = |b| = √(b_ξ² + b_η²)
```

**Threshold:** if `miss_distance < 0.1 km` (100m) → conjunction requires CAM.

### 2.4 Short-Term vs Long-Term Classification

Before applying B-plane formalism, classify the encounter:

```
|Δv| > 0.01 km/s  →  short-term encounter → B-plane valid → use Pc (Chan's formula)
|Δv| ≤ 0.01 km/s  →  long-term encounter  → B-plane invalid → use IPoC
```

All formulas in this document assume **short-term encounters**. This covers >95% of LEO head-to-head debris conjunctions.

---

## 3. Probability of Collision — Chan's Formula

### 3.1 Combined Covariance in B-Plane

The combined position covariance (satellite + debris) projected onto the B-plane:

```
P_combined = P_sat + P_deb              (sum of 3×3 ECI covariance matrices)

P_B = [[P_combined projected onto ξ̂-η̂ plane]]   (2×2 matrix)

P_B[0,0] = ξ̂ᵀ · P_combined · ξ̂
P_B[1,1] = η̂ᵀ · P_combined · η̂
P_B[0,1] = ξ̂ᵀ · P_combined · η̂
P_B[1,0] = P_B[0,1]
```

**If no covariance data available (debris without CDM):** use conservative fixed diagonal:

```
P_deb_RTN = diag([1.0², 5.0², 1.0²])    (km²: 1km radial, 5km along-track, 1km cross-track)
```

Convert from RTN to ECI using the debris RTN rotation matrix before summing.

### 3.2 Squared Mahalanobis Distance

```
d²_m = bᵀ · P_B⁻¹ · b                  (scalar, dimensionless)
```

Physical meaning: number of standard deviations the miss vector is from the debris center. Small d²_m = high collision risk.

### 3.3 Chan's Pc Formula

```
Pc = (1 / (2π √det(P_B))) · ∬_CHBR exp(-½ · rᵀ P_B⁻¹ r) dA
```

Where `CHBR` is the circle of radius HBR centered on the primary (satellite) in the B-plane.

**Practical computation via series expansion:**

```
u = HBR² / (2 · σ_min · σ_max)          (σ_min, σ_max = eigenvalues of P_B)
z = d²_m / 2

Pc ≈ exp(-z) · Σ[k=0 to ∞] { (u^k / k!) · exp(-u) · I_k(u) · L_k(z) }
```

Where `I_k` is the modified Bessel function of the first kind and `L_k` is the Laguerre polynomial.

**In practice:** truncate at k=10 terms. Accuracy better than 1e-12 for typical LEO conjunction parameters.

**Decision threshold:**
```
Pc < 1e-6   → no maneuver needed
Pc ≥ 1e-6   → compute CAM
Pc ≥ 1e-4   → urgent, execute immediately
```

### 3.4 Inverting Chan's Formula — SMD Limit

For the SOCP constraint, you need `d²_m_limit` corresponding to a given `Pc_limit`. This inverse has no closed form — use Newton's method on Chan's formula:

```
Given Pc_limit, find d²_m_limit such that Chan(d²_m_limit, P_B, HBR) = Pc_limit
```

Starting guess: `d²_m_0 = -2 · ln(Pc_limit · 2π · √det(P_B) / HBR²)`

---

## 4. Level 2 Filter — MOID Geometric Screen

### 4.1 Purpose

Between the SO-filter (Level 1, ~500 survivors) and TCA computation (Level 3, expensive), the Level 2 filter eliminates pairs whose orbital planes are geometrically too far apart for a close approach regardless of timing.

### 4.2 KD-Tree Approach

For each debris object, represent its orbit by a set of sample points in ECI space (e.g., 36 points equally spaced in mean anomaly). Build a KD-tree over all debris sample points.

For each satellite, query the KD-tree with the satellite's sample points using a search radius:

```
r_query = r_max_sat + r_max_deb + safety_margin    (km)
```

Where `r_max` is the apogee radius of each object. Only pairs with at least one sample-point pair within `r_query` pass to Level 3.

### 4.3 Analytical MOID Estimate (Alternative)

For two Keplerian orbits, the MOID can be estimated from orbital elements without full propagation. The approximate condition for possible close approach:

```
|a_sat · (1 - e_sat²) / (1 + e_sat · cos ν_sat)  -  a_deb · (1 - e_deb²) / (1 + e_deb · cos ν_deb)|_min < threshold
```

Minimized over the true anomaly of both objects. This is the MOID computation. If MOID > 10 km → eliminate pair.

**Computational cost:** O(S log D) where S = satellites, D = debris. Reduces ~500 Level 1 survivors to ~20-50 pairs for Level 3.

---

## 5. TCA Computation — Time of Closest Approach

### 5.1 Coarse Scan

Propagate both objects forward using RK4 at **30-second intervals** (sufficient for LEO conjunction geometry — satellite moves ~230m per second, so 30s steps give ~7km resolution, far coarser than needed for coarse scan):

```
For t in {t_now, t_now + 30, t_now + 60, ..., t_now + 86400}:
    r_sat(t) = RK4_propagate(sat_state, t_now, t)
    r_deb(t) = RK4_propagate(deb_state, t_now, t)
    dist(t)  = |r_sat(t) - r_deb(t)|
    
t_TCA_coarse = argmin_t dist(t)
```

### 5.2 Refinement — Golden Section Search

Refine around `t_TCA_coarse ± 60 seconds` using golden section search. This bracket covers the minimum reliably:

```
Golden section search minimizes dist(t) over [t_TCA_coarse - 60, t_TCA_coarse + 60]
Tolerance: 0.1 seconds
```

Golden section search requires only function evaluations (no derivatives). Each evaluation = one RK4 propagation per object.

**Total RK4 calls per pair:**
- Coarse: 86400/30 = 2880 calls per object
- Refinement: ~20 calls per object
- Total: ~5800 RK4 calls per pair

This is why Level 2 filter is critical — reducing 500 pairs to 50 reduces TCA cost by 10×.

### 5.3 Analytical TCA Pre-Estimate

For near-circular LEO orbits, the TCA can be estimated analytically from the relative motion equations. The relative position in the CW frame evolves as:

```
δx(t) = (4 - 3cos(nt)) δx₀ + sin(nt)/n · δẋ₀ + 2(1-cos(nt))/n · δẏ₀
δy(t) = 6(sin(nt) - nt)δx₀ + δy₀ + 2(sin(nt)-nt)/n · δẋ₀ + (4sin(nt)-3nt)/n · δẏ₀
```

Where `n` is the mean motion and `(δx₀, δy₀, δẋ₀, δẏ₀)` is the initial relative state in RTN.

Setting `d/dt(|δr|²) = 0` and solving gives an approximate TCA. Use this as the coarse estimate, then only run RK4 refinement — saving 2880 calls per pair.

---

## 6. CAM Algorithm 1 — Gonzalo STM Method (Single Conjunction)

**Use when:** n_conj = 1. Primary algorithm for ~95% of cases.

### 6.1 Core Idea

The Gonzalo STM method computes the sensitivity of the B-plane miss vector to a velocity impulse applied at burn time `t_b`, using the **State Transition Matrix (STM)** derived from your actual RK4 propagator (not the CW approximation). This gives higher accuracy for eccentric orbits and J2-perturbed trajectories.

### 6.2 STM Computation via Finite Differencing

The STM maps a perturbation in velocity at burn time to a perturbation in position at TCA. Computed by perturbing each velocity component and propagating:

```
For each i ∈ {x, y, z}:
    state_plus  = sat_state_at_t_b with v_i → v_i + ε
    state_minus = sat_state_at_t_b with v_i → v_i - ε
    
    r_plus  = RK4_propagate(state_plus,  t_b, t_TCA)[:3]
    r_minus = RK4_propagate(state_minus, t_b, t_TCA)[:3]
    
    ∂r/∂v_i = (r_plus - r_minus) / (2ε)    (3-vector, central difference)
```

Assembling all three columns gives the **position sensitivity matrix** Φ_rv:

```
Φ_rv = [∂r/∂v_x | ∂r/∂v_y | ∂r/∂v_z]    (3×3 matrix)
```

This is the STM block relating velocity impulse at t_b to position change at t_TCA.

**Choice of ε:** Use `ε = 1e-6 km/s` (1 mm/s). Large enough to avoid numerical noise, small enough for linear approximation to hold.

**Total cost:** 6 additional RK4 propagations per CAM computation. Negligible.

### 6.3 B-Plane Sensitivity Matrix

Project Φ_rv onto the B-plane to get T — the 2×3 matrix mapping ΔV in ECI to B-plane displacement:

```
T = [[ξ̂ᵀ · Φ_rv],    (2×3 matrix)
     [η̂ᵀ · Φ_rv]]
```

Physical meaning: `T · ΔV_ECI = Δb` — how much the miss vector shifts in the B-plane per unit ΔV applied at t_b.

### 6.4 Minimum ΔV Solution — Eigenvalue Problem

The fuel-optimal CAM solves:

```
minimize   |ΔV|²
subject to  T · ΔV = Δb_required
```

Where `Δb_required` is the B-plane displacement needed to achieve the target miss distance.

**Target miss distance:** move the current miss vector outward to `miss_threshold = 0.15 km` (150m — 50m margin over the 100m requirement):

```
Δb_required = b_target - b_current

b_target = b_current · (miss_threshold / |b_current|)   (scale outward)
Δb = b_target - b_current                               (required displacement)
```

**Minimum norm solution:**

```
ΔV* = Tᵀ · (T Tᵀ)⁻¹ · Δb
```

Since T is 2×3, `T Tᵀ` is 2×2 — trivially invertible. This is the Bombardelli eigenvalue result expressed as a direct pseudoinverse.

**Eigenvalue interpretation:** The 2×2 matrix `T Tᵀ` has eigenvalues λ₁ ≥ λ₂. The maximum eigenvalue direction in ΔV space gives the largest B-plane displacement per unit fuel — this is the optimal burn direction.

### 6.5 Minimum Pc Solution (Better for Fuel Efficiency Score)

Instead of targeting a fixed miss distance, target a fixed Pc reduction. The SMD limit `d²_m_limit` corresponding to `Pc_limit` is computed by inverting Chan's formula (Section 3.4).

The required B-plane displacement moves the miss vector to the closest point on the KOZ ellipse surface:

```
KOZ ellipse: bᵀ P_B⁻¹ b = d²_m_limit

Closest point on ellipse to origin (if b is inside KOZ):
z* = argmin |z - b| subject to zᵀ P_B⁻¹ z = d²_m_limit
```

For the 2D case with diagonal P_B (after diagonalization):

```
z* = [d_m_limit · σ_ξ · b_ξ/|b_normalized|,
      d_m_limit · σ_η · b_η/|b_normalized|]

where b_normalized = [b_ξ/σ_ξ, b_η/σ_η]
      σ_ξ, σ_η = sqrt(eigenvalues of P_B)
```

Then `Δb_required = z* - b_current` and apply Section 6.4.

**Why this is better:** minimizing Pc rather than miss distance accounts for the shape of the covariance ellipse. An elongated uncertainty ellipsoid means a small miss distance in one direction eliminates much more Pc than the same miss distance in another direction. The Pc-optimal burn exploits this — the Gonzalo paper demonstrates 5–15% fuel savings over miss-distance optimization for typical LEO covariances.

### 6.6 Optimal Burn Time Selection

ΔV magnitude depends strongly on when you burn. From Gonzalo et al.:

```
|ΔV*(t_b)| = |Δb_required| / σ_max(T(t_b))
```

Where `σ_max(T)` is the maximum singular value of the sensitivity matrix T — a measure of how much B-plane leverage the burn provides.

**Key result:** σ_max peaks when `t_TCA - t_b = k · T_orbit` for integer k (burn at exact multiples of one orbital period before TCA). At these epochs, a prograde/retrograde burn has maximum phase displacement at TCA.

**Practical selection:**
```
Best burn epochs: t_TCA - n · T_orbit   for n = 1, 2, 3, ...
                  (subject to n ≥ 1 and LOS constraint)

If forced burn (blind conjunction): compute T(t_b) at whatever time is available.
Earlier forced burn → higher ΔV cost → unavoidable.
```

---

## 7. CAM Algorithm 2 — SCP + SOCP (Multiple Conjunctions)

**Use when:** n_conj ≥ 4. Triggered asynchronously in background thread.

### 7.1 Problem Statement

```
minimize    Σ_k |ΔV_k|              (total fuel across all burn epochs k)
subject to  TPoC ≤ TPoC_limit       (total collision probability constraint)
            |ΔV_k| ≤ ΔV_max         (thruster limit — 15 m/s per burn)
            t_{k+1} - t_k ≥ 600     (cooldown constraint)
            dynamics: x_{i+1} = f(x_i, u_i)
```

Three non-convexities must be eliminated before solving.

### 7.2 Non-Convexity 1 — Dynamics Linearization

The RK4 propagation is nonlinear. Linearize around a reference trajectory `x_ref(t)` using the STM computed via finite differencing (same as Section 6.2, but now done at every node):

```
At each time node i:
    A_i = ∂x_{i+1}/∂x_i     (6×6 state transition)
    B_i = ∂x_{i+1}/∂u_i     (6×3 control-state transition)
    c_i = x_ref_{i+1} - A_i · x_ref_i - B_i · u_ref_i   (residual)

Linear continuity constraint:
    x_{i+1} = A_i · x_i + B_i · u_i + c_i
```

### 7.3 Non-Convexity 2 — Fuel Objective Lossless Relaxation

The objective `Σ|ΔV_k|` involves norms. Introduce scalar slack variables γ_k:

```
Relaxed objective:   minimize Σ_k γ_k

New constraint:      |ΔV_k|₂ ≤ γ_k      (second-order cone constraint)
                     γ_k ≥ 0

This relaxation is LOSSLESS — at optimum γ_k = |ΔV_k| exactly.
```

### 7.4 Non-Convexity 3 — Pc Constraint Linearization (SMD Method)

For each conjunction s, the Pc constraint is:

```
Pc_s(Δr_s) ≤ Pc_limit_s
```

This is nonlinear in Δr_s. Linearize via projection onto the KOZ ellipse surface (minor iterations):

**Minor iteration k:**

Step 1 — Find closest point on KOZ ellipse to current reference Δr^{k-1}_s:

```
z^k_s = argmin |z - Δr^{k-1}_s|
         subject to zᵀ P_B⁻¹ z ≤ d²_m_limit_s
```

This is a trivial 2D quadratic program — closed form solution exists.

Step 2 — Linearize SMD constraint as half-space at z^k_s:

```
∇(d²_m)|_{z^k_s} · (Δr_s - z^k_s) ≥ 0

where ∇(d²_m) = 2 · P_B⁻¹ · z^k_s
```

Physical meaning: the new relative position must lie outside the tangent hyperplane of the KOZ ellipse at the closest point. This is a **linear** constraint in Δr_s.

### 7.5 Total Probability of Collision

For n_conj independent conjunctions:

```
TPoC = 1 - Π_{s=1}^{n_conj} (1 - Pc_s)          (exact, product form)

TPoC ≈ Σ_{s=1}^{n_conj} Pc_s                      (first-order, valid for small Pc)
```

Use the exact form (Eq. 7a in Pavanello) for evaluation. Use the approximation for the initial Pc budget split.

### 7.6 Initial Pc Budget Distribution (Eq. 38 from paper)

Distribute TPoC_limit equally across conjunctions as starting point:

```
Pc_limit_s = TPoC_limit / n_conj     for each s = 1, ..., n_conj
```

Derive SMD limit for each conjunction by inverting Chan's formula with this Pc_limit_s.

### 7.7 Trust Region Constraint

To ensure convergence of the SCP, confine the optimization variable to a neighborhood of the reference:

```
|δΔV_k|₂ ≤ Δ_trust     for each burn epoch k

where δΔV_k = ΔV_k - ΔV_ref_k
```

Start with `Δ_trust = 0.005 km/s`. Tighten by factor 0.7 per outer iteration if validation error is large.

### 7.8 Complete SOCP (Eq. 56 from paper)

At each major SCP iteration j, solve:

```
minimize    κ_vc · Σ_i |υ_i| + Σ_k γ_k · Δt_k

subject to:
  (dynamics)    x_{i+1} = A^j_i · x^j_i + B^j_i · u^j_i + c^j_i + υ_{i+1}   ∀i
  (initial)     x^j_0 = x₀
  (cone)        |ΔV_k|₂ ≤ γ_k                                                  ∀k
  (nonneg)      γ_k ≥ 0                                                         ∀k
  (thrust)      γ_k ≤ ΔV_max                                                    ∀k
  (trust)       |δΔV_k|₂ ≤ Δ_trust                                             ∀k
  (KOZ)         ∇(d²_m)^{j,k}_s · (Δr^j_s - z^{j,k}_s) ≥ 0                 ∀s
  (virt ctrl)   |υ_i|₂ ≤ υ_max                                                 ∀i
```

Where `υ_i` are virtual control variables added to prevent artificial infeasibility from trust region. `κ_vc` is a large penalty weight (use 1e4) that drives virtual controls to zero.

### 7.9 Convergence Criteria

**Major iteration convergence** (Eq. 57):

```
e_major = max_k |ΔV^j_k - ΔV^{j-1}_k|    < 1e-3 km/s
```

**Minor iteration convergence** (Eq. 58):

```
e_minor = max_s |Δr^{j,k}_s - Δr^{j,k-1}_s|   < 1e-6 km
```

**Validation check** (Eq. 59) — after convergence, verify solution against real nonlinear dynamics:

```
e_validation = max_i |x^{converged}_i - x^{forward_propagated}_i|

If e_validation > 0.05 km (50m): tighten trust region, re-run SCP from current solution.
```

### 7.10 Limit Adaptation — Two-Pass Refinement

After the first SCP pass with equal Pc budgets, identify dominant conjunctions and redistribute budget:

```
Pass 1: equal budget Pc_limit_s = TPoC_limit / n_conj

After Pass 1, identify:
  dominant_set = {s : |Pc_s - Pc_limit_s| / Pc_limit_s ≤ 0.01}
  inactive_set = {s : Pc_s << Pc_limit_s}

Pass 2: increase Pc_limit_s for dominant, decrease for inactive
  → dominant conjunctions get more budget → KOZ shrinks → less ΔV needed
  → inactive conjunctions contribute nothing → their budget wasted in Pass 1
```

This two-pass approach (without full NLP from Problem 41) achieves 90-95% of the optimal limit distribution in practice.

### 7.11 Warm Starting

If the same satellite has a SCP solution from a previous tick and conjunctions have not changed significantly (Pc change < 50%), warm start from the previous solution:

```
ΔV_ref = ΔV_solution_from_previous_tick
```

Convergence drops from 6–8 major iterations to 2–3. This is the single highest-leverage optimization for the SCP.

---

## 8. Recovery Burn — Return to Station-Keeping Slot

### 8.1 The Drift Problem

The evasion burn changes the semimajor axis by Δa. This causes a drift rate relative to the nominal slot:

```
n = √(µ / a³)                          (mean motion, rad/s)
n_nominal = √(µ / a_nominal³)

drift_rate = n - n_nominal              (rad/s, positive if lower orbit = faster)
           ≈ -3/2 · n · (Δa / a)       (first-order approximation)
```

In km per orbit:

```
drift_per_orbit = drift_rate · T_orbit · a    (km, positive = drifting ahead)
```

### 8.2 Phasing Orbit Strategy

To return to the nominal slot in exactly N orbits, compute the required phasing semimajor axis:

```
Phase angle to recover = -slot_offset_current    (rad, negative = must lag)

Required period difference:
    ΔT = -slot_offset_current / (2π) · T_nominal / N

Required semimajor axis change for phasing:
    Δa_phase = (2/3) · a_nominal · (ΔT / T_nominal)
    a_phase = a_nominal + Δa_phase
```

### 8.3 Two-Burn Return Sequence

**Burn 1** (phasing burn, at t_recovery_1 = t_TCA + cooldown + safety_margin):

```
v_current = √(µ / r_current)           (circular velocity at current altitude)
v_phase   = √(µ / a_phase) · correction_factor

ΔV_recovery_1 = v_phase - v_current    (km/s, in T direction)
```

**Wait N orbits** (satellite drifts back to nominal slot).

**Burn 2** (circularization, at t_recovery_2 = t_recovery_1 + N · T_phase):

```
ΔV_recovery_2 = v_nominal - v_phase    (km/s, in T direction)
```

Total recovery cost:

```
ΔV_recovery_total = |ΔV_recovery_1| + |ΔV_recovery_2|
                  ≈ 2 · |v_nominal - v_post_evasion|
```

### 8.4 Optimal N Selection

Smaller N = faster return to slot = better uptime score.
Larger N = smaller phasing burn = better fuel efficiency score.

Trade-off:

```
ΔV_recovery ∝ slot_offset / N           (larger N → smaller burn)
uptime_lost ∝ N · T_orbit               (larger N → longer outside box)
```

For the hackathon, use `N = 1` (return in one orbit) as default — uptime score (15%) outweighs fuel savings (20%) for small slot offsets. Switch to `N = 2` only if ΔV_recovery_1 would exceed remaining fuel budget.

### 8.5 Cooldown Constraint Integration

The full maneuver sequence must respect 600s cooldown:

```
t_evasion:      computed by CAM algorithm
t_recovery_1:   max(t_evasion + 600, t_TCA + safety_margin)
t_recovery_2:   t_recovery_1 + N · T_phase

All three burns must have LOS to at least one ground station.
If t_recovery_2 falls in blackout: adjust N.
```

---

## 9. Ground Station Line-of-Sight

### 9.1 ECI → ECEF Rotation

Earth rotates at rate `ω_E = 7.2921150 × 10⁻⁵ rad/s`. The Greenwich Apparent Sidereal Time (GAST) at time t:

```
θ_GAST(t) = θ_GAST_epoch + ω_E · (t - t_epoch)

R_z(θ) = [[cos θ,  sin θ,  0],
           [-sin θ, cos θ,  0],
           [0,      0,      1]]

r_ECEF = R_z(θ_GAST) · r_ECI
```

### 9.2 Topocentric Elevation

Ground station position in ECEF (from lat φ, lon λ, alt h):

```
r_gs_ECEF = [(R⊕ + h) cos φ cos λ,
              (R⊕ + h) cos φ sin λ,
              (R⊕ + h) sin φ]
```

Topocentric range vector:

```
ρ = r_sat_ECEF - r_gs_ECEF
```

Elevation angle:

```
ρ_hat = ρ / |ρ|
gs_hat = r_gs_ECEF / |r_gs_ECEF|    (local zenith direction)

elevation = arcsin(ρ_hat · gs_hat)  (rad)
```

LOS exists if `elevation > elevation_mask_angle` (given per station in PS).

### 9.3 Ground Station Parameters

| ID | Name | Lat (°N) | Lon (°E) | Min Elevation |
|---|---|---|---|---|
| GS-001 | ISTRAC Bengaluru | 13.0333 | 77.5167 | 5° |
| GS-002 | Svalbard | 78.2297 | 15.4077 | 5° |
| GS-003 | Goldstone | 35.4266 | -116.89 | 10° |
| GS-004 | Punta Arenas | -53.15 | -70.9167 | 5° |
| GS-005 | IIT Delhi | 28.545 | 77.1926 | 15° |
| GS-006 | McMurdo | -77.8463 | 166.6682 | 5° |

### 9.4 Last LOS Window Finder

For blind conjunctions (TCA in blackout zone), scan backward from TCA to find the last contact window:

```
For t in {t_TCA, t_TCA - 10, t_TCA - 20, ..., t_now}:
    for each ground station gs:
        compute elevation(sat, gs, t)
        if elevation > gs.min_mask:
            t_last_LOS = t
            return t_last_LOS
```

Scan step = 10 seconds (satellite moves ~70km per step, elevation changes slowly, safe resolution).

### 9.5 10-Second Latency Rule

API hard constraint from PS:

```
t_burn ≥ t_uplink + 10 seconds

where t_uplink = current simulation time when command is issued
```

For blind conjunctions:

```
t_burn_latest = t_last_LOS - 30   (30s margin before LOS ends)
t_burn = max(t_burn_latest, t_now + 10)

if t_burn > t_last_LOS:
    return INFEASIBLE — insufficient warning time
```

---

## 10. Fuel Accounting — Tsiolkovsky & EOL Management

### 10.1 Propellant Mass per Burn

Tsiolkovsky equation applied per burn:

```
Δm = m_current · (1 - exp(-|ΔV| / (Isp · g₀)))

m_after = m_current - Δm
```

**Parameters from PS:**
```
m_dry   = 500 kg
m_fuel  = 50 kg  (initial)
Isp     = 300 s
g₀      = 9.80665 × 10⁻³ km/s²
ΔV_max  = 0.015 km/s per burn (15 m/s)
cooldown = 600 s between burns
```

### 10.2 Available ΔV from Remaining Fuel

```
m_current = m_dry + m_fuel_remaining

ΔV_available = Isp · g₀ · ln(m_current / m_dry)   (km/s)
```

**Feasibility check before any maneuver:**

```
if |ΔV_evasion| + |ΔV_recovery_1| + |ΔV_recovery_2| > ΔV_available:
    return INSUFFICIENT_FUEL
```

### 10.3 Fuel State Tracking

Per satellite, maintain:

```
struct FuelState {
    double m_fuel_remaining;    // kg, updated after each burn
    double t_last_burn;         // seconds, for cooldown enforcement
    int    burn_count;          // total burns executed
    double total_dv_consumed;   // km/s, for reporting
}
```

Update atomically after each executed burn. Never allow m_fuel_remaining < 0.

### 10.4 EOL Threshold and Graveyard Maneuver

Trigger EOL sequence when:

```
m_fuel_remaining / m_fuel_initial ≤ 0.05    (5% threshold)
```

The graveyard maneuver lowers perigee to ~200 km, enabling atmospheric reentry within 25 years:

**Required ΔV for perigee lowering:**

```
Current circular orbit: radius r_current = R⊕ + h_current

Target perigee: r_perigee = R⊕ + 200   (km)

Semimajor axis of deorbit transfer ellipse:
    a_transfer = (r_current + r_perigee) / 2

ΔV_deorbit = v_circular - v_transfer_apogee
           = √(µ/r_current) - √(µ · (2/r_current - 1/a_transfer))
```

**Must verify:** `ΔV_deorbit ≤ ΔV_available` before triggering. If insufficient fuel even for deorbit, satellite becomes uncontrolled debris — add to debris catalogue as new uncontrolled object.

After EOL:
```
satellite.status = "deorbiting"
satellite.is_uncontrolled = true
Add to debris catalogue with ballistic propagation
```

### 10.5 Minimum Burn ΔV

Very small burns waste fuel on inefficiency. Filter out burns below:

```
ΔV_min = 1e-5 km/s   (1 cm/s)
```

If the CAM algorithm returns |ΔV| < ΔV_min, the conjunction is resolved by natural trajectory evolution — skip the burn.

---

## 11. Tiered CAM Dispatch — Complete Decision Logic

```
Input: satellite, conjunction list (post-Level 3 filter)

Step 1: Classify conjunctions by severity
    for each conjunction:
        if Pc < 1e-6: discard
        elif Pc < 1e-4: schedule (non-urgent)
        else: urgent

Step 2: Dispatch by count
    n_conj = len(actionable_conjunctions)

    if n_conj == 0:
        return NO_ACTION

    elif n_conj == 1:
        algorithm = GONZALO_STM
        thread = MAIN (blocking, microseconds)

    elif 2 ≤ n_conj ≤ 3:
        algorithm = SEQUENTIAL_GONZALO
        (compute for conjunction 1, re-evaluate Pc for 2&3, compute only if still above threshold)
        thread = MAIN (blocking, milliseconds)

    elif n_conj ≥ 4:
        algorithm = SCP_SOCP
        thread = BACKGROUND (non-blocking, seconds)
        fallback = SEQUENTIAL_GONZALO (runs immediately while SCP computes)

Step 3: Time urgency check
    time_to_TCA = conjunction[0].TCA - t_now
    T_orbit = 2π √(a³/µ)

    if time_to_TCA < T_orbit:
        OVERRIDE to GONZALO_STM regardless of n_conj
        (no time for SCP)

Step 4: LOS + cooldown validation
    t_burn = select_optimal_burn_epoch(sat, conjunctions)
    t_burn = max(t_burn, t_now + 10)          (10s latency)
    if sat.last_burn_time:
        t_burn = max(t_burn, sat.last_burn_time + 600)   (cooldown)

    if not any_station_has_LOS(sat, t_now):
        return ERROR: NO_LOS_AT_UPLINK_TIME

Step 5: Compute recovery burn
    t_recovery = t_TCA + safety_margin
    t_recovery = max(t_recovery, t_burn + 600)
    ΔV_recovery = compute_phasing_burns(sat, evasion_result, t_recovery)

Step 6: Fuel feasibility
    total_dv = |ΔV_evasion| + |ΔV_recovery_1| + |ΔV_recovery_2|
    if total_dv > sat.ΔV_available():
        return ERROR: INSUFFICIENT_FUEL

Step 7: Execute and update state
    apply ΔV_evasion at t_burn
    update FuelState
    queue ΔV_recovery_1 and ΔV_recovery_2 in maneuver queue
```

---

## 12. Maneuver Queue — Invalidation Logic

Avoid recomputing CAM every tick for unchanged conjunctions:

```
struct ManeuverPlan {
    double Pc_at_plan_time;         // Pc when plan was computed
    double t_computed;              // simulation time when computed
    vector<Burn> burn_sequence;     // evasion + recovery burns
    bool executed;                  // evasion burn executed?
}

Invalidation triggers (force recomputation):
    1. New conjunction detected (missed by previous tick's filter)
    2. |Pc_current - Pc_at_plan_time| / Pc_at_plan_time > 0.5   (Pc changed >50%)
    3. Evasion burn executed (state changed)
    4. Satellite left station-keeping box
    5. Ground station coverage changed (LOS window shifted)

Otherwise: serve from queue, no recomputation.
```

Recomputation reduction: ~80% in steady-state simulation. Most ticks serve from queue.

---

## 13. Uptime Score — Station-Keeping Box Monitor

The nominal slot propagates as an **unperturbed Keplerian orbit** (no J2, no drag):

```
M_slot(t) = M_slot_0 + n_nominal · (t - t_0)    (mean anomaly)
r_slot(t) = keplerian_to_ECI(slot_elements, M_slot(t))
```

Distance from slot:

```
dist_from_slot(t) = |r_sat(t) - r_slot(t)|      (km)

IN_BOX:     dist_from_slot ≤ 10.0 km
OUT_OF_BOX: dist_from_slot > 10.0 km
```

Uptime credit per tick:

```
dt = simulation_step_size   (seconds)

if IN_BOX:
    uptime_score += dt

else:
    uptime_score += dt · exp(-λ · (dist_from_slot - 10.0))
    (use λ = 0.1 as default until judges specify)
```

---

## 14. Algorithm Efficiency Summary

| Algorithm | Conjunctions | Speed | Fuel Optimality | External Dependency |
|---|---|---|---|---|
| Pure tangential approximation | 1 | nanoseconds | ~85-90% | none |
| Gonzalo STM (Pc-optimal) | 1 | microseconds + 6 RK4 calls | ~95-98% | none |
| Sequential Gonzalo | 2-3 | milliseconds | ~90-95% | none |
| SCP + SOCP | ≥4 | 15-60 seconds | ~98-100% | SOCP solver |

**Total compute per simulation tick (50 satellites, realistic scenario):**
```
~35 satellites: no action (0 conjunctions post-filter)
~12 satellites: Gonzalo STM (microseconds each)
~2 satellites:  Sequential Gonzalo (milliseconds each)
~1 satellite:   SCP in background thread (non-blocking)
```
Wall time per tick: dominated by RK4 propagation (TCA finding), not CAM.

---

## 15. Physical Constants

```
µ        = 398600.4418      km³/s²       Earth gravitational parameter
R_earth  = 6378.137         km           Earth equatorial radius
J2       = 1.08263e-3                    Second zonal harmonic
J3       = -2.53265e-6                   Third zonal harmonic
ω_E      = 7.2921150e-5     rad/s        Earth rotation rate
g₀       = 9.80665e-3       km/s²        Standard gravity
Isp      = 300              s            Satellite specific impulse (PS)
m_dry    = 500              kg           Dry mass (PS)
m_fuel   = 50               kg           Initial fuel mass (PS)
ΔV_max   = 0.015            km/s         Max burn per maneuver (PS)
cooldown = 600              s            Min time between burns (PS)
HBR      = 0.003            km           Hard body radius (3m combined)
miss_req = 0.1              km           Miss distance requirement (PS)
miss_tgt = 0.15             km           Target miss distance (50m margin)
box_r    = 10.0             km           Station-keeping box radius (PS)
latency  = 10               s            API command latency (PS)
EOL_frac = 0.05                          Fuel threshold for graveyard
```

---

*References:*
- *Bombardelli & Hernando-Ayuso, JGCD 2015: https://arc.aiaa.org/doi/10.2514/1.G000742*
- *Gonzalo et al., arXiv 2021: https://arxiv.org/pdf/2012.12651*
- *Pavanello et al., arXiv 2024: https://arxiv.org/pdf/2406.03654*
- *Hernando-Ayuso & Bombardelli, JGCD 2021: https://arc.aiaa.org/doi/10.2514/1.G005547*
- *Vallado, "Fundamentals of Astrodynamics and Applications" — Algorithm 27 (ECI→ECEF)*
