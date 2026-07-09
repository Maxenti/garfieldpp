// FILE: src/threewire_diagnostics.hh
#pragma once

#include <string>
#include <vector>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <algorithm>
#include <utility>

#include "TCanvas.h"
#include "TROOT.h"

#include "Garfield/ComponentAnalyticField.hh"
#include "Garfield/ViewCell.hh"
#include "Garfield/ViewField.hh"
#include "Garfield/ViewDrift.hh"
#include "Garfield/ViewSignal.hh"
#include "Garfield/Sensor.hh"
#include "Garfield/DriftLineRKF.hh"

namespace threewire_diag {

struct DiagConfig {
  bool enable = false;

  // What to dump
  bool dump_cell = true;
  bool dump_potential_contour = true;
  bool dump_efield_lines = true;
  bool dump_efield_profile = false;
  bool dump_drift = true;
  bool dump_signal = false;

  // Output folder
  std::string out_dir = "diag";

  // Plot area (cm) in x/y
  double xmin_cm = -5.0;
  double xmax_cm = +5.0;
  double ymin_cm = -5.0;
  double ymax_cm = +5.0;

  // Drift view needs non-zero z-range
  double zmin_cm = -1.0;
  double zmax_cm = +1.0;

  // E-field lines
  int n_flux_lines = 40;
  double flux_step_cm = 0.05;

  // E-field profile line
  double prof_x0_cm = 0.0, prof_y0_cm = 0.0;
  double prof_x1_cm = 0.2, prof_y1_cm = 0.0;

  // Drift seeding (for clean drift-line plots)
  // mode:
  //   "circle": seed on a circle around the sense wire center
  //   "line":   seed along a vertical line at x = x_sense + drift_seed_line_x_cm, spanning y
  std::string drift_seed_mode = "circle";
  int drift_nseeds = 40;

  // circle seeds:
  // NOTE: will be clamped to be outside the sense wire by a safety margin.
  double drift_seed_r_cm = 0.05; // 0.5 mm default

  // line seeds (offset relative to sense wire center in x; absolute y range)
  double drift_seed_line_x_cm = 0.05; // +0.5 mm from sense wire center
  double drift_seed_line_ymin_cm = -0.5;
  double drift_seed_line_ymax_cm = +0.5;

  // Style
  // IMPORTANT: in your Garfield build these MUST be > 0; 0 will spam warnings.
  int drift_cluster_marker = 1;
  int drift_collision_marker = 1;

  // Drift seeding safety
  // (helps avoid DriftLineRKF::GetVelocity failures due to seeding too close to wire surface)
  double drift_seed_safety_cm = 0.02; // 0.2 mm

  bool write_pdf = true;
  bool write_png = true;
};

inline void ensure_dir(const std::string& d) {
  std::error_code ec;
  std::filesystem::create_directories(d, ec);
  if (ec) std::cerr << "[diag] WARNING: could not create dir " << d << " : " << ec.message() << "\n";
}

inline std::string join(const std::string& a, const std::string& b) {
  std::filesystem::path pa(a);
  pa /= b;
  return pa.string();
}

inline void save_canvas(TCanvas& c, const DiagConfig& cfg, const std::string& base) {
  if (!cfg.enable) return;
  if (cfg.write_pdf) c.SaveAs((base + ".pdf").c_str());
  if (cfg.write_png) c.SaveAs((base + ".png").c_str());
}

inline void set_batch() { gROOT->SetBatch(kTRUE); }

inline void dump_cell_view(Garfield::ComponentAnalyticField& comp,
                           const DiagConfig& cfg,
                           const std::string& prefix) {
  if (!cfg.enable || !cfg.dump_cell) return;
  set_batch();
  ensure_dir(cfg.out_dir);

  TCanvas c("c_cell", "cell", 800, 800);
  c.SetGrid(1, 1);

  Garfield::ViewCell view;
  view.SetComponent(&comp);
  view.SetArea(cfg.xmin_cm, cfg.ymin_cm, cfg.xmax_cm, cfg.ymax_cm);
  view.SetCanvas(&c);
  view.Plot2d();

  save_canvas(c, cfg, join(cfg.out_dir, prefix + "_cell"));
}

inline void dump_potential_contour(Garfield::ComponentAnalyticField& comp,
                                   const DiagConfig& cfg,
                                   const std::string& prefix) {
  if (!cfg.enable || !cfg.dump_potential_contour) return;
  set_batch();
  ensure_dir(cfg.out_dir);

  TCanvas c("c_pot", "potential", 900, 800);
  c.SetGrid(1, 1);

  Garfield::ViewField vf;
  vf.SetComponent(&comp);
  vf.SetArea(cfg.xmin_cm, cfg.ymin_cm, cfg.xmax_cm, cfg.ymax_cm);
  vf.SetCanvas(&c);
  vf.PlotContour();

  save_canvas(c, cfg, join(cfg.out_dir, prefix + "_potential_contour"));
}

inline void dump_efield_lines(Garfield::ComponentAnalyticField& comp,
                              const DiagConfig& cfg,
                              const std::string& prefix) {
  if (!cfg.enable || !cfg.dump_efield_lines) return;
  set_batch();
  ensure_dir(cfg.out_dir);

  TCanvas c("c_efl", "efield_lines", 900, 800);
  c.SetGrid(1, 1);

  Garfield::ViewField vf;
  vf.SetComponent(&comp);
  vf.SetArea(cfg.xmin_cm, cfg.ymin_cm, cfg.xmax_cm, cfg.ymax_cm);
  vf.SetCanvas(&c);

  std::vector<double> xf, yf, zf;
  const double dx = cfg.flux_step_cm;
  const double dy = cfg.flux_step_cm;

  bool got_any = false;
  for (double y = cfg.ymin_cm - dy; y <= cfg.ymax_cm + dy; y += dx) {
    xf.clear(); yf.clear(); zf.clear();
    vf.EqualFluxIntervals(cfg.xmin_cm - dx, y, 0.0, cfg.xmax_cm + dx, y, 0.0,
                          xf, yf, zf, cfg.n_flux_lines);
    if (!xf.empty()) { got_any = true; break; }

    // Fallback: reverse direction (fixes flux sign issues in many cases)
    vf.EqualFluxIntervals(cfg.xmax_cm + dx, y, 0.0, cfg.xmin_cm - dx, y, 0.0,
                          xf, yf, zf, cfg.n_flux_lines);
    if (!xf.empty()) { got_any = true; break; }
  }

  if (got_any) {
    vf.PlotFieldLines(xf, yf, zf, true, true);
  } else {
    // Fallback if flux intervals fail everywhere: show |E| contour instead of lines.
    vf.PlotContour("e");
  }

  Garfield::ViewCell vc;
  vc.SetComponent(&comp);
  vc.SetCanvas(&c);
  vc.SetArea(cfg.xmin_cm, cfg.ymin_cm, cfg.xmax_cm, cfg.ymax_cm);
  vc.Plot2d();

  save_canvas(c, cfg, join(cfg.out_dir, prefix + "_efield_lines"));
}

inline void dump_efield_profile(Garfield::ComponentAnalyticField& comp,
                                const DiagConfig& cfg,
                                const std::string& prefix) {
  if (!cfg.enable || !cfg.dump_efield_profile) return;
  set_batch();
  ensure_dir(cfg.out_dir);

  TCanvas c("c_prof", "efield_profile", 900, 600);
  c.SetGrid(1, 1);

  Garfield::ViewField vf;
  vf.SetComponent(&comp);
  vf.SetCanvas(&c);
  vf.PlotProfile(cfg.prof_x0_cm, cfg.prof_y0_cm, 0.0,
                 cfg.prof_x1_cm, cfg.prof_y1_cm, 0.0,
                 "e");

  save_canvas(c, cfg, join(cfg.out_dir, prefix + "_efield_profile"));
}

inline Garfield::ViewDrift* make_view_drift(const DiagConfig& cfg) {
  if (!cfg.enable || !cfg.dump_drift) return nullptr;
  auto* vd = new Garfield::ViewDrift();
  vd->SetArea(cfg.xmin_cm, cfg.ymin_cm, cfg.zmin_cm,
              cfg.xmax_cm, cfg.ymax_cm, cfg.zmax_cm);

  // IMPORTANT: in your Garfield build these MUST be > 0; 0 will spam warnings.
  vd->SetClusterMarkerSize(std::max(1, cfg.drift_cluster_marker));
  vd->SetCollisionMarkerSize(std::max(1, cfg.drift_collision_marker));
  return vd;
}

// Clean drift plot: draw drift lines using DriftLineRKF seeded across the cell.
// This avoids the “avalanche plotted on top of wire” look.
//
// Note: we intentionally do not gate seeds on Sensor::GetVelocity because on some
// Garfield builds that call may not exist or may return false even when DriftElectron works.
inline void dump_drift_lines_clean(Garfield::ComponentAnalyticField& comp,
                                  Garfield::Sensor& sensor,
                                  const DiagConfig& cfg,
                                  const std::string& prefix,
                                  double x_sense_cm,
                                  double y_sense_cm,
                                  double sense_radius_cm) {
  if (!cfg.enable || !cfg.dump_drift) return;
  set_batch();
  ensure_dir(cfg.out_dir);

  auto* vd = make_view_drift(cfg);
  if (!vd) return;

  Garfield::DriftLineRKF drift;
  drift.SetSensor(&sensor);
  drift.EnablePlotting(vd);

  // Generate seed points
  std::vector<std::pair<double, double>> seeds;
  seeds.reserve(std::max(1, cfg.drift_nseeds));

  const std::string mode = cfg.drift_seed_mode;

  if (mode == "line") {
    // Seed along a vertical line at x = x_sense + offset, sweeping y.
    const int n = std::max(2, cfg.drift_nseeds);
    for (int i = 0; i < n; ++i) {
      const double u = double(i) / double(n - 1);
      const double y = cfg.drift_seed_line_ymin_cm +
                       u * (cfg.drift_seed_line_ymax_cm - cfg.drift_seed_line_ymin_cm);
      const double x = x_sense_cm + cfg.drift_seed_line_x_cm;
      seeds.emplace_back(x, y);
    }
  } else {
    // Circle around the wire center; clamp radius to be outside the wire surface + safety margin.
    const int n = std::max(8, cfg.drift_nseeds);
    const double safety = std::max(0.0, cfg.drift_seed_safety_cm);
    const double r_min = std::max(1e-4, sense_radius_cm + safety);
    const double r = std::max(r_min, cfg.drift_seed_r_cm);

    for (int i = 0; i < n; ++i) {
      const double phi = (2.0 * M_PI) * (double(i) / double(n));
      seeds.emplace_back(x_sense_cm + r * std::cos(phi),
                         y_sense_cm + r * std::sin(phi));
    }
  }

  // Drift each seed (some seeds can still fail near conductors; that's OK)
  for (const auto& xy : seeds) {
    const double x0 = xy.first;
    const double y0 = xy.second;
    drift.DriftElectron(x0, y0, 0.0, 0.0);
  }

  // Draw geometry + drift
  TCanvas c("c_drift", "drift", 900, 800);
  c.SetGrid(1, 1);

  Garfield::ViewCell vc;
  vc.SetComponent(&comp);
  vc.SetCanvas(&c);
  vc.SetArea(cfg.xmin_cm, cfg.ymin_cm, cfg.xmax_cm, cfg.ymax_cm);
  vc.Plot2d();

  vd->SetCanvas(&c);
  constexpr bool twod = true;
  constexpr bool drawaxis = true;
  vd->Plot(twod, drawaxis);

  save_canvas(c, cfg, join(cfg.out_dir, prefix + "_drift"));

  delete vd;
}

inline void dump_signal_plot(Garfield::Sensor& sensor,
                             const DiagConfig& cfg,
                             const std::string& prefix,
                             const std::string& electrode = "sense") {
  if (!cfg.enable || !cfg.dump_signal) return;
  set_batch();
  ensure_dir(cfg.out_dir);

  TCanvas c("c_sig", "signal", 900, 600);
  c.SetGrid(1, 1);

  Garfield::ViewSignal vs;
  vs.SetSensor(&sensor);
  vs.SetCanvas(&c);
  vs.PlotSignal(electrode);

  save_canvas(c, cfg, join(cfg.out_dir, prefix + "_signal"));
}

} // namespace threewire_diag