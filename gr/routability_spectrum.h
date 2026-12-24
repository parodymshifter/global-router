// The congestion spectrum of a per-GCell field (Part 139): block average, window, 2D FFT, radial power.
// Part of routability.cpp: included once into its translation unit (Teamscale file-size split, Part 286).
#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace rt {

/// Part 139: the congestion spectrum of a per-GCell field (see the header).
struct Spectrum {
  bool ok = false, smallOk = false; ///< whether there is a spectrum (ok), and whether it resolves small wavelengths (small ok)
  int scale = 1; ///< the averaging scale: GCells per block side
  double len = 0, rel = 0, large = 0, small = 0, slope = 0; ///< mean wavelength (len) and that over the die's side (rel), power shares at large and small wavelengths, and the slope
};

void fft(std::vector<std::complex<double>> &a) { // in place, radix 2; a.size() a power of two
  const size_t n = a.size();
  for (size_t i = 1, j = 0; i < n; ++i) {
    size_t bit = n >> 1;
    for (; j & bit; bit >>= 1) {
      j ^= bit;
    }
    j ^= bit;
    if (i < j) {
      std::swap(a[i], a[j]);
    }
  }
  const double pi = std::acos(-1.0);
  for (size_t len = 2; len <= n; len <<= 1) {
    const std::complex<double> w(std::cos(-2 * pi / len), std::sin(-2 * pi / len));
    for (size_t i = 0; i < n; i += len) {
      std::complex<double> wk(1, 0);
      for (size_t k = 0; k < len / 2; ++k) {
        const std::complex<double> u = a[i + k], v = a[i + k + len / 2] * wk;
        a[i + k] = u + v;
        a[i + k + len / 2] = u - v;
        wk *= w;
      }
    }
  }
}

/** A field averaged over s x s blocks (mx x my of them) and the mean of those blocks. */
struct BlockField {
  std::vector<double> b; ///< the blocks' averages (b)
  int mx = 0, my = 0; ///< blocks per direction, mx and my
  double mean = 0; ///< the blocks' mean
};

/** Averages the field over s x s blocks. */
BlockField blockAverage(const std::vector<double> &field, int nx, int ny, int s) {
  BlockField bf;
  bf.mx = (nx + s - 1) / s;
  bf.my = (ny + s - 1) / s;
  bf.b.assign(static_cast<size_t>(bf.mx) * bf.my, 0);
  std::vector<int> cnt(bf.b.size(), 0);
  for (int y = 0; y < ny; ++y) {
    for (int x = 0; x < nx; ++x) {
      const size_t k = static_cast<size_t>(y / s) * bf.mx + x / s;
      bf.b[k] += field[static_cast<size_t>(y) * nx + x];
      ++cnt[k];
    }
  }
  double mean = 0;
  for (size_t k = 0; k < bf.b.size(); ++k) {
    bf.b[k] /= cnt[k];
    mean += bf.b[k];
  }
  bf.mean = mean / bf.b.size();
  return bf;
}

/** Subtracts the mean, applies a Hann window and pads into `a` (nxp x nyp); returns the sum of squares before the window. */
double windowInto(const BlockField &bf, int nxp, int nyp, std::vector<std::complex<double>> &a) {
  const double pi = std::acos(-1.0);
  a.assign(static_cast<size_t>(nxp) * nyp, 0);
  double var = 0;
  for (int y = 0; y < bf.my; ++y) {
    for (int x = 0; x < bf.mx; ++x) {
      const double wx = bf.mx > 1 ? 0.5 - 0.5 * std::cos(2 * pi * x / (bf.mx - 1)) : 1.0;
      const double wy = bf.my > 1 ? 0.5 - 0.5 * std::cos(2 * pi * y / (bf.my - 1)) : 1.0;
      const double v = (bf.b[static_cast<size_t>(y) * bf.mx + x] - bf.mean);
      var += v * v;
      a[static_cast<size_t>(y) * nxp + x] = v * wx * wy;
    }
  }
  return var;
}

/** Two-dimensional FFT in place: every row, then every column. */
void fft2d(std::vector<std::complex<double>> &a, int nxp, int nyp) {
  std::vector<std::complex<double>> row(nxp), col(nyp);
  for (int y = 0; y < nyp; ++y) { // rows, then columns
    for (int x = 0; x < nxp; ++x) {
      row[x] = a[static_cast<size_t>(y) * nxp + x];
    }
    fft(row);
    for (int x = 0; x < nxp; ++x) {
      a[static_cast<size_t>(y) * nxp + x] = row[x];
    }
  }
  for (int x = 0; x < nxp; ++x) {
    for (int y = 0; y < nyp; ++y) {
      col[y] = a[static_cast<size_t>(y) * nxp + x];
    }
    fft(col);
    for (int y = 0; y < nyp; ++y) {
      a[static_cast<size_t>(y) * nxp + x] = col[y];
    }
  }
}

/** Power and sample count per radial frequency k = 1..n/2. */
struct RadialPower {
  std::vector<double> pk; ///< power per radial frequency k (pk)
  std::vector<long long> nk; ///< the number of samples at each k (nk)
};

/** Bins the squared magnitudes of the transform by radial frequency. */
RadialPower radialPower(const std::vector<std::complex<double>> &a, int nxp, int nyp, int n) {
  RadialPower rp{std::vector<double>(n / 2 + 1, 0), std::vector<long long>(n / 2 + 1, 0)};
  for (int y = 0; y < nyp; ++y) {
    for (int x = 0; x < nxp; ++x) {
      const int kx = x <= nxp / 2 ? x : x - nxp, ky = y <= nyp / 2 ? y : y - nyp;
      const double fx = double(kx) / nxp, fy = double(ky) / nyp; // cycles per averaged cell
      const int k = static_cast<int>(std::lround(std::sqrt(fx * fx + fy * fy) * n));
      if (k < 1 || k > n / 2) {
        continue;
      }
      rp.pk[k] += std::norm(a[static_cast<size_t>(y) * nxp + x]);
      ++rp.nk[k];
    }
  }
  return rp;
}

/** Fills the spectrum summary (mean wavelength, large and small shares, slope) from the radial power. */
/// The slope of a line fitted to the log of the mean power against the log of k, for k from 2 to n / 4.
inline double logSlope(const RadialPower &rp, int n) {
  const std::vector<double> &pk = rp.pk;
  double sx = 0, sy = 0, sxx = 0, sxy = 0;
  int m = 0;
  for (int k = 2; k <= n / 4; ++k) {
    if (rp.nk[k] > 0 && pk[k] > 0) {
      const double lx = std::log(double(k)), ly = std::log(pk[k] / rp.nk[k]);
      sx += lx, sy += ly, sxx += lx * lx, sxy += lx * ly, ++m;
    }
  }
  return m >= 2 && m * sxx - sx * sx > 0 ? (m * sxy - sx * sy) / (m * sxx - sx * sx) : 0;
}

void summarizeSpectrum(const RadialPower &rp, int n, int s, int nx, int ny, Spectrum &sp) {
  const std::vector<double> &pk = rp.pk;
  double tot = 0, mom = 0, large = 0, small = 0;
  for (int k = 1; k <= n / 2; ++k) {
    tot += pk[k];
    mom += k * pk[k];
    const double lambda = double(n) * s / k;
    if (lambda > 64) {
      large += pk[k];
    }
    if (lambda < 8) {
      small += pk[k];
    }
  }
  if (!(tot > 0)) {
    return;
  }
  sp.ok = true;
  sp.len = double(n) * s / (mom / tot);
  sp.rel = sp.len / std::sqrt(double(nx) * ny);
  sp.large = large / tot;
  sp.smallOk = double(n) * s / 8 < n / 2.0; // some k <= N/2 has a wavelength under 8 GCells
  sp.small = sp.smallOk ? small / tot : 0;
  sp.slope = logSlope(rp, n);
}

Spectrum spectrumOf(const std::vector<double> &field, int nx, int ny) {
  Spectrum sp;
  const int maxSide = 1024;
  const int s = std::max(1, (std::max(nx, ny) + maxSide - 1) / maxSide);
  sp.scale = s;
  const BlockField bf = blockAverage(field, nx, ny, s);
  int nxp = 1, nyp = 1; // each side padded to its own power of two
  while (nxp < bf.mx) {
    nxp <<= 1;
  }
  while (nyp < bf.my) {
    nyp <<= 1;
  }
  const int n = std::max(nxp, nyp); // radial bins: physical frequency x n, k = 1..n/2
  std::vector<std::complex<double>> a;
  const double var = windowInto(bf, nxp, nyp, a);
  if (!(var > 0)) {
    return sp;
  }
  fft2d(a, nxp, nyp);
  summarizeSpectrum(radialPower(a, nxp, nyp, n), n, s, nx, ny, sp);
  return sp;
}

} // namespace rt
