// Part 289 (E1 of Part 285): exponential multipliers for the region stage, after HeLEM-GR (Zhao et al.,
// ICCAD 2024): y <- y x exp(rho x (usage - capacity)), in absolute capacity units, so a price both grows over
// capacity and decays under it. They use Part 135's per-edge price arrays in place of its additive step. Not a
// standalone header: pd39route.cpp includes it after pd39_core01.h.
#pragma once

/// PD39ROUTE_REGION_EXPMULT=rho[,start]: the step's rate (0 = off) and every edge's starting price.
struct ExpMult {
  double rho = 0; ///< rho: the rate (0: off)
  double start = 0.1; ///< the starting price
};

constexpr double kExpMultFloor = 1e-4;  // the floor: a price never decays to 0, from which no factor could raise it
constexpr double kExpMultCeil = 1e4;    // the ceiling: nor grows without bound on an edge no net can leave
constexpr double kExpMultMaxPower = 30; // bounds one step, so a huge excess cannot overflow exp()

/// One multiplicative step of every price toward its edge's present usage.
inline void advanceExpMultiplier(std::vector<double> &lam, const std::vector<int> &use, const std::vector<int> &cap,
                                 double rho) {
  for (size_t i = 0; i < lam.size(); ++i) {
    const double power = std::clamp(rho * (use[i] - cap[i]), -kExpMultMaxPower, kExpMultMaxPower);
    lam[i] = std::clamp(lam[i] * std::exp(power), kExpMultFloor, kExpMultCeil);
  }
}

/// Parses the exponential multiplier setting: reads "rho" or "rho,start"; false on anything else, a negative rate or a start price that is not positive.
inline bool parseExpMult(const char *text, ExpMult &out) {
  char *end = nullptr;
  ExpMult read;
  read.rho = std::strtod(text, &end);
  if (end == text) {
    return false;
  }
  if (*end == ',') {
    const char *second = end + 1;
    read.start = std::strtod(second, &end);
    if (end == second) {
      return false;
    }
  }
  if (*end || !std::isfinite(read.rho) || !std::isfinite(read.start) || read.rho < 0 || read.start <= 0) {
    return false;
  }
  out = read;
  return true;
}

/// Gives the region stage's edges their prices, when either multiplier rule is on.
inline void startMultipliers(const ExpMult &mult, double alpha, const Usage &usage, Prices &prices,
                             std::vector<double> &lagH, std::vector<double> &lagV) {
  if (mult.rho <= 0 && alpha <= 0) {
    return;
  }
  const double first = mult.rho > 0 ? mult.start : 0.0;
  lagH.assign(usage.h.size(), first);
  lagV.assign(usage.v.size(), first);
  prices.lagH = &lagH;
  prices.lagV = &lagV;
}

/// The end of a region round: the exponential step if it is on, else Part 135's additive one.
inline void stepMultipliers(const ExpMult &mult, double alpha, const Usage &usage, std::vector<double> &lagH,
                            std::vector<double> &lagV) {
  if (mult.rho > 0) {
    advanceExpMultiplier(lagH, usage.h, usage.capH, mult.rho);
    advanceExpMultiplier(lagV, usage.v, usage.capV, mult.rho);
  } else if (alpha > 0) {
    advanceLagrange(lagH, usage.h, usage.capH, alpha);
    advanceLagrange(lagV, usage.v, usage.capV, alpha);
  }
}
