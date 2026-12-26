// pd39_read_g24.h -- the readers of the ISPD 2024 / 2025 score and timing terms (Part 299): each parses the settings it names and
// reports a bad value through fail(), which the calling step() records. Included once, by pd39_run.h, before RouterRun; not a standalone header.
#pragma once

/// Reads the power term over the layers (PD39ROUTE_POWER_LAYERS, PD39ROUTE_LAYER_C).
inline void readPowerLayers(double &powerK, std::vector<double> &layerC) {
  if (const char *v = settings::get("PD39ROUTE_POWER_LAYERS"); v) { // Part 133
    std::vector<double> pk;
    if (!parseDoubleList(v, pk) || pk.size() != 1 || pk[0] < 0) {
      fail(std::string("PD39ROUTE_POWER_LAYERS must be one number kp >= 0 (got '") + v + "')");
    }
    powerK = pk[0];
    const char *c = settings::get("PD39ROUTE_LAYER_C");
    if (!c || !parseDoubleList(c, layerC) || layerC.empty()) {
      fail("PD39ROUTE_POWER_LAYERS needs PD39ROUTE_LAYER_C=c1,...,cL (one capacitance per layer)");
    }
    gTiming.on = true;
  }
}

/// Reads whether the timing term is gated (PD39ROUTE_TIMING_GATE).
inline void readTimingGate() {
  if (const char *gv = settings::get("PD39ROUTE_TIMING_GATE"); gv) {
    if (std::strcmp(gv, "0") && std::strcmp(gv, "1")) {
      fail(std::string("PD39ROUTE_TIMING_GATE must be 0 or 1 (got '") + gv + "')");
    }
    gTiming.gate = gv[0] == '1';
  }
}

/// Reads the timing term over the layers (PD39ROUTE_TIMING_LAYERS, PD39ROUTE_LAYER_R).
inline void readTimingLayers(std::vector<double> &timingK, std::vector<double> &layerR) {
  if (const char *v = settings::get("PD39ROUTE_TIMING_LAYERS"); v) {
    if (!parseDoubleList(v, timingK) || timingK.size() != 3) {
      fail(std::string("PD39ROUTE_TIMING_LAYERS must be three numbers k1,k2,k3 (got '") + v + "')");
    }
    const char *r = settings::get("PD39ROUTE_LAYER_R");
    if (!r || !parseDoubleList(r, layerR) || layerR.empty()) {
      fail("PD39ROUTE_TIMING_LAYERS needs PD39ROUTE_LAYER_R=r1,...,rL (one resistance per layer)");
    }
    gTiming.on = true;
    readTimingGate();
  }
}

/// Reads the timing term's least strength, k min (PD39ROUTE_TIMING_KMIN).
inline void readTimingKmin() {
  if (const char *km = settings::get("PD39ROUTE_TIMING_KMIN"); km) { // Part 133 calibration
    std::vector<double> v;
    if (!parseDoubleList(km, v) || v.size() != 1 || v[0] < 0) {
      fail(std::string("PD39ROUTE_TIMING_KMIN must be one number >= 0 (got '") + km + "')");
    }
    gTiming.kMin = v[0];
  }
}

/// Reads whether the 2D cost is the score (PD34ROUTE_2D_COST).
inline void readScoreCost2D() {
  if (const char *v = settings::get("PD34ROUTE_2D_COST"); v) {
    std::string sv(v);
    if (sv != "pd" && sv != "score") {
      fail("PD34ROUTE_2D_COST must be pd or score (got '" + sv + "')");
    }
    gScore2D.on = sv == "score";
  }
}

/// Reads the layer assignment's (LA) cost (PD33ROUTE_LA_COST).
inline void readLaCost() {
  if (const char *v = settings::get("PD33ROUTE_LA_COST"); v) {
    std::string sv(v);
    if (sv != "nthu" && sv != "score") {
      fail("PD33ROUTE_LA_COST must be nthu or score (got '" + sv + "')");
    }
    if (sv == "score" && !gViaDemand.on) {
      fail("PD33ROUTE_LA_COST=score needs PD33ROUTE_VIA_DEMAND=1 (the score counts via demand)");
    }
    gScore.on = sv == "score";
  }
}

/// Reads the nthu cost's soft prices, in vias: P per track over capacity, B per GCell times its fill (PD39ROUTE_LA_SOFT, Part 315).
inline void readLaSoft() {
  const char *v = settings::get("PD39ROUTE_LA_SOFT");
  if (!v) {
    return;
  }
  std::vector<double> p;
  if (!parseDoubleList(v, p) || p.size() != 2 || !(p[0] >= 0 && p[0] <= 1e9) || !(p[1] >= 0 && p[1] <= 1e9)) {
    fail(std::string("PD39ROUTE_LA_SOFT must be P,B, two numbers from 0 to 1e9 (got '") + v + "')");
  }
  if (gScore.on) {
    fail("PD39ROUTE_LA_SOFT cannot be combined with PD33ROUTE_LA_COST=score (it prices the nthu cost)");
  }
  gLaPrices = {p[0] / 2, p[1]}; // capacity is in half tracks
}

/// The benefit weighting's numbers, g[,M[,P[,q]]], checked (PD39ROUTE_TIMING_BENEFIT).
inline std::vector<double> timingBenefit(const char *bv) {
  std::vector<double> v;
  if (!parseDoubleList(bv, v) || v.empty() || v.size() > 4 || v[0] < 0 || v[0] > 4 ||
      (v.size() > 1 && !(v[1] >= 1 && v[1] <= 1e6)) || (v.size() > 2 && !(v[2] >= 0 && v[2] <= 1e6)) ||
      (v.size() > 3 && !(v[3] == -1 || (v[3] >= 0 && v[3] <= 1)))) {
    fail(std::string("PD39ROUTE_TIMING_BENEFIT must be g[,M[,P[,q]]] with g 0-4, M >= 1, P >= 0, q -1 or 0-1 "
                     "(got '") + bv + "')");
  }
  return v;
}

/// The number of 3D pattern reroute passes that v names (PD35ROUTE_PATTERN3D).
inline int pattern3DPasses(const char *v) {
  return static_cast<int>(wholeNumber("PD35ROUTE_PATTERN3D", v, 0, 100, "a pass count 0..100"));
}

/// Reads the 3D pattern reroute passes of an ISPD 2008 run (PD35ROUTE_PATTERN3D).
inline void readPattern3D2008() {
  if (const char *v = settings::get("PD35ROUTE_PATTERN3D"); v) {
    const int k = pattern3DPasses(v);
    gPattern3D.passes = k;
    gPattern3D.mode2008 = k > 0;
    if (k > 0) {
      std::cerr << "3D pattern reroute passes (ISPD 2008 cost): " << k << "\n";
    }
  }
}
