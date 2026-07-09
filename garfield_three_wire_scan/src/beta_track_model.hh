// FILE: src/beta_track_model.hh
#pragma once
#include <random>
#include <vector>
#include <cmath>
#include <algorithm>

struct BetaTrackParams {
  // Impact parameter range relative to sense wire (in cm).
  double b_min_cm = 0.05;   // 0.5 mm
  double b_max_cm = 0.50;   // 5.0 mm

  // Track length in cm within the active region.
  double track_length_cm = 2.0;

  // Direction sampling: "isotropic_2d" in xy plane, or "fixed_x" (along +x).
  enum class DirMode { Isotropic2D, FixedX } dir_mode = DirMode::Isotropic2D;

  // z is ignored (2D model), but you could extend.
};

struct Track2D {
  // Parametric line: p(s) = p0 + s * u, s in [-L/2, +L/2]
  double x0 = 0.0, y0 = 0.0; // midpoint
  double ux = 1.0, uy = 0.0; // unit direction
  double L = 1.0;            // length in cm
};

inline BetaTrackParams::DirMode parse_dir_mode(const std::string& s) {
  std::string t = s;
  for (auto& c : t) c = (char)std::tolower((unsigned char)c);
  if (t == "isotropic_2d" || t == "isotropic2d" || t == "iso") return BetaTrackParams::DirMode::Isotropic2D;
  if (t == "fixed_x" || t == "fixedx" || t == "x") return BetaTrackParams::DirMode::FixedX;
  throw std::runtime_error("Unknown --beta_dir_mode: " + s + " (use isotropic_2d|fixed_x)");
}

// Sample a track with a random closest-approach distance b to (xs,ys).
// We pick a random direction u, then place midpoint x0,y0 so that the line's closest approach to wire is b.
// Construction:
// - choose unit direction u
// - choose a perpendicular unit vector n (rotate u by +90 deg)
// - choose sign of offset (+/-)
// - set midpoint = wire_pos + n * b
inline Track2D sample_beta_track_2d(
    std::mt19937_64& rng,
    double xs, double ys,
    const BetaTrackParams& p
) {
  std::uniform_real_distribution<double> uni01(0.0, 1.0);
  std::uniform_real_distribution<double> uniPhi(0.0, 2.0 * M_PI);

  double ux = 1.0, uy = 0.0;
  if (p.dir_mode == BetaTrackParams::DirMode::Isotropic2D) {
    const double phi = uniPhi(rng);
    ux = std::cos(phi);
    uy = std::sin(phi);
  } else {
    ux = 1.0; uy = 0.0;
  }

  // Perp vector n = (-uy, ux)
  const double nx = -uy;
  const double ny = ux;

  // Sample b (you can change to something else later, e.g., area-weighted).
  std::uniform_real_distribution<double> uniB(p.b_min_cm, p.b_max_cm);
  const double b = uniB(rng);
  const double sgn = (uni01(rng) < 0.5) ? -1.0 : +1.0;

  Track2D tr;
  tr.ux = ux; tr.uy = uy;
  tr.L = p.track_length_cm;
  tr.x0 = xs + sgn * b * nx;
  tr.y0 = ys + sgn * b * ny;
  return tr;
}

// Get a point along track at parameter t in [0,1] mapped to s in [-L/2, +L/2].
inline void track_point(const Track2D& tr, double t01, double& x, double& y) {
  const double s = (t01 - 0.5) * tr.L;
  x = tr.x0 + s * tr.ux;
  y = tr.y0 + s * tr.uy;
}

// Optional small transverse smear (diffusion-like) around the track point.
inline void smear_transverse(
    std::mt19937_64& rng,
    double sigma_cm,
    const Track2D& tr,
    double& x, double& y
) {
  if (!(sigma_cm > 0)) return;
  std::normal_distribution<double> gaus(0.0, sigma_cm);
  // Transverse direction (perp to u)
  const double nx = -tr.uy;
  const double ny = tr.ux;
  const double d = gaus(rng);
  x += d * nx;
  y += d * ny;
}